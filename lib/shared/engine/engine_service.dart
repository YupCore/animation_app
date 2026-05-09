import 'dart:io';

import 'package:file_picker/file_picker.dart';
import 'package:flutter/services.dart';
import 'package:path/path.dart' as p;
import 'package:path_provider/path_provider.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

import 'engine_input.dart';

part 'engine_service.g.dart';

/// Command types for engine communication.
///
/// Uses MessagePack-style binary encoding for efficient serialization.
/// The native side expects binary payloads that are MessagePack-encoded.
enum EngineCommandType {
  brushSettings(0),
  ;

  const EngineCommandType(this.value);
  final int value;
}

/// Response from an engine command.
///
/// Contains a status code and optional binary payload.
/// The payload uses MessagePack encoding for structured data.
class EngineResponse {
  final int statusCode;
  final Uint8List? payload;

  const EngineResponse({
    required this.statusCode,
    this.payload,
  });

  bool get isSuccess => statusCode == 0;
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

  void resize(int width, int height) {
    if (!state.initialized) return;
    _lifecycle.invokeMethod<void>('resize', {'width': width, 'height': height});
  }

  void save(String path) {
    if (!state.initialized) return;
    _lifecycle.invokeMethod<void>('save', {'path': path});
    state = state.copyWith(currentFilePath: () => path);
  }

  void load(String path) {
    if (!state.initialized) return;
    _lifecycle.invokeMethod<void>('load', {'path': path});
    state = state.copyWith(currentFilePath: () => path);
  }

  void postPointer(EnginePointerEvent event) {
    if (!state.initialized) return;
    _input.invokeMethod<void>('pointer', event.toMap());
  }

  /// Sends a command to the native engine using MessagePack-encoded payload.
  ///
  /// The communication pipeline uses:
  /// - Dart side: MethodChannel with binary payload
  /// - Native side: MessagePack deserialization in engine_post_command
  ///
  /// [type] is the command type enum value.
  /// [payload] is the MessagePack-encoded binary data (can be null for commands
  /// that don't require parameters).
  ///
  /// Returns an [EngineResponse] with statusCode and optional response payload.
  Future<EngineResponse> invokeEngineCommand(
    EngineCommandType type, {
    Uint8List? payload,
  }) async {
    if (!state.initialized) {
      return const EngineResponse(statusCode: -1);
    }

    try {
      final result = await _lifecycle.invokeMethod<Map<dynamic, dynamic>>(
        'engineCommand',
        {
          'type': type.value,
          'payload': payload ?? Uint8List(0),
        },
      );

      if (result == null) {
        return const EngineResponse(statusCode: -1);
      }

      final statusCode = result['statusCode'] as int? ?? -1;
      final payloadBytes = result['payload'];
      final responsePayload =
          payloadBytes is Uint8List ? payloadBytes : null;

      return EngineResponse(
        statusCode: statusCode,
        payload: responsePayload,
      );
    } catch (e) {
      return const EngineResponse(statusCode: -1);
    }
  }

  // Save to current file if known; otherwise show picker (same as Save As).
  Future<void> saveWithDialog() async {
    if (!state.initialized) return;
    final existing = state.currentFilePath;
    if (existing != null) {
      save(existing);
      return;
    }
    await saveAsWithDialog();
  }

  Future<void> saveAsWithDialog() async {
    if (!state.initialized) return;
    final path = await FilePicker.platform.saveFile(
      dialogTitle: 'Save Project',
      fileName: 'untitled.animproj',
      type: FileType.custom,
      allowedExtensions: ['animproj'],
    );
    if (path != null) save(path);
  }

  Future<void> loadWithDialog() async {
    if (!state.initialized) return;
    final result = await FilePicker.platform.pickFiles(
      dialogTitle: 'Open Project',
      type: FileType.custom,
      allowedExtensions: ['animproj'],
      allowMultiple: false,
    );
    final path = result?.files.singleOrNull?.path;
    if (path != null) load(path);
  }

  Future<void> disposeEngine() async {
    if (!state.initialized) return;
    await _lifecycle.invokeMethod<void>('dispose');
    state = const EngineState.initial();
  }
}
