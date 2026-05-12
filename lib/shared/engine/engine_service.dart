import 'dart:io';

import 'package:flutter/services.dart';
import 'package:path/path.dart' as p;
import 'package:path_provider/path_provider.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

import 'bridge_transport_metrics.dart';
import 'engine_input.dart';

part 'engine_service.g.dart';

/// Command types for engine communication.
enum EngineCommandType {
  brushSettingsGet(0),
  brushSettingsSet(1),
  brushPresetList(2),
  brushPresetLoad(3);

  const EngineCommandType(this.value);
  final int value;
}

/// Response from an engine command.
class EngineResponse {
  final int statusCode;
  final Uint8List? payload;
  final EngineCommandFailure? failure;

  const EngineResponse({required this.statusCode, this.payload, this.failure});

  bool get isSuccess => statusCode == 0 && failure == null;
}

enum EngineCommandFailureType {
  notInitialized,
  nullResponse,
  invalidResponse,
  platformError,
  channelError,
}

class EngineCommandFailure {
  const EngineCommandFailure({
    required this.type,
    required this.message,
    this.platformCode,
    this.details,
  });

  final EngineCommandFailureType type;
  final String message;
  final String? platformCode;
  final Object? details;
}

class EngineState {
  final bool initialized;
  final int textureId;
  final String? currentFilePath;

  const EngineState({
    required this.initialized,
    required this.textureId,
    this.currentFilePath,
  });

  const EngineState.initial()
    : initialized = false,
      textureId = -1,
      currentFilePath = null;

  EngineState copyWith({
    bool? initialized,
    int? textureId,
    String? Function()? currentFilePath,
  }) => EngineState(
    initialized: initialized ?? this.initialized,
    textureId: textureId ?? this.textureId,
    currentFilePath: currentFilePath != null
        ? currentFilePath()
        : this.currentFilePath,
  );
}

@Riverpod(keepAlive: true)
class EngineService extends _$EngineService {
  static const _lifecycle = MethodChannel('engine/lifecycle');
  static const _input = MethodChannel('engine/input');
  static const _engineStatusOk = 0;

  @override
  EngineState build() => const EngineState.initial();

  Future<int> init(int width, int height) async {
    if (state.initialized) return state.textureId;

    final docs = await getApplicationDocumentsDirectory();
    final exeDir = p.dirname(Platform.resolvedExecutable);
    final assetsPath = p.join(exeDir, 'assets') + Platform.pathSeparator;

    final int? id = await _lifecycle.invokeMethod<int>('init', {
      'width': width,
      'height': height,
      'assetsPath': assetsPath,
      'docsPath': docs.path,
    });

    final textureId = id ?? -1;
    if (textureId != -1) {
      state = EngineState(initialized: true, textureId: textureId);
    }
    return textureId;
  }

  Future<void> resizeOutput(int width, int height) async {
    if (!state.initialized) return;
    final status = await _lifecycle.invokeMethod<int>('resize', {
      'width': width,
      'height': height,
    });
    _throwIfEngineStatusFailed('resize', status);
  }

  @Deprecated('Use resizeOutput for viewport/output semantics.')
  Future<void> resize(int width, int height) => resizeOutput(width, height);

  Future<void> save(String path) async {
    if (!state.initialized) return;
    final status = await _lifecycle.invokeMethod<int>('save', {'path': path});
    _throwIfEngineStatusFailed('save', status);
    state = state.copyWith(currentFilePath: () => path);
  }

  Future<void> load(String path) async {
    if (!state.initialized) return;
    final status = await _lifecycle.invokeMethod<int>('load', {'path': path});
    _throwIfEngineStatusFailed('load', status);
    state = state.copyWith(currentFilePath: () => path);
  }

  /// Best-effort high-frequency pointer dispatch.
  ///
  /// Intentionally unawaited to avoid stalling UI input handlers.
  void postPointerUnawaited(EnginePointerEvent event) {
    if (!state.initialized) return;
    BridgeTransportMetrics.instance.recordPointerEvent();
    _input.invokeMethod<void>(
      'pointerBatch',
      EnginePointerInputBatchV2.encode([event]),
    );
  }

  Future<EngineResponse> getBrushSettingsCommand() {
    return _invokeEngineCommand(EngineCommandType.brushSettingsGet);
  }

  Future<EngineResponse> setBrushSettingsCommand(Uint8List payload) {
    return _invokeEngineCommand(
      EngineCommandType.brushSettingsSet,
      payload: payload,
    );
  }

  Future<EngineResponse> listBrushPresetsCommand() {
    return _invokeEngineCommand(EngineCommandType.brushPresetList);
  }

  Future<EngineResponse> loadBrushPresetCommand(Uint8List payload) {
    return _invokeEngineCommand(
      EngineCommandType.brushPresetLoad,
      payload: payload,
    );
  }

  /// Sends a command over the binary payload bridge.
  ///
  /// Returns an [EngineResponse] with statusCode and optional response payload.
  /// Private by design: callers should use explicit typed command methods.
  Future<EngineResponse> _invokeEngineCommand(
    EngineCommandType type, {
    Uint8List? payload,
  }) async {
    if (!state.initialized) {
      return const EngineResponse(
        statusCode: -1,
        failure: EngineCommandFailure(
          type: EngineCommandFailureType.notInitialized,
          message: 'Engine is not initialized.',
        ),
      );
    }

    try {
      BridgeTransportMetrics.instance.recordStateCommandBytes(
        payload?.lengthInBytes ?? 0,
      );
      final result = await _lifecycle.invokeMethod<Map<dynamic, dynamic>>(
        'engineCommand',
        {'type': type.value, 'payload': payload ?? Uint8List(0)},
      );

      if (result == null) {
        return const EngineResponse(
          statusCode: -1,
          failure: EngineCommandFailure(
            type: EngineCommandFailureType.nullResponse,
            message: 'Engine returned a null command response.',
          ),
        );
      }

      final dynamic rawStatusCode = result['statusCode'];
      if (rawStatusCode is! int) {
        return EngineResponse(
          statusCode: -1,
          failure: EngineCommandFailure(
            type: EngineCommandFailureType.invalidResponse,
            message: 'Engine command response missing integer statusCode.',
            details: rawStatusCode,
          ),
        );
      }

      final payloadBytes = result['payload'];
      final responsePayload = payloadBytes is Uint8List ? payloadBytes : null;

      return EngineResponse(
        statusCode: rawStatusCode,
        payload: responsePayload,
      );
    } on PlatformException catch (error) {
      return EngineResponse(
        statusCode: -1,
        failure: EngineCommandFailure(
          type: EngineCommandFailureType.platformError,
          message: error.message ?? 'PlatformException in engine command.',
          platformCode: error.code,
          details: error.details,
        ),
      );
    } on MissingPluginException catch (error) {
      return EngineResponse(
        statusCode: -1,
        failure: EngineCommandFailure(
          type: EngineCommandFailureType.channelError,
          message: 'Engine lifecycle channel not available.',
          details: error.message,
        ),
      );
    } on TypeError catch (error) {
      return EngineResponse(
        statusCode: -1,
        failure: EngineCommandFailure(
          type: EngineCommandFailureType.invalidResponse,
          message: 'Engine command response has unexpected shape.',
          details: error,
        ),
      );
    }
  }

  Future<void> disposeEngine() async {
    if (!state.initialized) return;
    await _lifecycle.invokeMethod<void>('dispose');
    state = const EngineState.initial();
  }

  void _throwIfEngineStatusFailed(String operation, int? status) {
    if (status == null || status == _engineStatusOk) return;
    throw PlatformException(
      code: 'ENGINE_STATUS_$status',
      message: 'Engine $operation failed with status=$status',
    );
  }
}
