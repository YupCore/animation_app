import 'dart:async';

import 'package:animation_app/features/editor_shell/application/editor_preferences_controller.dart';
import 'package:animation_app/features/editor_shell/application/editor_history_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_history_models.dart';
import 'package:animation_app/features/editor_shell/domain/editor_preferences_models.dart';
import 'package:animation_app/features/timeline/application/timeline_graph_controller.dart';
import 'package:animation_app/features/timeline/application/history/timeline_native_undo_token_history.dart';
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
}
