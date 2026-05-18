// GENERATED CODE - DO NOT MODIFY BY HAND

part of 'media_panel_controller.dart';

// **************************************************************************
// RiverpodGenerator
// **************************************************************************

// GENERATED CODE - DO NOT MODIFY BY HAND
// ignore_for_file: type=lint, type=warning

@ProviderFor(mediaPanelController)
const mediaPanelControllerProvider = MediaPanelControllerProvider._();

final class MediaPanelControllerProvider
    extends
        $FunctionalProvider<
          MediaPanelController,
          MediaPanelController,
          MediaPanelController
        >
    with $Provider<MediaPanelController> {
  const MediaPanelControllerProvider._()
    : super(
        from: null,
        argument: null,
        retry: null,
        name: r'mediaPanelControllerProvider',
        isAutoDispose: false,
        dependencies: null,
        $allTransitiveDependencies: null,
      );

  @override
  String debugGetCreateSourceHash() => _$mediaPanelControllerHash();

  @$internal
  @override
  $ProviderElement<MediaPanelController> $createElement(
    $ProviderPointer pointer,
  ) => $ProviderElement(pointer);

  @override
  MediaPanelController create(Ref ref) {
    return mediaPanelController(ref);
  }

  /// {@macro riverpod.override_with_value}
  Override overrideWithValue(MediaPanelController value) {
    return $ProviderOverride(
      origin: this,
      providerOverride: $SyncValueProvider<MediaPanelController>(value),
    );
  }
}

String _$mediaPanelControllerHash() =>
    r'334a160d84ffefca1f5a2f7488ce009914c93605';
