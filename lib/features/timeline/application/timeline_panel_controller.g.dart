// GENERATED CODE - DO NOT MODIFY BY HAND

part of 'timeline_panel_controller.dart';

// **************************************************************************
// RiverpodGenerator
// **************************************************************************

// GENERATED CODE - DO NOT MODIFY BY HAND
// ignore_for_file: type=lint, type=warning

@ProviderFor(TimelinePanelController)
final timelinePanelControllerProvider = TimelinePanelControllerProvider._();

final class TimelinePanelControllerProvider
    extends $NotifierProvider<TimelinePanelController, TimelinePanelState> {
  TimelinePanelControllerProvider._()
    : super(
        from: null,
        argument: null,
        retry: null,
        name: r'timelinePanelControllerProvider',
        isAutoDispose: false,
        dependencies: null,
        $allTransitiveDependencies: null,
      );

  @override
  String debugGetCreateSourceHash() => _$timelinePanelControllerHash();

  @$internal
  @override
  TimelinePanelController create() => TimelinePanelController();

  /// {@macro riverpod.override_with_value}
  Override overrideWithValue(TimelinePanelState value) {
    return $ProviderOverride(
      origin: this,
      providerOverride: $SyncValueProvider<TimelinePanelState>(value),
    );
  }
}

String _$timelinePanelControllerHash() =>
    r'a009d54f90a1608ac8e278eeb1f2e6f67deee8a7';

abstract class _$TimelinePanelController extends $Notifier<TimelinePanelState> {
  TimelinePanelState build();
  @$mustCallSuper
  @override
  WhenComplete runBuild() {
    final ref = this.ref as $Ref<TimelinePanelState, TimelinePanelState>;
    final element =
        ref.element
            as $ClassProviderElement<
              AnyNotifier<TimelinePanelState, TimelinePanelState>,
              TimelinePanelState,
              Object?,
              Object?
            >;
    return element.handleCreate(ref, build);
  }
}
