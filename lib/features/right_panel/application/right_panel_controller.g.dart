// GENERATED CODE - DO NOT MODIFY BY HAND

part of 'right_panel_controller.dart';

// **************************************************************************
// RiverpodGenerator
// **************************************************************************

// GENERATED CODE - DO NOT MODIFY BY HAND
// ignore_for_file: type=lint, type=warning

@ProviderFor(RightPanelController)
const rightPanelControllerProvider = RightPanelControllerProvider._();

final class RightPanelControllerProvider
    extends $NotifierProvider<RightPanelController, RightPanelState> {
  const RightPanelControllerProvider._()
    : super(
        from: null,
        argument: null,
        retry: null,
        name: r'rightPanelControllerProvider',
        isAutoDispose: false,
        dependencies: null,
        $allTransitiveDependencies: null,
      );

  @override
  String debugGetCreateSourceHash() => _$rightPanelControllerHash();

  @$internal
  @override
  RightPanelController create() => RightPanelController();

  /// {@macro riverpod.override_with_value}
  Override overrideWithValue(RightPanelState value) {
    return $ProviderOverride(
      origin: this,
      providerOverride: $SyncValueProvider<RightPanelState>(value),
    );
  }
}

String _$rightPanelControllerHash() =>
    r'c5441caa11ab101b53e12aa635786a537f2ec524';

abstract class _$RightPanelController extends $Notifier<RightPanelState> {
  RightPanelState build();
  @$mustCallSuper
  @override
  void runBuild() {
    final created = build();
    final ref = this.ref as $Ref<RightPanelState, RightPanelState>;
    final element =
        ref.element
            as $ClassProviderElement<
              AnyNotifier<RightPanelState, RightPanelState>,
              RightPanelState,
              Object?,
              Object?
            >;
    element.handleValue(ref, created);
  }
}
