import 'dart:async';

import 'package:animation_app/features/editor_shell/domain/hardware_capability_state.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

final hardwareCapabilityControllerProvider =
    NotifierProvider<HardwareCapabilityController, HardwareCapabilityState>(
      HardwareCapabilityController.new,
    );

class HardwareCapabilityController extends Notifier<HardwareCapabilityState> {
  Completer<void>? _activeOperation;
  bool _startupProbeCompleted = false;

  @override
  HardwareCapabilityState build() => const HardwareCapabilityState();

  Future<void> initializeEngineAndProbe(int width, int height) async {
    if (width <= 0 || height <= 0) {
      return;
    }
    final existing = _activeOperation;
    if (existing != null) {
      return existing.future;
    }
    final engineState = ref.read(engineServiceProvider);
    if (engineState.initialized && _startupProbeCompleted) {
      return;
    }
    final engine = ref.read(engineServiceProvider.notifier);
    if (!ref.read(engineServiceProvider).initialized) {
      await engine.init(width, height);
    }
    if (_startupProbeCompleted) {
      return;
    }
    await _runProbe(
      HardwareCapabilityProbeSource.startup,
      windowOpen: false,
      action: () => engine.hardwareCapsStartupProbe(),
    );
    _startupProbeCompleted = true;
  }

  Future<void> recheckHardwareCapabilities() async {
    if (!ref.read(engineServiceProvider).initialized) {
      return;
    }
    final existing = _activeOperation;
    if (existing != null) {
      return existing.future;
    }
    return _runProbe(
      HardwareCapabilityProbeSource.manual,
      windowOpen: true,
      action: () =>
          ref.read(engineServiceProvider.notifier).hardwareCapsReprobe(),
    );
  }

  void closeWindow() {
    if (!state.canClose) {
      return;
    }
    state = state.copyWith(windowOpen: false);
  }

  Future<void> _runProbe(
    HardwareCapabilityProbeSource source, {
    required bool windowOpen,
    required Future<EngineHardwareCapsReprobeResult> Function() action,
  }) async {
    final completer = Completer<void>();
    _activeOperation = completer;
    state = HardwareCapabilityState.testing(
      source: source,
      windowOpen: windowOpen,
    );
    unawaited(_pollProgress(completer));
    await Future<void>.delayed(Duration.zero);
    try {
      final result = await action();
      state = state.copyWith(
        busy: false,
        result: () => result,
        errorMessage: () => null,
        progress: () => state.progress,
      );
    } catch (error) {
      state = state.copyWith(
        busy: false,
        result: () => null,
        errorMessage: () => error.toString(),
        progress: () => state.progress,
      );
    } finally {
      _activeOperation = null;
      completer.complete();
    }
  }

  Future<void> _pollProgress(Completer<void> operation) async {
    final engine = ref.read(engineServiceProvider.notifier);
    while (_activeOperation == operation && !operation.isCompleted) {
      try {
        final progress = await engine.pollHardwareCapsProgress();
        if (_activeOperation != operation || operation.isCompleted) {
          return;
        }
        state = state.copyWith(progress: () => progress);
      } catch (_) {
        // Keep the probe running even if one progress poll fails.
      }
      await Future<void>.delayed(const Duration(milliseconds: 140));
    }
  }
}
