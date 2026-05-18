// GENERATED CODE - DO NOT MODIFY BY HAND

part of 'timeline_panel_controller.dart';

// **************************************************************************
// RiverpodGenerator
// **************************************************************************

// GENERATED CODE - DO NOT MODIFY BY HAND
// ignore_for_file: type=lint, type=warning

@ProviderFor(TimelinePanelController)
const timelinePanelControllerProvider = TimelinePanelControllerProvider._();

final class TimelinePanelControllerProvider
    extends $NotifierProvider<TimelinePanelController, TimelinePanelState> {
  const TimelinePanelControllerProvider._()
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
    r'5c63d807910a554bf7e17c6b3be6e18b054b8ba8';

abstract class _$TimelinePanelController extends $Notifier<TimelinePanelState> {
  TimelinePanelState build();
  @$mustCallSuper
  @override
  void runBuild() {
    final created = build();
    final ref = this.ref as $Ref<TimelinePanelState, TimelinePanelState>;
    final element =
        ref.element
            as $ClassProviderElement<
              AnyNotifier<TimelinePanelState, TimelinePanelState>,
              TimelinePanelState,
              Object?,
              Object?
            >;
    element.handleValue(ref, created);
  }
}
