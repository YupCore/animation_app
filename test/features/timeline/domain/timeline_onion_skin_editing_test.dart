import 'package:animation_app/features/timeline/domain/timeline_onion_skin_editing.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  group('resolveTimelineOnionSkinSettings', () {
    test('returns the current settings when every argument is null', () {
      final current = EngineOnionSkinSettingsSnapshot.defaults;
      final next = resolveTimelineOnionSkinSettings(current: current);
      expect(next, current);
    });

    test('preserves every field when only a single field is updated', () {
      final current = EngineOnionSkinSettingsSnapshot.defaults;
      final next = resolveTimelineOnionSkinSettings(
        current: current,
        enabled: true,
      );
      expect(next.enabled, isTrue);
      expect(next.previousCount, current.previousCount);
      expect(next.nextCount, current.nextCount);
      expect(next.colorMode, current.colorMode);
      expect(next.opacityLevelsEnabled, current.opacityLevelsEnabled);
      expect(next.opacityStart, current.opacityStart);
      expect(next.opacityStep, current.opacityStep);
      expect(next.previousTintRgba, current.previousTintRgba);
      expect(next.nextTintRgba, current.nextTintRgba);
      expect(next.sampling, current.sampling);
    });

    test('clamps previousCount above 8 down to 8', () {
      final current = EngineOnionSkinSettingsSnapshot.defaults;
      final next = resolveTimelineOnionSkinSettings(
        current: current,
        previousCount: 12,
      );
      expect(next.previousCount, 8);
    });

    test('clamps nextCount below 0 up to 0', () {
      final current = EngineOnionSkinSettingsSnapshot.defaults;
      final next = resolveTimelineOnionSkinSettings(
        current: current,
        nextCount: -3,
      );
      expect(next.nextCount, 0);
    });

    test('clamps opacityStart above 1 down to 1', () {
      final current = EngineOnionSkinSettingsSnapshot.defaults;
      final next = resolveTimelineOnionSkinSettings(
        current: current,
        opacityStart: 1.5,
      );
      expect(next.opacityStart, 1.0);
    });

    test('clamps opacityStep below 0 up to 0', () {
      final current = EngineOnionSkinSettingsSnapshot.defaults;
      final next = resolveTimelineOnionSkinSettings(
        current: current,
        opacityStep: -0.2,
      );
      expect(next.opacityStep, 0.0);
    });

    test(
      'accepts a valid 4-channel previousTintRgba and clamps each channel',
      () {
        final current = EngineOnionSkinSettingsSnapshot.defaults;
        final next = resolveTimelineOnionSkinSettings(
          current: current,
          previousTintRgba: <double>[-0.5, 0.5, 2.0, 0.7],
        );
        expect(next.previousTintRgba, <double>[0.0, 0.5, 1.0, 0.7]);
      },
    );

    test('falls back to current previousTintRgba when given wrong length', () {
      final current = EngineOnionSkinSettingsSnapshot.defaults;
      final next = resolveTimelineOnionSkinSettings(
        current: current,
        previousTintRgba: <double>[0.1, 0.2, 0.3],
      );
      expect(next.previousTintRgba, current.previousTintRgba);
    });

    test('accepts a valid 4-channel nextTintRgba and clamps each channel', () {
      final current = EngineOnionSkinSettingsSnapshot.defaults;
      final next = resolveTimelineOnionSkinSettings(
        current: current,
        nextTintRgba: <double>[0.2, 0.4, 0.6, 0.8],
      );
      expect(next.nextTintRgba, <double>[0.2, 0.4, 0.6, 0.8]);
    });

    test('falls back to current nextTintRgba when given wrong length', () {
      final current = EngineOnionSkinSettingsSnapshot.defaults;
      final next = resolveTimelineOnionSkinSettings(
        current: current,
        nextTintRgba: <double>[0.1, 0.2, 0.3, 0.4, 0.5],
      );
      expect(next.nextTintRgba, current.nextTintRgba);
    });

    test('updates color mode and sampling when given', () {
      final current = EngineOnionSkinSettingsSnapshot.defaults;
      final next = resolveTimelineOnionSkinSettings(
        current: current,
        colorMode: EngineOnionSkinColorMode.color,
        sampling: EngineOnionSkinSampling.byTimelineFrame,
      );
      expect(next.colorMode, EngineOnionSkinColorMode.color);
      expect(next.sampling, EngineOnionSkinSampling.byTimelineFrame);
    });

    test('updates opacityLevelsEnabled when given', () {
      final current = EngineOnionSkinSettingsSnapshot.defaults;
      final next = resolveTimelineOnionSkinSettings(
        current: current,
        opacityLevelsEnabled: false,
      );
      expect(next.opacityLevelsEnabled, isFalse);
    });
  });

  group('normalizeTimelineRgba', () {
    test('clamps a valid 4-channel list and returns an unmodifiable view', () {
      final result = normalizeTimelineRgba(
        <double>[-0.1, 0.5, 1.5, 0.7],
        fallback: const <double>[0, 0, 0, 0],
      );
      expect(result, <double>[0.0, 0.5, 1.0, 0.7]);
      expect(() => result.add(0.5), throwsUnsupportedError);
    });

    test('uses the fallback when the input length is not 4', () {
      final result = normalizeTimelineRgba(
        <double>[0.1, 0.2, 0.3],
        fallback: const <double>[0.4, 0.5, 0.6, 0.7],
      );
      expect(result, <double>[0.4, 0.5, 0.6, 0.7]);
    });

    test('uses the fallback when the input length is 0', () {
      final result = normalizeTimelineRgba(
        const <double>[],
        fallback: const <double>[0.4, 0.5, 0.6, 0.7],
      );
      expect(result, <double>[0.4, 0.5, 0.6, 0.7]);
    });

    test('passes a 4-channel list through unchanged when already in range', () {
      final result = normalizeTimelineRgba(
        const <double>[0.25, 0.5, 0.75, 1.0],
        fallback: const <double>[0, 0, 0, 0],
      );
      expect(result, <double>[0.25, 0.5, 0.75, 1.0]);
    });
  });
}
