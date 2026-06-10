// Pure onion skin settings math used by `TimelinePanelController`'s
// onion action part. The functions take every input explicitly so they
// can be tested without spinning up a controller or an engine.
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';

/// Clamp bounds for onion skin frame counts. The native engine accepts
/// at most 8 previous and 8 next onion frames.
const int _kOnionSkinMaxFrameCount = 8;

/// Resolves the next onion skin settings from the current snapshot and a
/// partial update. `null` arguments preserve the current value. Counts
/// are clamped to `0..8`, opacity values to `0.0..1.0`, and tint RGBA
/// lists are validated and clamped via [normalizeTimelineRgba].
EngineOnionSkinSettingsSnapshot resolveTimelineOnionSkinSettings({
  required EngineOnionSkinSettingsSnapshot current,
  bool? enabled,
  int? previousCount,
  int? nextCount,
  EngineOnionSkinColorMode? colorMode,
  bool? opacityLevelsEnabled,
  double? opacityStart,
  double? opacityStep,
  List<double>? previousTintRgba,
  List<double>? nextTintRgba,
  EngineOnionSkinSampling? sampling,
}) {
  return EngineOnionSkinSettingsSnapshot(
    enabled: enabled ?? current.enabled,
    previousCount: (previousCount ?? current.previousCount)
        .clamp(0, _kOnionSkinMaxFrameCount)
        .toInt(),
    nextCount: (nextCount ?? current.nextCount)
        .clamp(0, _kOnionSkinMaxFrameCount)
        .toInt(),
    colorMode: colorMode ?? current.colorMode,
    opacityLevelsEnabled: opacityLevelsEnabled ?? current.opacityLevelsEnabled,
    opacityStart: (opacityStart ?? current.opacityStart)
        .clamp(0.0, 1.0)
        .toDouble(),
    opacityStep: (opacityStep ?? current.opacityStep)
        .clamp(0.0, 1.0)
        .toDouble(),
    previousTintRgba: normalizeTimelineRgba(
      previousTintRgba ?? current.previousTintRgba,
      fallback: current.previousTintRgba,
    ),
    nextTintRgba: normalizeTimelineRgba(
      nextTintRgba ?? current.nextTintRgba,
      fallback: current.nextTintRgba,
    ),
    sampling: sampling ?? current.sampling,
  );
}

/// Validates a 4-channel RGBA tint list and clamps every channel to
/// `0.0..1.0`. When the input length is not 4, the [fallback] is used
/// instead. The returned list is unmodifiable so callers cannot
/// accidentally mutate the snapshot.
List<double> normalizeTimelineRgba(
  List<double> rgba, {
  required List<double> fallback,
}) {
  final source = rgba.length == 4 ? rgba : fallback;
  return List<double>.unmodifiable(
    source.map((value) => value.clamp(0.0, 1.0).toDouble()),
  );
}
