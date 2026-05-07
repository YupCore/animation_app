// GENERATED CODE - DO NOT MODIFY BY HAND

part of 'engine_texture_controller.dart';

// **************************************************************************
// RiverpodGenerator
// **************************************************************************

// GENERATED CODE - DO NOT MODIFY BY HAND
// ignore_for_file: type=lint, type=warning

@ProviderFor(engineTextureId)
const engineTextureIdProvider = EngineTextureIdProvider._();

final class EngineTextureIdProvider extends $FunctionalProvider<int, int, int>
    with $Provider<int> {
  const EngineTextureIdProvider._()
    : super(
        from: null,
        argument: null,
        retry: null,
        name: r'engineTextureIdProvider',
        isAutoDispose: false,
        dependencies: null,
        $allTransitiveDependencies: null,
      );

  @override
  String debugGetCreateSourceHash() => _$engineTextureIdHash();

  @$internal
  @override
  $ProviderElement<int> $createElement($ProviderPointer pointer) =>
      $ProviderElement(pointer);

  @override
  int create(Ref ref) {
    return engineTextureId(ref);
  }

  /// {@macro riverpod.override_with_value}
  Override overrideWithValue(int value) {
    return $ProviderOverride(
      origin: this,
      providerOverride: $SyncValueProvider<int>(value),
    );
  }
}

String _$engineTextureIdHash() => r'05c55b45eb622ed600a2314cc90217337c6d3928';
