// GENERATED CODE - DO NOT MODIFY BY HAND

part of 'viewport_panel_controller.dart';

// **************************************************************************
// RiverpodGenerator
// **************************************************************************

// GENERATED CODE - DO NOT MODIFY BY HAND
// ignore_for_file: type=lint, type=warning

@ProviderFor(ViewportPanelController)
final viewportPanelControllerProvider = ViewportPanelControllerProvider._();

final class ViewportPanelControllerProvider
    extends $NotifierProvider<ViewportPanelController, ViewportPanelState> {
  ViewportPanelControllerProvider._()
    : super(
        from: null,
        argument: null,
        retry: null,
        name: r'viewportPanelControllerProvider',
        isAutoDispose: false,
        dependencies: null,
        $allTransitiveDependencies: null,
      );

  @override
  String debugGetCreateSourceHash() => _$viewportPanelControllerHash();

  @$internal
  @override
  ViewportPanelController create() => ViewportPanelController();

  /// {@macro riverpod.override_with_value}
  Override overrideWithValue(ViewportPanelState value) {
    return $ProviderOverride(
      origin: this,
      providerOverride: $SyncValueProvider<ViewportPanelState>(value),
    );
  }
}

String _$viewportPanelControllerHash() =>
    r'6eb2827cae72a47e10b1faa2f95e0546eabec9d5';

abstract class _$ViewportPanelController extends $Notifier<ViewportPanelState> {
  ViewportPanelState build();
  @$mustCallSuper
  @override
  WhenComplete runBuild() {
    final ref = this.ref as $Ref<ViewportPanelState, ViewportPanelState>;
    final element =
        ref.element
            as $ClassProviderElement<
              AnyNotifier<ViewportPanelState, ViewportPanelState>,
              ViewportPanelState,
              Object?,
              Object?
            >;
    return element.handleCreate(ref, build);
  }
}
