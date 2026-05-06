// GENERATED CODE - DO NOT MODIFY BY HAND

part of 'media_panel_repository.dart';

// **************************************************************************
// RiverpodGenerator
// **************************************************************************

// GENERATED CODE - DO NOT MODIFY BY HAND
// ignore_for_file: type=lint, type=warning

@ProviderFor(mediaPanelRepository)
const mediaPanelRepositoryProvider = MediaPanelRepositoryProvider._();

final class MediaPanelRepositoryProvider
    extends
        $FunctionalProvider<
          MediaPanelRepository,
          MediaPanelRepository,
          MediaPanelRepository
        >
    with $Provider<MediaPanelRepository> {
  const MediaPanelRepositoryProvider._()
    : super(
        from: null,
        argument: null,
        retry: null,
        name: r'mediaPanelRepositoryProvider',
        isAutoDispose: false,
        dependencies: null,
        $allTransitiveDependencies: null,
      );

  @override
  String debugGetCreateSourceHash() => _$mediaPanelRepositoryHash();

  @$internal
  @override
  $ProviderElement<MediaPanelRepository> $createElement(
    $ProviderPointer pointer,
  ) => $ProviderElement(pointer);

  @override
  MediaPanelRepository create(Ref ref) {
    return mediaPanelRepository(ref);
  }

  /// {@macro riverpod.override_with_value}
  Override overrideWithValue(MediaPanelRepository value) {
    return $ProviderOverride(
      origin: this,
      providerOverride: $SyncValueProvider<MediaPanelRepository>(value),
    );
  }
}

String _$mediaPanelRepositoryHash() =>
    r'99d464bb31138f06e5f8f1aa785276c52cec0cd7';
