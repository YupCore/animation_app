// GENERATED CODE - DO NOT MODIFY BY HAND

part of 'timeline_graph_controller.dart';

// **************************************************************************
// RiverpodGenerator
// **************************************************************************

// GENERATED CODE - DO NOT MODIFY BY HAND
// ignore_for_file: type=lint, type=warning

@ProviderFor(timelineGraphCurveStyleResolver)
final timelineGraphCurveStyleResolverProvider =
    TimelineGraphCurveStyleResolverProvider._();

final class TimelineGraphCurveStyleResolverProvider
    extends
        $FunctionalProvider<
          TimelineGraphCurveStyleResolver,
          TimelineGraphCurveStyleResolver,
          TimelineGraphCurveStyleResolver
        >
    with $Provider<TimelineGraphCurveStyleResolver> {
  TimelineGraphCurveStyleResolverProvider._()
    : super(
        from: null,
        argument: null,
        retry: null,
        name: r'timelineGraphCurveStyleResolverProvider',
        isAutoDispose: false,
        dependencies: null,
        $allTransitiveDependencies: null,
      );

  @override
  String debugGetCreateSourceHash() => _$timelineGraphCurveStyleResolverHash();

  @$internal
  @override
  $ProviderElement<TimelineGraphCurveStyleResolver> $createElement(
    $ProviderPointer pointer,
  ) => $ProviderElement(pointer);

  @override
  TimelineGraphCurveStyleResolver create(Ref ref) {
    return timelineGraphCurveStyleResolver(ref);
  }

  /// {@macro riverpod.override_with_value}
  Override overrideWithValue(TimelineGraphCurveStyleResolver value) {
    return $ProviderOverride(
      origin: this,
      providerOverride: $SyncValueProvider<TimelineGraphCurveStyleResolver>(
        value,
      ),
    );
  }
}

String _$timelineGraphCurveStyleResolverHash() =>
    r'f7a2a8b58a74ce95ca12f498e0d924e6694495d8';

@ProviderFor(timelineActiveGraphCurve)
final timelineActiveGraphCurveProvider = TimelineActiveGraphCurveProvider._();

final class TimelineActiveGraphCurveProvider
    extends
        $FunctionalProvider<
          TimelineGraphChannelAddress?,
          TimelineGraphChannelAddress?,
          TimelineGraphChannelAddress?
        >
    with $Provider<TimelineGraphChannelAddress?> {
  TimelineActiveGraphCurveProvider._()
    : super(
        from: null,
        argument: null,
        retry: null,
        name: r'timelineActiveGraphCurveProvider',
        isAutoDispose: false,
        dependencies: null,
        $allTransitiveDependencies: null,
      );

  @override
  String debugGetCreateSourceHash() => _$timelineActiveGraphCurveHash();

  @$internal
  @override
  $ProviderElement<TimelineGraphChannelAddress?> $createElement(
    $ProviderPointer pointer,
  ) => $ProviderElement(pointer);

  @override
  TimelineGraphChannelAddress? create(Ref ref) {
    return timelineActiveGraphCurve(ref);
  }

  /// {@macro riverpod.override_with_value}
  Override overrideWithValue(TimelineGraphChannelAddress? value) {
    return $ProviderOverride(
      origin: this,
      providerOverride: $SyncValueProvider<TimelineGraphChannelAddress?>(value),
    );
  }
}

String _$timelineActiveGraphCurveHash() =>
    r'1d4d53a83c1b749262bc05b066cda46b3796fb04';

@ProviderFor(TimelineGraphController)
final timelineGraphControllerProvider = TimelineGraphControllerProvider._();

final class TimelineGraphControllerProvider
    extends $NotifierProvider<TimelineGraphController, TimelineGraphState> {
  TimelineGraphControllerProvider._()
    : super(
        from: null,
        argument: null,
        retry: null,
        name: r'timelineGraphControllerProvider',
        isAutoDispose: false,
        dependencies: null,
        $allTransitiveDependencies: null,
      );

  @override
  String debugGetCreateSourceHash() => _$timelineGraphControllerHash();

  @$internal
  @override
  TimelineGraphController create() => TimelineGraphController();

  /// {@macro riverpod.override_with_value}
  Override overrideWithValue(TimelineGraphState value) {
    return $ProviderOverride(
      origin: this,
      providerOverride: $SyncValueProvider<TimelineGraphState>(value),
    );
  }
}

String _$timelineGraphControllerHash() =>
    r'6425e1a369663897c7da2fcfb4f17a07345419ec';

abstract class _$TimelineGraphController extends $Notifier<TimelineGraphState> {
  TimelineGraphState build();
  @$mustCallSuper
  @override
  WhenComplete runBuild() {
    final ref = this.ref as $Ref<TimelineGraphState, TimelineGraphState>;
    final element =
        ref.element
            as $ClassProviderElement<
              AnyNotifier<TimelineGraphState, TimelineGraphState>,
              TimelineGraphState,
              Object?,
              Object?
            >;
    return element.handleCreate(ref, build);
  }
}
