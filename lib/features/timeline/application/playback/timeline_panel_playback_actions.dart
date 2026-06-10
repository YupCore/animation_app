part of '../timeline_panel_controller.dart';

// Extension methods on a Riverpod Notifier subclass are semantically the same
// as instance methods, but the analyzer still treats them as external and
// reports the protected/visibleForTesting members. The warnings are noise
// here; the extension can only be applied to TimelinePanelController.
// ignore_for_file: invalid_use_of_protected_member, invalid_use_of_visible_for_testing_member

extension TimelinePanelPlaybackActions on TimelinePanelController {
  // Called by range blocks, drop target, timeline command popovers. Keep provider facade stable.
  Future<void> setActiveFrame(int frameIndex) async {
    _scrubActive = false;
    _resumePlaybackAfterScrub = false;
    _playbackResumeFrameGate = null;
    _queuedScrubFrame = null;
    await _commitActiveFrame(frameIndex);
  }

  // Called by scroller pointer down. Keep provider facade stable.
  void beginScrub() {
    if (!_scrubActive) {
      _resumePlaybackAfterScrub = state.playbackActive;
      _scrubRollbackFrame = state.activeFrame;
      _playbackResumeFrameGate = null;
    }
    if (state.playbackActive) {
      setPlaybackActive(false);
    }
    _scrubActive = true;
    _queuedScrubFrame = null;
  }

  // Called by scroller pointer move. Keep provider facade stable.
  void scrubToFrame(int frameIndex) {
    if (state.durationFrames <= 0) {
      return;
    }
    final boundedFrame = frameIndex.clamp(0, state.durationFrames - 1).toInt();
    final compositionId = state.activeCompositionId;
    if (compositionId == null || compositionId <= 0) {
      return;
    }
    if (!_scrubActive) {
      beginScrub();
    }
    if (boundedFrame == state.activeFrame &&
        (_scrubCommitInFlight || _queuedScrubFrame == boundedFrame)) {
      return;
    }
    _queuedScrubFrame = boundedFrame;
    state = state.copyWith(
      activeFrame: boundedFrame,
      activeFrameCommitInFlight: true,
      errorMessage: () => null,
    );
    _pumpScrubCommit();
  }

  // Called by scroller pointer up. Keep provider facade stable.
  void endScrub() {
    _scrubActive = false;
    _pumpScrubCommit();
    _resumePlaybackAfterScrubIfIdle();
  }

  // Called by editor hotkeys. Keep provider facade stable.
  Future<void> stepActiveFrame(int delta) async {
    if (delta == 0 || state.durationFrames <= 0) {
      return;
    }
    await _commitActiveFrame(state.activeFrame + delta);
  }

  // Called by togglePlayback and timeline panel chrome. Keep provider facade stable.
  void setPlaybackActive(bool active) {
    if (active == state.playbackActive) {
      return;
    }
    final compositionId = state.activeCompositionId;
    if (active &&
        (compositionId == null ||
            compositionId <= 0 ||
            state.durationFrames <= 1)) {
      return;
    }

    if (_playbackTraceEnabled) {
      _logPlaybackTrace(
        'playback.toggle active=$active '
        'active_frame=${state.activeFrame} duration_frames=${state.durationFrames}',
      );
    }

    state = state.copyWith(
      playbackActive: active,
      activeFrameCommitInFlightForPlayback: active,
      previewBackPressureReason: active
          ? PreviewBackPressureReason.renderBusy
          : PreviewBackPressureReason.idle,
      errorMessage: active ? () => null : null,
    );
    if (active) {
      unawaited(_startNativePlayback(compositionId!));
    } else {
      _stopNativePlayback();
    }
  }

  // Called by editor hotkeys. Keep provider facade stable.
  void togglePlayback() {
    setPlaybackActive(!state.playbackActive);
  }

  Future<bool> _commitActiveFrame(int frameIndex) async {
    final boundedFrame = frameIndex.clamp(0, state.durationFrames - 1).toInt();
    if (boundedFrame == state.activeFrame) {
      return true;
    }
    final compositionId = state.activeCompositionId;
    if (compositionId == null || compositionId <= 0) {
      return false;
    }
    if (_playbackTraceEnabled) {
      _logPlaybackTrace(
        'scrub.start from=${state.activeFrame} to=$boundedFrame '
        'composition_id=$compositionId',
      );
    }
    final commitGeneration = ++_activeFrameCommitGeneration;
    state = state.copyWith(activeFrameCommitInFlight: true);
    final scrubStart = _playbackTraceEnabled ? DateTime.now() : null;
    try {
      await _sendActiveFrameToEngine(compositionId, boundedFrame);
      if (commitGeneration == _activeFrameCommitGeneration) {
        state = state.activeCompositionId == compositionId
            ? state.copyWith(
                activeFrame: boundedFrame,
                activeFrameCommitInFlight: false,
                errorMessage: () => null,
              )
            : state.copyWith(activeFrameCommitInFlight: false);
      }
      if (_playbackTraceEnabled && scrubStart != null) {
        _logPlaybackTrace(
          'scrub.end from=${state.activeFrame} to=$boundedFrame '
          'await_ms=${DateTime.now().difference(scrubStart).inMilliseconds}',
        );
      }
      return true;
    } catch (error) {
      if (commitGeneration == _activeFrameCommitGeneration) {
        state = state.copyWith(
          activeFrameCommitInFlight: false,
          errorMessage: () => error.toString(),
        );
      }
      if (_playbackTraceEnabled && scrubStart != null) {
        _logPlaybackTrace('scrub.error to=$boundedFrame error=$error');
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
      if (!_scrubActive && state.activeFrameCommitInFlight) {
        state = state.copyWith(activeFrameCommitInFlight: false);
      }
      return;
    }
    final compositionId = state.activeCompositionId;
    if (compositionId == null || compositionId <= 0) {
      _queuedScrubFrame = null;
      _scrubCommitInFlight = false;
      _resumePlaybackAfterScrub = false;
      state = state.copyWith(activeFrameCommitInFlight: false);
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
            if (state.activeCompositionId == compositionId) {
              state = state.copyWith(errorMessage: () => null);
            }
          })
          .catchError((Object error) {
            if (commitGeneration != _activeFrameCommitGeneration) {
              return;
            }
            final rollbackFrame = _scrubRollbackFrame ?? state.activeFrame;
            _queuedScrubFrame = null;
            _scrubActive = false;
            _resumePlaybackAfterScrub = false;
            state = state.copyWith(
              activeFrame: rollbackFrame,
              activeFrameCommitInFlight: false,
              errorMessage: () => error.toString(),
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
            if (!state.playbackActive) {
              state = state.copyWith(activeFrameCommitInFlight: false);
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
    if (!state.playbackActive) {
      _playbackResumeFrameGate = state.activeFrame;
      setPlaybackActive(true);
    }
  }

  void _syncNativePlaybackWithState() {
    final compositionId = state.activeCompositionId;
    if (state.playbackActive && compositionId != null && compositionId > 0) {
      unawaited(_startNativePlayback(compositionId));
    } else {
      _stopNativePlayback();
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
      if (state.playbackActive &&
          state.activeCompositionId == compositionId &&
          _nativePlaybackCompositionId == compositionId) {
        _nativePlaybackCompositionId = null;
        state = state.copyWith(
          playbackActive: false,
          activeFrameCommitInFlightForPlayback: false,
          previewBackPressureReason: PreviewBackPressureReason.idle,
          errorMessage: () => error.toString(),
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
      state = state.copyWith(
        activeFrameCommitInFlight: false,
        activeFrameCommitInFlightForPlayback: false,
        previewBackPressureReason: PreviewBackPressureReason.idle,
      );
    }
    return trackedStopFuture;
  }

  void _handlePresentationEvent(EnginePresentationEvent event) {
    if (state.activeCompositionId != event.compositionId) {
      return;
    }
    final eventFrame = _clampFrame(event.frameIndex, state.durationFrames);
    var shouldMirrorFrame =
        state.playbackActive && !state.activeFrameCommitInFlight;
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
    final frame = shouldMirrorFrame ? eventFrame : state.activeFrame;
    state = state.copyWith(
      activeFrame: frame,
      activeFrameCommitInFlightForPlayback: shouldMirrorFrame
          ? false
          : state.activeFrameCommitInFlightForPlayback,
      previewBackPressureReason: PreviewBackPressureReason.idle,
      lastPresentedFrame: blockedByPlaybackResumeGate
          ? state.lastPresentedFrame
          : eventFrame,
      previewRenderTimeUs: event.renderTimeUs,
      previewReadbackTimeUs: event.readbackTimeUs,
      previewPublishTimeUs: event.publishTimeUs,
      errorMessage: () => null,
    );
    if (_playbackTraceEnabled) {
      _logPlaybackTrace(
        'playback.publish event composition_id=${event.compositionId} '
        'frame_index=${event.frameIndex} render_us=${event.renderTimeUs} '
        'readback_us=${event.readbackTimeUs} publish_us=${event.publishTimeUs}',
      );
    }
  }
}
