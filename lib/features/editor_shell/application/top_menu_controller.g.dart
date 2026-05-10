// GENERATED CODE - DO NOT MODIFY BY HAND

part of 'top_menu_controller.dart';

// **************************************************************************
// RiverpodGenerator
// **************************************************************************

// GENERATED CODE - DO NOT MODIFY BY HAND
// ignore_for_file: type=lint, type=warning

@ProviderFor(topMenuController)
const topMenuControllerProvider = TopMenuControllerProvider._();

final class TopMenuControllerProvider
    extends
        $FunctionalProvider<
          TopMenuController,
          TopMenuController,
          TopMenuController
        >
    with $Provider<TopMenuController> {
  const TopMenuControllerProvider._()
    : super(
        from: null,
        argument: null,
        retry: null,
        name: r'topMenuControllerProvider',
        isAutoDispose: false,
        dependencies: null,
        $allTransitiveDependencies: null,
      );

  @override
  String debugGetCreateSourceHash() => _$topMenuControllerHash();

  @$internal
  @override
  $ProviderElement<TopMenuController> $createElement(
    $ProviderPointer pointer,
  ) => $ProviderElement(pointer);

  @override
  TopMenuController create(Ref ref) {
    return topMenuController(ref);
  }

  /// {@macro riverpod.override_with_value}
  Override overrideWithValue(TopMenuController value) {
    return $ProviderOverride(
      origin: this,
      providerOverride: $SyncValueProvider<TopMenuController>(value),
    );
  }
}

String _$topMenuControllerHash() => r'11e50b1b577da8b943c3f7d0f24966e7784e85bb';
