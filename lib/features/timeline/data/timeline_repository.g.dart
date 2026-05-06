// GENERATED CODE - DO NOT MODIFY BY HAND

part of 'timeline_repository.dart';

// **************************************************************************
// RiverpodGenerator
// **************************************************************************

// GENERATED CODE - DO NOT MODIFY BY HAND
// ignore_for_file: type=lint, type=warning

@ProviderFor(timelineRepository)
const timelineRepositoryProvider = TimelineRepositoryProvider._();

final class TimelineRepositoryProvider
    extends
        $FunctionalProvider<
          TimelineRepository,
          TimelineRepository,
          TimelineRepository
        >
    with $Provider<TimelineRepository> {
  const TimelineRepositoryProvider._()
    : super(
        from: null,
        argument: null,
        retry: null,
        name: r'timelineRepositoryProvider',
        isAutoDispose: false,
        dependencies: null,
        $allTransitiveDependencies: null,
      );

  @override
  String debugGetCreateSourceHash() => _$timelineRepositoryHash();

  @$internal
  @override
  $ProviderElement<TimelineRepository> $createElement(
    $ProviderPointer pointer,
  ) => $ProviderElement(pointer);

  @override
  TimelineRepository create(Ref ref) {
    return timelineRepository(ref);
  }

  /// {@macro riverpod.override_with_value}
  Override overrideWithValue(TimelineRepository value) {
    return $ProviderOverride(
      origin: this,
      providerOverride: $SyncValueProvider<TimelineRepository>(value),
    );
  }
}

String _$timelineRepositoryHash() =>
    r'466fc42ab58fb3a0b58f9580591101d38e593fb2';
