import 'package:animation_app/shared/engine/engine_service.dart';

enum HardwareCapabilityProbeSource { startup, manual }

class HardwareCapabilityState {
  const HardwareCapabilityState({
    this.windowOpen = false,
    this.busy = false,
    this.source = HardwareCapabilityProbeSource.startup,
    this.result,
    this.errorMessage,
    this.progress,
  });

  final bool windowOpen;
  final bool busy;
  final HardwareCapabilityProbeSource source;
  final EngineHardwareCapsReprobeResult? result;
  final String? errorMessage;
  final double? progress;

  bool get canClose => windowOpen && !busy;

  HardwareCapabilityState copyWith({
    bool? windowOpen,
    bool? busy,
    HardwareCapabilityProbeSource? source,
    EngineHardwareCapsReprobeResult? Function()? result,
    String? Function()? errorMessage,
    double? Function()? progress,
  }) {
    return HardwareCapabilityState(
      windowOpen: windowOpen ?? this.windowOpen,
      busy: busy ?? this.busy,
      source: source ?? this.source,
      result: result != null ? result() : this.result,
      errorMessage: errorMessage != null ? errorMessage() : this.errorMessage,
      progress: progress != null ? progress() : this.progress,
    );
  }

  factory HardwareCapabilityState.testing({
    required HardwareCapabilityProbeSource source,
    required bool windowOpen,
  }) {
    return HardwareCapabilityState(
      windowOpen: windowOpen,
      busy: true,
      source: source,
      progress: 0.0,
    );
  }
}
