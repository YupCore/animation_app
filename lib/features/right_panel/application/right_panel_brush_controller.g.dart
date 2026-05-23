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
    r'b69293b09cdb640ecab3a2a365f3c4b74d823b6d';

abstract class _$RightPanelBrushController
    extends $Notifier<RightPanelBrushState> {
  RightPanelBrushState build();
  @$mustCallSuper
  @override
  void runBuild() {
    final ref = this.ref as $Ref<RightPanelBrushState, RightPanelBrushState>;
    final element =
        ref.element
            as $ClassProviderElement<
              AnyNotifier<RightPanelBrushState, RightPanelBrushState>,
              RightPanelBrushState,
              Object?,
              Object?
            >;
    element.handleCreate(ref, build);
  }
}
