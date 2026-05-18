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

    state = state.copyWith(
      activeCompositionId: () => compositionId,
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
    state = state.copyWith(
      activeCompositionId: () => layerList.compositionId,
      activeLayerId: layerList.activeLayerId,
      layers: layerList.layers,
      loading: false,
      errorMessage: () => null,
    );
  }

  Future<void> selectLayer(EngineLayerSnapshot layer) async {
    final compositionId = state.activeCompositionId ?? layer.compositionId;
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

  Future<void> toggleLayerVisibility(EngineLayerSnapshot layer) async {
    final compositionId = state.activeCompositionId ?? layer.compositionId;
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
        !state.loading &&
        state.errorMessage == null) {
      return;
    }
    state = TimelinePanelState.initial();
  }
}
