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
    r'f7f231ee29a5f0fbb649b3c608de1ca65daed15b';

abstract class _$TimelineSelectionController
    extends $Notifier<TimelineSelectionState> {
  TimelineSelectionState build();
  @$mustCallSuper
  @override
  void runBuild() {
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
    element.handleCreate(ref, build);
  }
}
