import 'package:animation_app/features/editor_shell/application/editor_project_session_controller.dart';
import 'package:animation_app/features/editor_shell/application/project_startup_controller.dart';
import 'package:animation_app/shared/engine/engine_composition_settings.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart' as riverpod;
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'media_panel_controller.g.dart';

@Riverpod(keepAlive: true)
MediaPanelController mediaPanelController(Ref ref) => MediaPanelController(ref);

final mediaBrowserControllerProvider =
    riverpod.NotifierProvider<MediaBrowserController, MediaBrowserState>(
      MediaBrowserController.new,
    );

enum MediaBrowserLocationKind {
  root,
  paintLayerFramesRoot,
  sharedFrames,
  unusedFrames,
  layerFrames,
}

class MediaBrowserState {
  const MediaBrowserState({
    this.location = MediaBrowserLocationKind.root,
    this.compositionId = 0,
    this.layerId = 0,
    this.itemSize = 104,
  });

  final MediaBrowserLocationKind location;
  final int compositionId;
  final int layerId;
  final double itemSize;

  MediaBrowserState copyWith({
    MediaBrowserLocationKind? location,
    int? compositionId,
    int? layerId,
    double? itemSize,
  }) {
    return MediaBrowserState(
      location: location ?? this.location,
      compositionId: compositionId ?? this.compositionId,
      layerId: layerId ?? this.layerId,
      itemSize: itemSize ?? this.itemSize,
    );
  }
}

class MediaBrowserController extends riverpod.Notifier<MediaBrowserState> {
  @override
  MediaBrowserState build() => const MediaBrowserState();

  bool get canGoUp => state.location != MediaBrowserLocationKind.root;

  void goUp() {
    switch (state.location) {
      case MediaBrowserLocationKind.root:
        return;
      case MediaBrowserLocationKind.paintLayerFramesRoot:
        openRoot();
      case MediaBrowserLocationKind.sharedFrames:
      case MediaBrowserLocationKind.unusedFrames:
      case MediaBrowserLocationKind.layerFrames:
        openPaintLayerFrames();
    }
  }

  void openRoot() {
    state = state.copyWith(
      location: MediaBrowserLocationKind.root,
      compositionId: 0,
      layerId: 0,
    );
  }

  void openPaintLayerFrames() {
    state = state.copyWith(
      location: MediaBrowserLocationKind.paintLayerFramesRoot,
      compositionId: 0,
      layerId: 0,
    );
  }

  void openSharedFrames() {
    state = state.copyWith(
      location: MediaBrowserLocationKind.sharedFrames,
      compositionId: 0,
      layerId: 0,
    );
  }

  void openUnusedFrames() {
    state = state.copyWith(
      location: MediaBrowserLocationKind.unusedFrames,
      compositionId: 0,
      layerId: 0,
    );
  }

  void openLayerFrames({required int compositionId, required int layerId}) {
    state = state.copyWith(
      location: MediaBrowserLocationKind.layerFrames,
      compositionId: compositionId,
      layerId: layerId,
    );
  }

  void setItemSize(double itemSize) {
    state = state.copyWith(itemSize: itemSize.clamp(72, 168).toDouble());
  }
}

class MediaPanelController {
  const MediaPanelController(this._ref);

  final Ref _ref;

  Future<void> openComposition(int compositionId) async {
    await _ref
        .read(editorProjectSessionControllerProvider)
        .openComposition(compositionId);
  }

  void createComposition() {
    _ref
        .read(projectStartupControllerProvider.notifier)
        .openCreateCompositionWindow();
  }

  Future<void> updateCompositionSettings({
    required int compositionId,
    required EngineCompositionSettings settings,
  }) async {
    await _ref
        .read(editorProjectSessionControllerProvider)
        .updateCompositionSettings(
          compositionId: compositionId,
          settings: settings,
        );
  }

  Future<void> renameComposition({
    required int compositionId,
    required String name,
  }) async {
    await _ref
        .read(editorProjectSessionControllerProvider)
        .renameComposition(compositionId: compositionId, name: name);
  }

  Future<void> setDefaultComposition(int compositionId) async {
    await _ref
        .read(editorProjectSessionControllerProvider)
        .setDefaultComposition(compositionId);
  }

  Future<void> deleteComposition(int compositionId) async {
    await _ref
        .read(editorProjectSessionControllerProvider)
        .deleteComposition(compositionId);
  }
}
