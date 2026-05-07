import 'dart:io';

import 'package:file_picker/file_picker.dart';
import 'package:flutter/services.dart';
import 'package:path/path.dart' as p;
import 'package:path_provider/path_provider.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

import 'engine_input.dart';

part 'engine_service.g.dart';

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
    currentFilePath:
        currentFilePath != null ? currentFilePath() : this.currentFilePath,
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

  void setBrushColor(double r, double g, double b, double a) {
    if (!state.initialized) return;
    _lifecycle.invokeMethod<void>('setBrushColor', {
      'r': r,
      'g': g,
      'b': b,
      'a': a,
    });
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
