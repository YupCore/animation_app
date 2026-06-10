// GENERATED CODE - DO NOT MODIFY BY HAND

part of 'timeline_graph_toolbar.dart';

// **************************************************************************
// RiverpodGenerator
// **************************************************************************

// GENERATED CODE - DO NOT MODIFY BY HAND
// ignore_for_file: type=lint, type=warning
/// Returns the engine interpolation mode of the single selected keyframe on
/// the active curve, or `null` if the selection is empty, mixed-mode, or
/// no keyframe on the active curve is selected.

@ProviderFor(timelineGraphActiveInterpolation)
final timelineGraphActiveInterpolationProvider =
    TimelineGraphActiveInterpolationProvider._();

/// Returns the engine interpolation mode of the single selected keyframe on
/// the active curve, or `null` if the selection is empty, mixed-mode, or
/// no keyframe on the active curve is selected.

final class TimelineGraphActiveInterpolationProvider
    extends
        $FunctionalProvider<
          EngineAnimationInterpolationMode?,
          EngineAnimationInterpolationMode?,
          EngineAnimationInterpolationMode?
        >
    with $Provider<EngineAnimationInterpolationMode?> {
  /// Returns the engine interpolation mode of the single selected keyframe on
  /// the active curve, or `null` if the selection is empty, mixed-mode, or
  /// no keyframe on the active curve is selected.
  TimelineGraphActiveInterpolationProvider._()
    : super(
        from: null,
        argument: null,
        retry: null,
        name: r'timelineGraphActiveInterpolationProvider',
        isAutoDispose: false,
        dependencies: null,
        $allTransitiveDependencies: null,
      );

  @override
  String debugGetCreateSourceHash() => _$timelineGraphActiveInterpolationHash();

  @$internal
  @override
  $ProviderElement<EngineAnimationInterpolationMode?> $createElement(
    $ProviderPointer pointer,
  ) => $ProviderElement(pointer);

  @override
  EngineAnimationInterpolationMode? create(Ref ref) {
    return timelineGraphActiveInterpolation(ref);
  }

  /// {@macro riverpod.override_with_value}
  Override overrideWithValue(EngineAnimationInterpolationMode? value) {
    return $ProviderOverride(
      origin: this,
      providerOverride: $SyncValueProvider<EngineAnimationInterpolationMode?>(
        value,
      ),
    );
  }
}

String _$timelineGraphActiveInterpolationHash() =>
    r'd455fca7d254cc8856b937680a088529a6e64db0';
