import 'dart:async';

import 'package:animation_app/features/editor_shell/application/editor_preferences_controller.dart';
import 'package:animation_app/features/editor_shell/application/editor_history_controller.dart';
import 'package:animation_app/features/editor_shell/application/native_undo_token_history.dart';
import 'package:animation_app/features/editor_shell/domain/editor_history_models.dart';
import 'package:animation_app/features/editor_shell/domain/editor_preferences_models.dart';
import 'package:animation_app/features/timeline/application/timeline_graph_controller.dart';
import 'package:animation_app/features/timeline/application/keyframes/timeline_channel_snapshot_io.dart';
import 'package:animation_app/features/timeline/application/playback/timeline_playback_driver.dart';
import 'package:animation_app/features/timeline/application/timeline_selection_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_cel_editing.dart';
import 'package:animation_app/features/timeline/domain/timeline_graph_edit.dart';
import 'package:animation_app/features/timeline/domain/timeline_selection_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_onion_skin_editing.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_range_editing.dart';
import 'package:animation_app/features/timeline/domain/timeline_timebase.dart';
import 'package:animation_app/features/timeline/domain/timeline_transform_editing.dart';
import 'package:animation_app/features/timeline/domain/timeline_transform_scope.dart';
import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';
import 'package:animation_app/features/timeline/domain/timeline_zoom_geometry.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/features/viewport/domain/viewport_transform_tool.dart';
import 'package:animation_app/shared/engine/engine_frame_library_provider.dart';
import 'package:animation_app/shared/engine/engine_effect_animation.dart';
import 'package:animation_app/shared/engine/engine_effect_parameter_utils.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter/foundation.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'timeline_panel_controller.g.dart';

part 'timeline_panel_refresh_actions.dart';
part 'timeline_panel_layer_actions.dart';
part 'raster_cels/timeline_panel_raster_cel_actions.dart';
part 'keyframes/timeline_panel_keyframe_actions.dart';
part 'timeline_panel_transform_actions.dart';
part 'timeline_panel_onion_actions.dart';

@Riverpod(keepAlive: true)
class TimelinePanelController extends _$TimelinePanelController {
  late final TimelinePlaybackDriver _playback;

  @override
  TimelinePanelState build() {
    _playback = TimelinePlaybackDriver(
      ref: ref,
      getState: () => state,
      setState: (updater) => state = updater(state),
    );
    ref.onDispose(_playback.dispose);
    return TimelinePanelState.initial();
  }

  TimelineSelectionState get _selectionState =>
      ref.read(timelineSelectionControllerProvider);

  bool isLayerEditLocked(EngineLayerSnapshot layer) =>
      timelineLayerIsEditLocked(state, layer);

  void toggleLayerSoftLock(EngineLayerSnapshot layer) {
    final nextLocks = Set<TimelineLayerLockKey>.from(state.softLockedLayerIds);
    final key = timelineLayerLockKeyForLayer(layer);
    if (!nextLocks.remove(key)) {
      nextLocks.add(key);
    }
    state = state.copyWith(
      softLockedLayerIds: nextLocks,
      errorMessage: () => null,
    );
  }

  // ---- Playback public facade. The state machine lives in
  // ---- `TimelinePlaybackDriver`; these methods just forward so the
  // ---- call sites can stay stable across refactors. ----

  Future<void> setActiveFrame(int frameIndex) =>
      _playback.setActiveFrame(frameIndex);

  void beginScrub() => _playback.beginScrub();

  void scrubToFrame(int frameIndex) => _playback.scrubToFrame(frameIndex);

  void endScrub() => _playback.endScrub();

  Future<void> stepActiveFrame(int delta) => _playback.stepActiveFrame(delta);

  @visibleForTesting
  void setPlaybackActive(bool active) => _playback.setPlaybackActive(active);

  void togglePlayback() => _playback.togglePlayback();

  // Called by right panel audio UI. Keep provider facade stable.
  Future<void> setAudioLayerProperties(
    EngineLayerSnapshot layer, {
    required TimelineAudioLayerProperties properties,
  }) async {
    final compositionId = _activeCompositionIdForLayer(layer);
    if (compositionId == null || compositionId <= 0 || layer.id <= 0) {
      return;
    }
    if (isLayerEditLocked(layer) || layer.kind != EngineLayerKind.audio) {
      return;
    }
    final before = timelineSampleAudioLayerProperties(
      layer: layer,
      groups: state.animatedPropertyGroupsByLayerId[layer.id] ?? const [],
      frameIndex: state.activeFrame,
    );
    final after = _normalizeAudioLayerProperties(properties);
    if (before == after) {
      return;
    }
    await ref
        .read(editorHistoryControllerProvider.notifier)
        .perform(
          ValueChangeHistoryCommand<TimelineAudioLayerProperties>(
            label: 'Audio Layer Properties',
            before: before,
            after: after,
            apply: (ref, value) => ref
                .read(timelinePanelControllerProvider.notifier)
                ._applyAudioLayerProperties(
                  layer: layer,
                  compositionId: compositionId,
                  properties: value,
                ),
          ),
        );
  }

  Future<void> _applyAudioLayerProperties({
    required EngineLayerSnapshot layer,
    required int compositionId,
    required TimelineAudioLayerProperties properties,
  }) async {
    if (compositionId <= 0 || layer.id <= 0) {
      return;
    }
    if (isLayerEditLocked(layer) || layer.kind != EngineLayerKind.audio) {
      return;
    }
    final normalized = _normalizeAudioLayerProperties(properties);
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .setAudioLayerProperties(
            compositionId: compositionId,
            layerId: layer.id,
            gain: normalized.gain,
            pan: normalized.pan,
            muted: normalized.muted,
            solo: normalized.solo,
          );
    } catch (error) {
      state = state.copyWith(
        loading: false,
        errorMessage: () => 'Audio layer properties command failed: $error',
      );
      return;
    }
    await _refreshLayersAndTimelineAfter(
      'audio layer properties command',
      compositionId,
    );
  }

  TimelineAudioLayerProperties _normalizeAudioLayerProperties(
    TimelineAudioLayerProperties properties,
  ) {
    return TimelineAudioLayerProperties(
      gain: properties.gain,
      pan: properties.pan.clamp(-1.0, 1.0).toDouble(),
      muted: properties.muted,
      solo: properties.solo,
    );
  }
}
