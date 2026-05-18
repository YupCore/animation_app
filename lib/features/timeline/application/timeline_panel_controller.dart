import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'timeline_panel_controller.g.dart';

@Riverpod(keepAlive: true)
class TimelinePanelController extends _$TimelinePanelController {
  @override
  TimelinePanelState build() => TimelinePanelState.initial();

  Future<void> refreshActiveCompositionLayers() async {
    final engineState = ref.read(engineServiceProvider);
    if (!engineState.initialized || !engineState.projectReady) {
      clearLayers();
      return;
    }

    final compositionId = ref
        .read(viewportPanelControllerProvider)
        .activeCompositionId;
    if (compositionId <= 0) {
      clearLayers();
      return;
    }

    final keepCurrentRows =
        state.activeCompositionId == compositionId &&
        state.layers.every((layer) => layer.compositionId == compositionId);
    state = state.copyWith(
      activeCompositionId: () => compositionId,
      activeLayerId: keepCurrentRows ? state.activeLayerId : 0,
      layers: keepCurrentRows ? state.layers : const <EngineLayerSnapshot>[],
      inlineRenameLayerId: keepCurrentRows ? state.inlineRenameLayerId : 0,
      inlineRenameRequestId: keepCurrentRows ? state.inlineRenameRequestId : 0,
      activeFrame: keepCurrentRows ? state.activeFrame : 0,
      loading: true,
      errorMessage: () => null,
    );
    try {
      final layerList = await ref
          .read(engineServiceProvider.notifier)
          .getCompositionLayers(compositionId);
      if (ref.read(viewportPanelControllerProvider).activeCompositionId !=
          layerList.compositionId) {
        return;
      }
      applyActiveCompositionLayers(layerList);
    } catch (error) {
      state = state.copyWith(
        loading: false,
        errorMessage: () => error.toString(),
      );
    }
  }

  void applyActiveCompositionLayers(EngineCompositionLayerList layerList) {
    final sameComposition =
        state.activeCompositionId == layerList.compositionId;
    final keepInlineRename =
        sameComposition &&
        state.inlineRenameLayerId != 0 &&
        layerList.layers.any((layer) => layer.id == state.inlineRenameLayerId);
    state = state.copyWith(
      activeCompositionId: () => layerList.compositionId,
      activeLayerId: layerList.activeLayerId,
      activeFrame: sameComposition ? state.activeFrame : 0,
      layers: layerList.layers,
      inlineRenameLayerId: keepInlineRename ? state.inlineRenameLayerId : 0,
      inlineRenameRequestId: keepInlineRename ? state.inlineRenameRequestId : 0,
      loading: false,
      errorMessage: () => null,
    );
  }

  Future<void> createRasterLayerAndEditName() async {
    final engineState = ref.read(engineServiceProvider);
    if (!engineState.initialized || !engineState.projectReady) {
      return;
    }
    final compositionId = ref
        .read(viewportPanelControllerProvider)
        .activeCompositionId;
    if (compositionId <= 0) {
      return;
    }

    state = state.copyWith(loading: true, errorMessage: () => null);
    try {
      final layerId = await ref
          .read(engineServiceProvider.notifier)
          .createRasterLayer(compositionId: compositionId);
      await ref
          .read(engineServiceProvider.notifier)
          .setActiveLayer(compositionId: compositionId, layerId: layerId);
      await refreshActiveCompositionLayers();
      if (state.activeCompositionId == compositionId &&
          state.layers.any((layer) => layer.id == layerId)) {
        state = state.copyWith(
          activeLayerId: layerId,
          inlineRenameLayerId: layerId,
          inlineRenameRequestId: state.inlineRenameRequestId + 1,
          errorMessage: () => null,
        );
      }
    } catch (error) {
      state = state.copyWith(
        loading: false,
        errorMessage: () => error.toString(),
      );
    }
  }

  bool canCreateCompositionLayerFromMedia(int sourceCompositionId) {
    final engineState = ref.read(engineServiceProvider);
    if (!engineState.initialized || !engineState.projectReady) {
      return false;
    }
    final snapshot = engineState.projectSnapshot;
    if (snapshot == null ||
        sourceCompositionId <= 0 ||
        sourceCompositionId == snapshot.defaultCompositionId ||
        !snapshot.compositions.any(
          (composition) => composition.id == sourceCompositionId,
        )) {
      return false;
    }
    final activeCompositionId = ref
        .read(viewportPanelControllerProvider)
        .activeCompositionId;
    return activeCompositionId > 0 &&
        sourceCompositionId != activeCompositionId;
  }

  Future<void> createCompositionLayerFromMedia(int sourceCompositionId) async {
    if (!canCreateCompositionLayerFromMedia(sourceCompositionId)) {
      return;
    }
    final compositionId = ref
        .read(viewportPanelControllerProvider)
        .activeCompositionId;

    state = state.copyWith(loading: true, errorMessage: () => null);
    try {
      final layerId = await ref
          .read(engineServiceProvider.notifier)
          .createCompositionLayer(
            compositionId: compositionId,
            sourceCompositionId: sourceCompositionId,
          );
      await ref
          .read(engineServiceProvider.notifier)
          .setActiveLayer(compositionId: compositionId, layerId: layerId);
      await refreshActiveCompositionLayers();
      if (state.activeCompositionId == compositionId &&
          state.layers.any((layer) => layer.id == layerId)) {
        state = state.copyWith(
          activeLayerId: layerId,
          errorMessage: () => null,
        );
      }
    } catch (error) {
      state = state.copyWith(
        loading: false,
        errorMessage: () => error.toString(),
      );
    }
  }

  Future<void> renameLayer({
    required int compositionId,
    required int layerId,
    required String name,
  }) async {
    final trimmed = name.trim();
    if (trimmed.isEmpty) {
      return;
    }
    final existing = state.layers.where((layer) => layer.id == layerId);
    if (existing.isNotEmpty && existing.first.name == trimmed) {
      return;
    }
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .renameLayer(
            compositionId: compositionId,
            layerId: layerId,
            name: trimmed,
          );
      await refreshActiveCompositionLayers();
    } catch (error) {
      state = state.copyWith(
        loading: false,
        errorMessage: () => error.toString(),
      );
    }
  }

  Future<void> deleteLayer(EngineLayerSnapshot layer) async {
    final compositionId = _activeCompositionIdForLayer(layer);
    if (compositionId == null) {
      return;
    }
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .deleteLayer(compositionId: compositionId, layerId: layer.id);
      await refreshActiveCompositionLayers();
    } catch (error) {
      state = state.copyWith(
        loading: false,
        errorMessage: () => error.toString(),
      );
    }
  }

  Future<void> moveLayerToIndex({
    required int layerId,
    required int targetIndex,
  }) async {
    final layers = state.layers;
    final oldIndex = layers.indexWhere((layer) => layer.id == layerId);
    if (oldIndex < 0 || layers.length < 2) {
      return;
    }

    final boundedTargetIndex = targetIndex.clamp(0, layers.length);
    if (boundedTargetIndex == oldIndex || boundedTargetIndex == oldIndex + 1) {
      return;
    }

    final movingLayer = layers[oldIndex];
    final compositionId = _activeCompositionIdForLayer(movingLayer);
    if (compositionId == null) {
      return;
    }
    final remaining = [
      for (final layer in layers)
        if (layer.id != layerId) layer,
    ];
    final insertionIndex = boundedTargetIndex > oldIndex
        ? boundedTargetIndex - 1
        : boundedTargetIndex;
    final beforeLayerId = insertionIndex >= remaining.length
        ? 0
        : remaining[insertionIndex].id;

    try {
      await ref
          .read(engineServiceProvider.notifier)
          .moveLayer(
            compositionId: compositionId,
            layerId: layerId,
            beforeLayerId: beforeLayerId,
          );
      await refreshActiveCompositionLayers();
    } catch (error) {
      state = state.copyWith(
        loading: false,
        errorMessage: () => error.toString(),
      );
    }
  }

  void consumeInlineRenameRequest({
    required int layerId,
    required int requestId,
  }) {
    if (state.inlineRenameLayerId != layerId ||
        state.inlineRenameRequestId != requestId) {
      return;
    }
    state = state.copyWith(inlineRenameLayerId: 0, inlineRenameRequestId: 0);
  }

  Future<void> selectLayer(EngineLayerSnapshot layer) async {
    final compositionId = _activeCompositionIdForLayer(layer);
    if (compositionId == null) {
      return;
    }
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .setActiveLayer(compositionId: compositionId, layerId: layer.id);
      if (state.activeCompositionId == compositionId &&
          state.layers.any((entry) => entry.id == layer.id)) {
        state = state.copyWith(
          activeLayerId: layer.id,
          errorMessage: () => null,
        );
      }
    } catch (error) {
      state = state.copyWith(errorMessage: () => error.toString());
    }
  }

  Future<void> setActiveFrame(int frameIndex) async {
    if (frameIndex < 0 || frameIndex == state.activeFrame) {
      return;
    }
    final compositionId = state.activeCompositionId;
    if (compositionId == null || compositionId <= 0) {
      return;
    }
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .setActiveFrame(compositionId: compositionId, frameIndex: frameIndex);
      if (state.activeCompositionId == compositionId) {
        state = state.copyWith(
          activeFrame: frameIndex,
          errorMessage: () => null,
        );
      }
    } catch (error) {
      state = state.copyWith(errorMessage: () => error.toString());
    }
  }

  Future<void> createBlankFrameAtActiveFrame() {
    return _runActiveRasterFrameCommand(
      (engine, compositionId, layerId, frameIndex) => engine.createBlankFrame(
        compositionId: compositionId,
        layerId: layerId,
        frameIndex: frameIndex,
      ),
    );
  }

  Future<void> duplicateDrawingAtActiveFrame() {
    return _runActiveRasterFrameCommand(
      (engine, compositionId, layerId, frameIndex) => engine.duplicateDrawing(
        compositionId: compositionId,
        layerId: layerId,
        frameIndex: frameIndex,
      ),
    );
  }

  Future<void> duplicateLinkedDrawingAtActiveFrame() {
    return _runActiveRasterFrameCommand(
      (engine, compositionId, layerId, frameIndex) =>
          engine.duplicateLinkedDrawing(
            compositionId: compositionId,
            layerId: layerId,
            frameIndex: frameIndex,
          ),
    );
  }

  Future<void> insertHoldFrameAtActiveFrame() {
    return _runActiveRasterFrameCommand(
      (engine, compositionId, layerId, frameIndex) => engine.insertHoldFrame(
        compositionId: compositionId,
        layerId: layerId,
        frameIndex: frameIndex,
      ),
    );
  }

  Future<void> clearExposureAtActiveFrame() {
    return _runActiveRasterFrameCommand(
      (engine, compositionId, layerId, frameIndex) => engine.clearExposure(
        compositionId: compositionId,
        layerId: layerId,
        frameIndex: frameIndex,
      ),
    );
  }

  Future<void> toggleLayerVisibility(EngineLayerSnapshot layer) async {
    final compositionId = _activeCompositionIdForLayer(layer);
    if (compositionId == null) {
      return;
    }
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .setLayerVisible(
            compositionId: compositionId,
            layerId: layer.id,
            visible: !layer.visible,
          );
      await refreshActiveCompositionLayers();
    } catch (error) {
      state = state.copyWith(
        loading: false,
        errorMessage: () => error.toString(),
      );
    }
  }

  void clearLayers() {
    if (state.activeCompositionId == null &&
        state.activeLayerId == 0 &&
        state.layers.isEmpty &&
        state.inlineRenameLayerId == 0 &&
        state.inlineRenameRequestId == 0 &&
        !state.loading &&
        state.errorMessage == null) {
      return;
    }
    state = TimelinePanelState.initial();
  }

  int? _activeCompositionIdForLayer(EngineLayerSnapshot layer) {
    final compositionId = state.activeCompositionId;
    if (compositionId != null && compositionId != layer.compositionId) {
      return null;
    }
    return compositionId ?? layer.compositionId;
  }

  Future<void> _runActiveRasterFrameCommand(
    Future<void> Function(
      EngineService engine,
      int compositionId,
      int layerId,
      int frameIndex,
    )
    command,
  ) async {
    final compositionId = state.activeCompositionId;
    final layerId = state.activeLayerId;
    if (compositionId == null || compositionId <= 0 || layerId <= 0) {
      return;
    }
    final activeLayer = state.layers.where((layer) => layer.id == layerId);
    if (activeLayer.isEmpty ||
        activeLayer.first.kind != EngineLayerKind.raster) {
      return;
    }

    try {
      await command(
        ref.read(engineServiceProvider.notifier),
        compositionId,
        layerId,
        state.activeFrame,
      );
      state = state.copyWith(errorMessage: () => null);
    } catch (error) {
      state = state.copyWith(errorMessage: () => error.toString());
    }
  }
}
