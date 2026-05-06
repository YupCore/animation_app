// GENERATED CODE - DO NOT MODIFY BY HAND

part of 'viewport_panel_repository.dart';

// **************************************************************************
// RiverpodGenerator
// **************************************************************************

// GENERATED CODE - DO NOT MODIFY BY HAND
// ignore_for_file: type=lint, type=warning

@ProviderFor(viewportPanelRepository)
const viewportPanelRepositoryProvider = ViewportPanelRepositoryProvider._();

final class ViewportPanelRepositoryProvider
    extends
        $FunctionalProvider<
          ViewportPanelRepository,
          ViewportPanelRepository,
          ViewportPanelRepository
        >
    with $Provider<ViewportPanelRepository> {
  const ViewportPanelRepositoryProvider._()
    : super(
        from: null,
        argument: null,
        retry: null,
        name: r'viewportPanelRepositoryProvider',
        isAutoDispose: false,
        dependencies: null,
        $allTransitiveDependencies: null,
      );

  @override
  String debugGetCreateSourceHash() => _$viewportPanelRepositoryHash();

  @$internal
  @override
  $ProviderElement<ViewportPanelRepository> $createElement(
    $ProviderPointer pointer,
  ) => $ProviderElement(pointer);

  @override
  ViewportPanelRepository create(Ref ref) {
    return viewportPanelRepository(ref);
  }

  /// {@macro riverpod.override_with_value}
  Override overrideWithValue(ViewportPanelRepository value) {
    return $ProviderOverride(
      origin: this,
      providerOverride: $SyncValueProvider<ViewportPanelRepository>(value),
    );
  }
}

String _$viewportPanelRepositoryHash() =>
    r'9c1592650d0fbb90ab616f662f176f835d31c2d3';
