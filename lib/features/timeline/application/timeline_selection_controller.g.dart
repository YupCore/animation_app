// GENERATED CODE - DO NOT MODIFY BY HAND

part of 'timeline_selection_controller.dart';

// **************************************************************************
// RiverpodGenerator
// **************************************************************************

// GENERATED CODE - DO NOT MODIFY BY HAND
// ignore_for_file: type=lint, type=warning

@ProviderFor(TimelineSelectionController)
final timelineSelectionControllerProvider =
    TimelineSelectionControllerProvider._();

final class TimelineSelectionControllerProvider
    extends
        $NotifierProvider<TimelineSelectionController, TimelineSelectionState> {
  TimelineSelectionControllerProvider._()
    : super(
        from: null,
        argument: null,
        retry: null,
        name: r'timelineSelectionControllerProvider',
        isAutoDispose: false,
        dependencies: null,
        $allTransitiveDependencies: null,
      );

  @override
  String debugGetCreateSourceHash() => _$timelineSelectionControllerHash();

  @$internal
  @override
  TimelineSelectionController create() => TimelineSelectionController();

  /// {@macro riverpod.override_with_value}
  Override overrideWithValue(TimelineSelectionState value) {
    return $ProviderOverride(
      origin: this,
      providerOverride: $SyncValueProvider<TimelineSelectionState>(value),
    );
  }
}

String _$timelineSelectionControllerHash() =>
    r'8efb1714a784b3fa2558f6510eb044f7c0429428';

abstract class _$TimelineSelectionController
    extends $Notifier<TimelineSelectionState> {
  TimelineSelectionState build();
  @$mustCallSuper
  @override
  WhenComplete runBuild() {
    final ref =
        this.ref as $Ref<TimelineSelectionState, TimelineSelectionState>;
    final element =
        ref.element
            as $ClassProviderElement<
              AnyNotifier<TimelineSelectionState, TimelineSelectionState>,
              TimelineSelectionState,
              Object?,
              Object?
            >;
    return element.handleCreate(ref, build);
  }
}
