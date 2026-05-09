// GENERATED CODE - DO NOT MODIFY BY HAND

part of 'media_panel_controller.dart';

// **************************************************************************
// RiverpodGenerator
// **************************************************************************

// GENERATED CODE - DO NOT MODIFY BY HAND
// ignore_for_file: type=lint, type=warning

@ProviderFor(MediaPanelController)
const mediaPanelControllerProvider = MediaPanelControllerProvider._();

final class MediaPanelControllerProvider
    extends $NotifierProvider<MediaPanelController, MediaPanelState> {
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
  MediaPanelController create() => MediaPanelController();

  /// {@macro riverpod.override_with_value}
  Override overrideWithValue(MediaPanelState value) {
    return $ProviderOverride(
      origin: this,
      providerOverride: $SyncValueProvider<MediaPanelState>(value),
    );
  }
}

String _$mediaPanelControllerHash() =>
    r'b198041260705b7716fcdbd6e3935316ba29d6d7';

abstract class _$MediaPanelController extends $Notifier<MediaPanelState> {
  MediaPanelState build();
  @$mustCallSuper
  @override
  void runBuild() {
    final created = build();
    final ref = this.ref as $Ref<MediaPanelState, MediaPanelState>;
    final element =
        ref.element
            as $ClassProviderElement<
              AnyNotifier<MediaPanelState, MediaPanelState>,
              MediaPanelState,
              Object?,
              Object?
            >;
    element.handleValue(ref, created);
  }
}
