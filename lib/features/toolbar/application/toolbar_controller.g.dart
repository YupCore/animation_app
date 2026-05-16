// GENERATED CODE - DO NOT MODIFY BY HAND

part of 'toolbar_controller.dart';

// **************************************************************************
// RiverpodGenerator
// **************************************************************************

// GENERATED CODE - DO NOT MODIFY BY HAND
// ignore_for_file: type=lint, type=warning

@ProviderFor(ToolbarController)
const toolbarControllerProvider = ToolbarControllerProvider._();

final class ToolbarControllerProvider
    extends $NotifierProvider<ToolbarController, ToolbarState> {
  const ToolbarControllerProvider._()
    : super(
        from: null,
        argument: null,
        retry: null,
        name: r'toolbarControllerProvider',
        isAutoDispose: false,
        dependencies: null,
        $allTransitiveDependencies: null,
      );

  @override
  String debugGetCreateSourceHash() => _$toolbarControllerHash();

  @$internal
  @override
  ToolbarController create() => ToolbarController();

  /// {@macro riverpod.override_with_value}
  Override overrideWithValue(ToolbarState value) {
    return $ProviderOverride(
      origin: this,
      providerOverride: $SyncValueProvider<ToolbarState>(value),
    );
  }
}

String _$toolbarControllerHash() => r'e8a0011d682b962578513680f68a13caeb8e1f2a';

abstract class _$ToolbarController extends $Notifier<ToolbarState> {
  ToolbarState build();
  @$mustCallSuper
  @override
  void runBuild() {
    final created = build();
    final ref = this.ref as $Ref<ToolbarState, ToolbarState>;
    final element =
        ref.element
            as $ClassProviderElement<
              AnyNotifier<ToolbarState, ToolbarState>,
              ToolbarState,
              Object?,
              Object?
            >;
    element.handleValue(ref, created);
  }
}
