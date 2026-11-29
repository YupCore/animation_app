// GENERATED CODE - DO NOT MODIFY BY HAND

part of 'right_panel_brush_controller.dart';

// **************************************************************************
// RiverpodGenerator
// **************************************************************************

// GENERATED CODE - DO NOT MODIFY BY HAND
// ignore_for_file: type=lint, type=warning

@ProviderFor(RightPanelBrushController)
final rightPanelBrushControllerProvider = RightPanelBrushControllerProvider._();

final class RightPanelBrushControllerProvider
    extends $NotifierProvider<RightPanelBrushController, RightPanelBrushState> {
  RightPanelBrushControllerProvider._()
    : super(
        from: null,
        argument: null,
        retry: null,
        name: r'rightPanelBrushControllerProvider',
        isAutoDispose: false,
        dependencies: null,
        $allTransitiveDependencies: null,
      );

  @override
  String debugGetCreateSourceHash() => _$rightPanelBrushControllerHash();

  @$internal
  @override
  RightPanelBrushController create() => RightPanelBrushController();

  /// {@macro riverpod.override_with_value}
  Override overrideWithValue(RightPanelBrushState value) {
    return $ProviderOverride(
      origin: this,
      providerOverride: $SyncValueProvider<RightPanelBrushState>(value),
    );
  }
}

String _$rightPanelBrushControllerHash() =>
    r'1e93a677ba06a6aeff7148cac3b448494a841873';

abstract class _$RightPanelBrushController
    extends $Notifier<RightPanelBrushState> {
  RightPanelBrushState build();
  @$mustCallSuper
  @override
  WhenComplete runBuild() {
    final ref = this.ref as $Ref<RightPanelBrushState, RightPanelBrushState>;
    final element =
        ref.element
            as $ClassProviderElement<
              AnyNotifier<RightPanelBrushState, RightPanelBrushState>,
              RightPanelBrushState,
              Object?,
              Object?
            >;
    return element.handleCreate(ref, build);
  }
}
