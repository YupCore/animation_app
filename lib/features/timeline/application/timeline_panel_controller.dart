import 'dart:async';
import 'dart:developer' as developer;
import 'dart:io';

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

// Playback hot-path tracing. Mirrors ANIMATIONAPP_PLAYBACK_TRACE on the
// native side. When enabled, the controller logs native playback start/stop
// requests and presentation events. Off by default; flip it on in dev with:
//   flutter run --dart-define=ANIMATIONAPP_PLAYBACK_TRACE=true
// or set the env var on the host before launching the app.
bool get _playbackTraceEnabled {
  if (_playbackTraceOverride != null) {
    return _playbackTraceOverride!;
  }
  return _envTruthy(Platform.environment['ANIMATIONAPP_PLAYBACK_TRACE']);
}

bool? _playbackTraceOverride;

@visibleForTesting
void debugSetPlaybackTraceEnabled(bool? value) {
  _playbackTraceOverride = value;
}

void _logPlaybackTrace(String message) {
  developer.log(message, name: 'playback.trace');
}

bool _envTruthy(String? value) {
  if (value == null || value.isEmpty) {
    return false;
  }
  switch (value.toLowerCase()) {
    case '1':
    case 'true':
    case 'yes':
    case 'on':
      return true;
    default:
      return false;
  }
}

@Riverpod(keepAlive: true)
class TimelinePanelController extends _$TimelinePanelController {
  late final TimelinePlaybackDriver _playback;

  @override
  TimelinePanelState build() {
    _playback = TimelinePlaybackDriver(
      ref: ref,
      getState: () => state,
      setState: (updater) => state = updater(state),
      isTraceEnabled: () => _playbackTraceEnabled,
      logTrace: _logPlaybackTrace,
    );
    _playback.start();
    ref.onDispose(_playback.dispose);
    return TimelinePanelState.initial();
  }

  TimelineSelectionState get _selectionState =>
      ref.read(timelineSelectionControllerProvider);

  // ---- Playback public facade. State machine lives in
  // ---- `TimelinePlaybackDriver`; these methods just forward. Keep
  // ---- the call sites stable.

  // Called by range blocks, drop target, timeline command popovers. Keep provider facade stable.
  Future<void> setActiveFrame(int frameIndex) =>
      _playback.setActiveFrame(frameIndex);

  // Called by scroller pointer down. Keep provider facade stable.
  void beginScrub() => _playback.beginScrub();

  // Called by scroller pointer move. Keep provider facade stable.
  void scrubToFrame(int frameIndex) => _playback.scrubToFrame(frameIndex);

  // Called by scroller pointer up. Keep provider facade stable.
  void endScrub() => _playback.endScrub();

  // Called by editor hotkeys. Keep provider facade stable.
  Future<void> stepActiveFrame(int delta) => _playback.stepActiveFrame(delta);

  // Called by togglePlayback and timeline panel chrome. Keep provider facade stable.
  void setPlaybackActive(bool active) => _playback.setPlaybackActive(active);

  // Called by editor hotkeys. Keep provider facade stable.
  void togglePlayback() => _playback.togglePlayback();

  /// Re-asserts the current playback state to the native engine. Called
  /// from the refresh path when the active composition changes.
  void syncNativePlaybackWithState() => _playback.syncNativePlaybackWithState();

  /// Stops the native playback pump. Called from the refresh path
  /// before a full layer/timeline reload.
  Future<void> stopNativePlayback() => _playback.stopNativePlayback();
}
