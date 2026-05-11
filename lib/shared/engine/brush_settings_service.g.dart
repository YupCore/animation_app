// GENERATED CODE - DO NOT MODIFY BY HAND

part of 'brush_settings_service.dart';

// **************************************************************************
// RiverpodGenerator
// **************************************************************************

// GENERATED CODE - DO NOT MODIFY BY HAND
// ignore_for_file: type=lint, type=warning

@ProviderFor(brushSettingsBridgeClient)
const brushSettingsBridgeClientProvider = BrushSettingsBridgeClientProvider._();

final class BrushSettingsBridgeClientProvider
    extends
        $FunctionalProvider<
          BrushSettingsBridgeClient,
          BrushSettingsBridgeClient,
          BrushSettingsBridgeClient
        >
    with $Provider<BrushSettingsBridgeClient> {
  const BrushSettingsBridgeClientProvider._()
    : super(
        from: null,
        argument: null,
        retry: null,
        name: r'brushSettingsBridgeClientProvider',
        isAutoDispose: false,
        dependencies: null,
        $allTransitiveDependencies: null,
      );

  @override
  String debugGetCreateSourceHash() => _$brushSettingsBridgeClientHash();

  @$internal
  @override
  $ProviderElement<BrushSettingsBridgeClient> $createElement(
    $ProviderPointer pointer,
  ) => $ProviderElement(pointer);

  @override
  BrushSettingsBridgeClient create(Ref ref) {
    return brushSettingsBridgeClient(ref);
  }

  /// {@macro riverpod.override_with_value}
  Override overrideWithValue(BrushSettingsBridgeClient value) {
    return $ProviderOverride(
      origin: this,
      providerOverride: $SyncValueProvider<BrushSettingsBridgeClient>(value),
    );
  }
}

String _$brushSettingsBridgeClientHash() =>
    r'540c2573c3100a0ef4233e0e66b84d416aec2392';
