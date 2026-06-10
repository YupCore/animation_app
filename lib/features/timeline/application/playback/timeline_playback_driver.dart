// Native playback + scrub state machine extracted from
// `TimelinePanelController`. The controller still owns the public
// facade methods; this class owns the state machine fields and the
// presentation event subscription so the controller no longer needs
// the scrub/playback bookkeeping.
//
// All controller state access goes through the [getState]/[setState]
// callbacks, and the engine is reached through Riverpod's
// `engineServiceProvider`. Trace logging is delegated to the
// controller's `_playbackTraceEnabled` / `_logPlaybackTrace` so the
// hot-path trace flag stays in one place.
import 'dart:async';

import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/shared/engine/engine_presentation_status.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

class TimelinePlaybackDriver {
  TimelinePlaybackDriver({
    required this.ref,
    required this.getState,
    required this.setState,
    required this.isTraceEnabled,
    required this.logTrace,
  });

  final Ref ref;
  final TimelinePanelState Function() getState;
  final void Function(TimelinePanelState Function(TimelinePanelState)) setState;
  final bool Function() isTraceEnabled;
  final void Function(String) logTrace;

  TimelinePanelState get _state => getState();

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

  /// Subscribes to native presentation events. Must be called exactly
  /// once when the controller is built.
  void start() {
    final engineService = ref.read(engineServiceProvider.notifier);
    _engineService = engineService;
    _presentationEventsSub = engineService.presentationEvents.listen(
      _handlePresentationEvent,
      onError: (Object error, StackTrace stackTrace) =>
          _handlePresentationError(error),
    );
  }

  /// Releases the subscription and stops any in-flight native playback.
  /// Safe to call multiple times. Called from `ref.onDispose`, so it
  /// must not use `ref` again — use the cached [EngineService] instead.
  void dispose() {
    unawaited(_presentationEventsSub?.cancel());
    _presentationEventsSub = null;
    final compositionId = _nativePlaybackCompositionId;
    _nativePlaybackCompositionId = null;
    final engineService = _engineService;
    _engineService = null;
    if (compositionId != null && compositionId > 0 && engineService != null) {
      unawaited(
        engineService
            .setPreviewPlaybackActive(
              compositionId: compositionId,
              playing: false,
            )
            .catchError((Object _) {}),
      );
    }
  }

  // -------------------------------------------------------------------
  // Public facade — the controller's public methods delegate to these.
  // -------------------------------------------------------------------

  Future<void> setActiveFrame(int frameIndex) async {
    _scrubActive = false;
    _resumePlaybackAfterScrub = false;
    _playbackResumeFrameGate = null;
    _queuedScrubFrame = null;
    await _commitActiveFrame(frameIndex);
  }

  void beginScrub() {
    if (!_scrubActive) {
      _resumePlaybackAfterScrub = _state.playbackActive;
      _scrubRollbackFrame = _state.activeFrame;
      _playbackResumeFrameGate = null;
    }
    if (_state.playbackActive) {
      setPlaybackActive(false);
    }
    _scrubActive = true;
    _queuedScrubFrame = null;
  }

  void scrubToFrame(int frameIndex) {
    if (_state.durationFrames <= 0) {
      return;
    }
    final boundedFrame = frameIndex.clamp(0, _state.durationFrames - 1).toInt();
    final compositionId = _state.activeCompositionId;
    if (compositionId == null || compositionId <= 0) {
      return;
    }
    if (!_scrubActive) {
      beginScrub();
    }
    if (boundedFrame == _state.activeFrame &&
        (_scrubCommitInFlight || _queuedScrubFrame == boundedFrame)) {
      return;
    }
    _queuedScrubFrame = boundedFrame;
    setState(
      (s) => s.copyWith(
        activeFrame: boundedFrame,
        activeFrameCommitInFlight: true,
        errorMessage: () => null,
      ),
    );
    _pumpScrubCommit();
  }

  void endScrub() {
    _scrubActive = false;
    _pumpScrubCommit();
    _resumePlaybackAfterScrubIfIdle();
  }

  Future<void> stepActiveFrame(int delta) async {
    if (delta == 0 || _state.durationFrames <= 0) {
      return;
    }
    await _commitActiveFrame(_state.activeFrame + delta);
  }

  void setPlaybackActive(bool active) {
    if (active == _state.playbackActive) {
      return;
    }
    final compositionId = _state.activeCompositionId;
    if (active &&
        (compositionId == null ||
            compositionId <= 0 ||
            _state.durationFrames <= 1)) {
      return;
    }

    if (isTraceEnabled()) {
      logTrace(
        'playback.toggle active=$active '
        'active_frame=${_state.activeFrame} duration_frames=${_state.durationFrames}',
      );
    }

    setState(
      (s) => s.copyWith(
        playbackActive: active,
        activeFrameCommitInFlightForPlayback: active,
        previewBackPressureReason: active
            ? PreviewBackPressureReason.renderBusy
            : PreviewBackPressureReason.idle,
        errorMessage: active ? () => null : null,
      ),
    );
    if (active) {
      unawaited(_startNativePlayback(compositionId!));
    } else {
      _stopNativePlayback();
    }
  }

  void togglePlayback() {
    setPlaybackActive(!_state.playbackActive);
  }

  /// Re-asserts the current playback state to the engine. Called from
  /// the refresh path when the active composition changes so the
  /// native pump follows the new state.
  void syncNativePlaybackWithState() {
    final compositionId = _state.activeCompositionId;
    if (_state.playbackActive && compositionId != null && compositionId > 0) {
      unawaited(_startNativePlayback(compositionId));
    } else {
      _stopNativePlayback();
    }
  }

  /// Stops the native playback pump without changing the public
  /// playback state. Public so the refresh path can tear down the
  /// pump before a full layer/timeline reload.
  Future<void> stopNativePlayback() {
    return _stopNativePlayback();
  }

  // -------------------------------------------------------------------
  // Internal state machine.
  // -------------------------------------------------------------------

  Future<bool> _commitActiveFrame(int frameIndex) async {
    final boundedFrame = frameIndex.clamp(0, _state.durationFrames - 1).toInt();
    if (boundedFrame == _state.activeFrame) {
      return true;
    }
    final compositionId = _state.activeCompositionId;
    if (compositionId == null || compositionId <= 0) {
      return false;
    }
    if (isTraceEnabled()) {
      logTrace(
        'scrub.start from=${_state.activeFrame} to=$boundedFrame '
        'composition_id=$compositionId',
      );
    }
    final commitGeneration = ++_activeFrameCommitGeneration;
    setState((s) => s.copyWith(activeFrameCommitInFlight: true));
    final scrubStart = isTraceEnabled() ? DateTime.now() : null;
    try {
      await _sendActiveFrameToEngine(compositionId, boundedFrame);
      if (commitGeneration == _activeFrameCommitGeneration) {
        setState(
          (s) => s.activeCompositionId == compositionId
              ? s.copyWith(
                  activeFrame: boundedFrame,
                  activeFrameCommitInFlight: false,
                  errorMessage: () => null,
                )
              : s.copyWith(activeFrameCommitInFlight: false),
        );
      }
      if (isTraceEnabled() && scrubStart != null) {
        logTrace(
          'scrub.end from=${_state.activeFrame} to=$boundedFrame '
          'await_ms=${DateTime.now().difference(scrubStart).inMilliseconds}',
        );
      }
      return true;
    } catch (error) {
      if (commitGeneration == _activeFrameCommitGeneration) {
        setState(
          (s) => s.copyWith(
            activeFrameCommitInFlight: false,
            errorMessage: () => error.toString(),
          ),
        );
      }
      if (isTraceEnabled() && scrubStart != null) {
        logTrace('scrub.error to=$boundedFrame error=$error');
      }
      return false;
    }
  }

  Future<void> _sendActiveFrameToEngine(int compositionId, int frameIndex) {
    return ref
        .read(engineServiceProvider.notifier)
        .setActiveFrame(compositionId: compositionId, frameIndex: frameIndex);
  }

  Future<void> _requestPreviewFrameFromEngine(
    int compositionId,
    int frameIndex,
    int generation,
  ) {
    return ref
        .read(engineServiceProvider.notifier)
        .requestPreviewFrame(
          compositionId: compositionId,
          frameIndex: frameIndex,
          generation: generation,
        );
  }

  void _pumpScrubCommit() {
    if (_scrubCommitInFlight) {
      return;
    }
    final stopFuture = _nativePlaybackStopFuture;
    if (stopFuture != null) {
      unawaited(
        stopFuture.whenComplete(() {
          if (!_scrubCommitInFlight && _queuedScrubFrame != null) {
            _pumpScrubCommit();
          }
        }),
      );
      return;
    }
    final frame = _queuedScrubFrame;
    if (frame == null) {
      if (!_scrubActive && _state.activeFrameCommitInFlight) {
        setState((s) => s.copyWith(activeFrameCommitInFlight: false));
      }
      return;
    }
    final compositionId = _state.activeCompositionId;
    if (compositionId == null || compositionId <= 0) {
      _queuedScrubFrame = null;
      _scrubCommitInFlight = false;
      _resumePlaybackAfterScrub = false;
      setState((s) => s.copyWith(activeFrameCommitInFlight: false));
      return;
    }

    _queuedScrubFrame = null;
    _scrubCommitInFlight = true;
    final commitGeneration = ++_activeFrameCommitGeneration;
    unawaited(
      _requestPreviewFrameFromEngine(compositionId, frame, commitGeneration)
          .then((_) {
            if (commitGeneration != _activeFrameCommitGeneration) {
              return;
            }
            _scrubRollbackFrame = frame;
            if (_state.activeCompositionId == compositionId) {
              setState((s) => s.copyWith(errorMessage: () => null));
            }
          })
          .catchError((Object error) {
            if (commitGeneration != _activeFrameCommitGeneration) {
              return;
            }
            final rollbackFrame = _scrubRollbackFrame ?? _state.activeFrame;
            _queuedScrubFrame = null;
            _scrubActive = false;
            _resumePlaybackAfterScrub = false;
            setState(
              (s) => s.copyWith(
                activeFrame: rollbackFrame,
                activeFrameCommitInFlight: false,
                errorMessage: () => error.toString(),
              ),
            );
          })
          .whenComplete(() {
            _scrubCommitInFlight = false;
            if (commitGeneration != _activeFrameCommitGeneration) {
              _queuedScrubFrame = null;
              _scrubActive = false;
              _resumePlaybackAfterScrub = false;
              return;
            }
            if (_queuedScrubFrame != null) {
              _pumpScrubCommit();
              return;
            }
            if (!_state.playbackActive) {
              setState((s) => s.copyWith(activeFrameCommitInFlight: false));
            }
            _resumePlaybackAfterScrubIfIdle();
          }),
    );
  }

  void _resumePlaybackAfterScrubIfIdle() {
    if (!_resumePlaybackAfterScrub ||
        _scrubActive ||
        _scrubCommitInFlight ||
        _queuedScrubFrame != null) {
      return;
    }
    _resumePlaybackAfterScrub = false;
    if (!_state.playbackActive) {
      _playbackResumeFrameGate = _state.activeFrame;
      setPlaybackActive(true);
    }
  }

  Future<void> _startNativePlayback(int compositionId) async {
    final engineService =
        (_engineService ?? ref.read(engineServiceProvider.notifier))!;
    _nativePlaybackCompositionId = compositionId;
    try {
      await engineService.setPreviewPlaybackActive(
        compositionId: compositionId,
        playing: true,
      );
    } catch (error) {
      if (_state.playbackActive &&
          _state.activeCompositionId == compositionId &&
          _nativePlaybackCompositionId == compositionId) {
        _nativePlaybackCompositionId = null;
        setState(
          (s) => s.copyWith(
            playbackActive: false,
            activeFrameCommitInFlightForPlayback: false,
            previewBackPressureReason: PreviewBackPressureReason.idle,
            errorMessage: () => error.toString(),
          ),
        );
      }
    }
  }

  Future<void> _stopNativePlayback({bool updateState = true}) {
    final compositionId = _nativePlaybackCompositionId;
    _nativePlaybackCompositionId = null;
    Future<void> stopFuture = Future<void>.value();
    if (compositionId != null && compositionId > 0) {
      final engineService =
          (_engineService ?? ref.read(engineServiceProvider.notifier))!;
      stopFuture = engineService
          .setPreviewPlaybackActive(
            compositionId: compositionId,
            playing: false,
          )
          .catchError((Object _) {});
    }
    late final Future<void> trackedStopFuture;
    trackedStopFuture = stopFuture.whenComplete(() {
      if (identical(_nativePlaybackStopFuture, trackedStopFuture)) {
        _nativePlaybackStopFuture = null;
      }
    });
    _nativePlaybackStopFuture = trackedStopFuture;
    if (updateState) {
      setState(
        (s) => s.copyWith(
          activeFrameCommitInFlight: false,
          activeFrameCommitInFlightForPlayback: false,
          previewBackPressureReason: PreviewBackPressureReason.idle,
        ),
      );
    }
    return trackedStopFuture;
  }

  void _handlePresentationEvent(EnginePresentationEvent event) {
    if (_state.activeCompositionId != event.compositionId) {
      return;
    }
    final eventFrame = _clampFrame(event.frameIndex, _state.durationFrames);
    var shouldMirrorFrame =
        _state.playbackActive && !_state.activeFrameCommitInFlight;
    var blockedByPlaybackResumeGate = false;
    final resumeGateFrame = _playbackResumeFrameGate;
    if (shouldMirrorFrame && resumeGateFrame != null) {
      final caughtUpToScrubFrame =
          eventFrame == resumeGateFrame || eventFrame == resumeGateFrame + 1;
      if (caughtUpToScrubFrame) {
        _playbackResumeFrameGate = null;
      } else {
        shouldMirrorFrame = false;
        blockedByPlaybackResumeGate = true;
      }
    }
    final frame = shouldMirrorFrame ? eventFrame : _state.activeFrame;
    setState(
      (s) => s.copyWith(
        activeFrame: frame,
        activeFrameCommitInFlightForPlayback: shouldMirrorFrame
            ? false
            : s.activeFrameCommitInFlightForPlayback,
        previewBackPressureReason: PreviewBackPressureReason.idle,
        lastPresentedFrame: blockedByPlaybackResumeGate
            ? s.lastPresentedFrame
            : eventFrame,
        previewRenderTimeUs: event.renderTimeUs,
        previewReadbackTimeUs: event.readbackTimeUs,
        previewPublishTimeUs: event.publishTimeUs,
        errorMessage: () => null,
      ),
    );
    if (isTraceEnabled()) {
      logTrace(
        'playback.publish event composition_id=${event.compositionId} '
        'frame_index=${event.frameIndex} render_us=${event.renderTimeUs} '
        'readback_us=${event.readbackTimeUs} publish_us=${event.publishTimeUs}',
      );
    }
  }

  void _handlePresentationError(Object error) {
    if (_state.playbackActive) {
      setState((s) => s.copyWith(errorMessage: () => error.toString()));
      setPlaybackActive(false);
    }
  }

  static int _clampFrame(int frameIndex, int durationFrames) {
    final maxFrame = durationFrames <= 0 ? 0 : durationFrames - 1;
    return frameIndex.clamp(0, maxFrame).toInt();
  }
}
