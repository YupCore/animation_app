// GENERATED CODE - DO NOT MODIFY BY HAND

part of 'engine_service.dart';

// **************************************************************************
// RiverpodGenerator
// **************************************************************************

// GENERATED CODE - DO NOT MODIFY BY HAND
// ignore_for_file: type=lint, type=warning

@ProviderFor(EngineService)
const engineServiceProvider = EngineServiceProvider._();

final class EngineServiceProvider
    extends $NotifierProvider<EngineService, EngineState> {
  const EngineServiceProvider._()
    : super(
        from: null,
        argument: null,
        retry: null,
        name: r'engineServiceProvider',
        isAutoDispose: false,
        dependencies: null,
        $allTransitiveDependencies: null,
      );

  @override
  String debugGetCreateSourceHash() => _$engineServiceHash();

  @$internal
  @override
  EngineService create() => EngineService();

  /// {@macro riverpod.override_with_value}
  Override overrideWithValue(EngineState value) {
    return $ProviderOverride(
      origin: this,
      providerOverride: $SyncValueProvider<EngineState>(value),
    );
  }
}

String _$engineServiceHash() => r'f50eb73a118a68602bd6eaefc6d50a113d33c9a4';

abstract class _$EngineService extends $Notifier<EngineState> {
  EngineState build();
  @$mustCallSuper
  @override
  void runBuild() {
    final created = build();
    final ref = this.ref as $Ref<EngineState, EngineState>;
    final element =
        ref.element
            as $ClassProviderElement<
              AnyNotifier<EngineState, EngineState>,
              EngineState,
              Object?,
              Object?
            >;
    element.handleValue(ref, created);
  }
}
