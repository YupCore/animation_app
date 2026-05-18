import 'dart:io';

import 'package:flutter/services.dart';
import 'package:path/path.dart' as p;
import 'package:path_provider/path_provider.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

import 'bridge_transport_metrics.dart';
import 'engine_input.dart';
import 'engine_layer_snapshot.dart';
import 'engine_project_snapshot.dart';
import 'engine_project_settings.dart';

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

enum EngineRasterExposureMode {
  holdUntilNext(0),
  exactFrame(1),
  duplicateOnCreate(2);

  const EngineRasterExposureMode(this.value);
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
  final EngineProjectSettings? projectSettings;
  final EngineProjectSnapshot? projectSnapshot;

  const EngineState({
    required this.initialized,
    required this.textureId,
    this.currentFilePath,
    this.projectSettings,
    this.projectSnapshot,
  });

  const EngineState.initial()
    : initialized = false,
      textureId = -1,
      currentFilePath = null,
      projectSettings = null,
      projectSnapshot = null;

  bool get projectReady => projectSettings != null;

  EngineState copyWith({
    bool? initialized,
    int? textureId,
    String? Function()? currentFilePath,
    EngineProjectSettings? Function()? projectSettings,
    EngineProjectSnapshot? Function()? projectSnapshot,
  }) => EngineState(
    initialized: initialized ?? this.initialized,
    textureId: textureId ?? this.textureId,
    currentFilePath: currentFilePath != null
        ? currentFilePath()
        : this.currentFilePath,
    projectSettings: projectSettings != null
        ? projectSettings()
        : this.projectSettings,
    projectSnapshot: projectSnapshot != null
        ? projectSnapshot()
        : this.projectSnapshot,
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

  Future<void> save(String path) async {
    if (!state.initialized) return;
    final result = await _lifecycle.invokeMethod<Object>('save', {
      'path': path,
    });
    final status = EngineProjectSettings.statusCodeFromLifecycleResult(result);
    _throwIfEngineStatusFailed('save', status);
    state = state.copyWith(currentFilePath: () => path);
  }

  Future<void> load(String path) async {
    if (!state.initialized) return;
    final result = await _lifecycle.invokeMethod<Object>('load', {
      'path': path,
    });
    final status = EngineProjectSettings.statusCodeFromLifecycleResult(result);
    _throwIfEngineStatusFailed('load', status);
    final settings = EngineProjectSettings.tryReadFromLifecycleResult(result);
    final snapshot = EngineProjectSnapshot.tryReadFromLifecycleResult(result);
    state = state.copyWith(
      currentFilePath: () => path,
      projectSettings: settings == null ? null : () => settings,
      projectSnapshot: snapshot == null ? null : () => snapshot,
    );
  }

  Future<void> createProject(EngineProjectSettings settings) async {
    if (!state.initialized) {
      throw StateError('Engine is not initialized.');
    }
    final result = await _lifecycle.invokeMethod<Object>(
      'createProject',
      settings.toMethodChannelPayload(),
    );
    final status = EngineProjectSettings.statusCodeFromLifecycleResult(result);
    _throwIfEngineStatusFailed('createProject', status);
    final returnedSettings =
        EngineProjectSettings.tryReadFromLifecycleResult(result) ?? settings;
    final snapshot = EngineProjectSnapshot.tryReadFromLifecycleResult(result);
    state = state.copyWith(
      currentFilePath: () => null,
      projectSettings: () => returnedSettings,
      projectSnapshot: snapshot == null ? null : () => snapshot,
    );
  }

  Future<void> updateProjectSettings(EngineProjectSettings settings) async {
    if (!state.initialized) {
      throw StateError('Engine is not initialized.');
    }
    if (!state.projectReady) {
      throw StateError('No active project.');
    }
    final result = await _lifecycle.invokeMethod<Object>(
      'updateProjectSettings',
      settings.toMethodChannelPayload(),
    );
    final status = EngineProjectSettings.statusCodeFromLifecycleResult(result);
    _throwIfEngineStatusFailed('updateProjectSettings', status);
    final returnedSettings =
        EngineProjectSettings.tryReadFromLifecycleResult(result) ?? settings;
    state = state.copyWith(projectSettings: () => returnedSettings);
  }

  Future<EngineProjectSnapshot> getProjectSnapshot() async {
    if (!state.initialized) {
      throw StateError('Engine is not initialized.');
    }
    if (!state.projectReady) {
      throw StateError('No active project.');
    }
    final result = await _lifecycle.invokeMethod<Object>('getProjectSnapshot');
    final status = EngineProjectSettings.statusCodeFromLifecycleResult(result);
    _throwIfEngineStatusFailed('getProjectSnapshot', status);
    final snapshot = EngineProjectSnapshot.readFromLifecycleResult(result);
    state = state.copyWith(projectSnapshot: () => snapshot);
    return snapshot;
  }

  Future<int> createComposition({
    required int width,
    required int height,
    required int durationFrames,
  }) async {
    if (!state.initialized) {
      throw StateError('Engine is not initialized.');
    }
    if (!state.projectReady) {
      throw StateError('No active project.');
    }
    final result = await _lifecycle.invokeMethod<Map<dynamic, dynamic>>(
      'createComposition',
      {'width': width, 'height': height, 'durationFrames': durationFrames},
    );
    final status = result?['statusCode'] as int?;
    _throwIfEngineStatusFailed('createComposition', status);
    final snapshot = EngineProjectSnapshot.tryReadFromLifecycleResult(result);
    if (snapshot != null) {
      state = state.copyWith(projectSnapshot: () => snapshot);
    }
    final id = result?['compositionId'];
    if (id is! int) {
      throw PlatformException(
        code: 'ENGINE_INVALID_RESPONSE',
        message: 'Engine createComposition response missing compositionId.',
      );
    }
    return id;
  }

  Future<void> updateCompositionSettings({
    required int compositionId,
    required EngineProjectSettings settings,
  }) async {
    if (!state.initialized) {
      throw StateError('Engine is not initialized.');
    }
    if (!state.projectReady) {
      throw StateError('No active project.');
    }
    final payload = settings.toMethodChannelPayload()
      ..['compositionId'] = compositionId;
    final status = await _lifecycle.invokeMethod<int>(
      'updateCompositionSettings',
      payload,
    );
    _throwIfEngineStatusFailed('updateCompositionSettings', status);
  }

  Future<void> setDefaultComposition(int compositionId) async {
    if (!state.initialized) {
      throw StateError('Engine is not initialized.');
    }
    final result = await _lifecycle.invokeMethod<Object>(
      'setDefaultComposition',
      {'compositionId': compositionId},
    );
    final status = EngineProjectSettings.statusCodeFromLifecycleResult(result);
    _throwIfEngineStatusFailed('setDefaultComposition', status);
    final snapshot = EngineProjectSnapshot.tryReadFromLifecycleResult(result);
    if (snapshot != null) {
      state = state.copyWith(projectSnapshot: () => snapshot);
    }
  }

  Future<void> renameComposition({
    required int compositionId,
    required String name,
  }) async {
    if (!state.initialized) {
      throw StateError('Engine is not initialized.');
    }
    if (!state.projectReady) {
      throw StateError('No active project.');
    }
    final result = await _lifecycle.invokeMethod<Object>('renameComposition', {
      'compositionId': compositionId,
      'name': name,
    });
    final status = EngineProjectSettings.statusCodeFromLifecycleResult(result);
    _throwIfEngineStatusFailed('renameComposition', status);
    final snapshot = EngineProjectSnapshot.tryReadFromLifecycleResult(result);
    if (snapshot != null) {
      state = state.copyWith(projectSnapshot: () => snapshot);
    }
  }

  Future<int> createRasterLayer({
    required int compositionId,
    EngineRasterExposureMode exposureMode =
        EngineRasterExposureMode.holdUntilNext,
  }) async {
    if (!state.initialized) {
      throw StateError('Engine is not initialized.');
    }
    final result = await _lifecycle
        .invokeMethod<Map<dynamic, dynamic>>('createRasterLayer', {
          'compositionId': compositionId,
          'sourceCompositionId': 0,
          'exposureMode': exposureMode.value,
        });
    final status = result?['statusCode'] as int?;
    _throwIfEngineStatusFailed('createRasterLayer', status);
    final id = result?['layerId'];
    if (id is! int) {
      throw PlatformException(
        code: 'ENGINE_INVALID_RESPONSE',
        message: 'Engine createRasterLayer response missing layerId.',
      );
    }
    return id;
  }

  Future<int> createCompositionLayer({
    required int compositionId,
    required int sourceCompositionId,
  }) async {
    if (!state.initialized) {
      throw StateError('Engine is not initialized.');
    }
    final result = await _lifecycle
        .invokeMethod<Map<dynamic, dynamic>>('createCompositionLayer', {
          'compositionId': compositionId,
          'sourceCompositionId': sourceCompositionId,
          'exposureMode': EngineRasterExposureMode.holdUntilNext.value,
        });
    final status = result?['statusCode'] as int?;
    _throwIfEngineStatusFailed('createCompositionLayer', status);
    final id = result?['layerId'];
    if (id is! int) {
      throw PlatformException(
        code: 'ENGINE_INVALID_RESPONSE',
        message: 'Engine createCompositionLayer response missing layerId.',
      );
    }
    return id;
  }

  Future<void> setActiveComposition(int compositionId) async {
    if (!state.initialized) {
      throw StateError('Engine is not initialized.');
    }
    final status = await _lifecycle.invokeMethod<int>('setActiveComposition', {
      'compositionId': compositionId,
    });
    _throwIfEngineStatusFailed('setActiveComposition', status);
    final snapshot = state.projectSnapshot;
    if (snapshot != null &&
        snapshot.compositions.any(
          (composition) => composition.id == compositionId,
        )) {
      state = state.copyWith(
        projectSnapshot: () => EngineProjectSnapshot(
          defaultCompositionId: snapshot.defaultCompositionId,
          activeCompositionId: compositionId,
          compositions: snapshot.compositions,
        ),
      );
    }
  }

  Future<void> setActiveLayer({
    required int compositionId,
    required int layerId,
  }) async {
    if (!state.initialized) {
      throw StateError('Engine is not initialized.');
    }
    final status = await _lifecycle.invokeMethod<int>('setActiveLayer', {
      'compositionId': compositionId,
      'layerId': layerId,
    });
    _throwIfEngineStatusFailed('setActiveLayer', status);
  }

  Future<EngineCompositionLayerList> getCompositionLayers(
    int compositionId,
  ) async {
    if (!state.initialized) {
      throw StateError('Engine is not initialized.');
    }
    if (!state.projectReady) {
      throw StateError('No active project.');
    }
    final result = await _lifecycle.invokeMethod<Object>(
      'getCompositionLayers',
      {'compositionId': compositionId},
    );
    final status = EngineProjectSettings.statusCodeFromLifecycleResult(result);
    _throwIfEngineStatusFailed('getCompositionLayers', status);
    return EngineCompositionLayerList.readFromLifecycleResult(result);
  }

  Future<void> renameLayer({
    required int compositionId,
    required int layerId,
    required String name,
  }) async {
    if (!state.initialized) {
      throw StateError('Engine is not initialized.');
    }
    if (!state.projectReady) {
      throw StateError('No active project.');
    }
    final status = await _lifecycle.invokeMethod<int>('renameLayer', {
      'compositionId': compositionId,
      'layerId': layerId,
      'name': name,
    });
    _throwIfEngineStatusFailed('renameLayer', status);
  }

  Future<void> setLayerVisible({
    required int compositionId,
    required int layerId,
    required bool visible,
  }) async {
    if (!state.initialized) {
      throw StateError('Engine is not initialized.');
    }
    if (!state.projectReady) {
      throw StateError('No active project.');
    }
    final status = await _lifecycle.invokeMethod<int>('setLayerVisible', {
      'compositionId': compositionId,
      'layerId': layerId,
      'visible': visible,
    });
    _throwIfEngineStatusFailed('setLayerVisible', status);
  }

  Future<void> deleteLayer({
    required int compositionId,
    required int layerId,
  }) async {
    if (!state.initialized) {
      throw StateError('Engine is not initialized.');
    }
    if (!state.projectReady) {
      throw StateError('No active project.');
    }
    final status = await _lifecycle.invokeMethod<int>('deleteLayer', {
      'compositionId': compositionId,
      'layerId': layerId,
    });
    _throwIfEngineStatusFailed('deleteLayer', status);
  }

  Future<void> moveLayer({
    required int compositionId,
    required int layerId,
    required int beforeLayerId,
  }) async {
    if (!state.initialized) {
      throw StateError('Engine is not initialized.');
    }
    if (!state.projectReady) {
      throw StateError('No active project.');
    }
    final status = await _lifecycle.invokeMethod<int>('moveLayer', {
      'compositionId': compositionId,
      'layerId': layerId,
      'beforeLayerId': beforeLayerId,
    });
    _throwIfEngineStatusFailed('moveLayer', status);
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
