import 'dart:async';
import 'dart:developer' as developer;
import 'dart:io';

import 'package:animation_app/features/editor_shell/application/editor_preferences_controller.dart';
import 'package:animation_app/features/editor_shell/application/editor_history_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_history_models.dart';
import 'package:animation_app/features/editor_shell/domain/editor_preferences_models.dart';
import 'package:animation_app/features/timeline/application/timeline_graph_controller.dart';
import 'package:animation_app/features/timeline/application/keyframes/timeline_channel_snapshot_io.dart';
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
import 'package:animation_app/shared/engine/engine_presentation_status.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter/foundation.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'timeline_panel_controller.g.dart';

part 'timeline_panel_refresh_actions.dart';
part 'timeline_panel_layer_actions.dart';
part 'playback/timeline_panel_playback_actions.dart';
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
  StreamSubscription<EnginePresentationEvent>? _presentationEventsSub;
  EngineService? _engineService;
  int? _nativePlaybackCompositionId;
  int _activeFrameCommitGeneration = 0;
  bool _scrubActive = false;
  bool _scrubCommitInFlight = false;
  bool _resumePlaybackAfterScrub = false;
  Future<void>? _nativePlaybackStopFuture;
  int? _playbackResumeFrameGate;
  int? _queuedScrubFrame;
  int? _scrubRollbackFrame;

  @override
  TimelinePanelState build() {
    final engineService = ref.read(engineServiceProvider.notifier);
    _engineService = engineService;
    _presentationEventsSub = engineService.presentationEvents.listen(
      _handlePresentationEvent,
      onError: (Object error, StackTrace stackTrace) {
        if (state.playbackActive) {
          state = state.copyWith(errorMessage: () => error.toString());
          setPlaybackActive(false);
        }
      },
    );
    ref.onDispose(() {
      unawaited(_presentationEventsSub?.cancel());
      _presentationEventsSub = null;
      final compositionId = _nativePlaybackCompositionId;
      _nativePlaybackCompositionId = null;
      _engineService = null;
      if (compositionId != null && compositionId > 0) {
        unawaited(
          engineService
              .setPreviewPlaybackActive(
                compositionId: compositionId,
                playing: false,
              )
              .catchError((Object _) {}),
        );
      }
    });
    return TimelinePanelState.initial();
  }

  TimelineSelectionState get _selectionState =>
      ref.read(timelineSelectionControllerProvider);
}

void _releaseNativeUndoTokenBestEffort(Ref ref, Uint8List? token) {
  if (token == null || token.isEmpty) {
    return;
  }
  try {
    unawaited(
      ref
          .read(engineServiceProvider.notifier)
          .releaseNativeUndoToken(token)
          .catchError((Object _) {}),
    );
  } catch (_) {}
}
