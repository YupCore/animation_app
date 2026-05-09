// GENERATED CODE - DO NOT MODIFY BY HAND

part of 'brush_settings_service.dart';

// **************************************************************************
// RiverpodGenerator
// **************************************************************************

// GENERATED CODE - DO NOT MODIFY BY HAND
// ignore_for_file: type=lint, type=warning
/// Service for managing brush settings communication with the native engine.
///
/// Uses MessagePack encoding for efficient binary serialization of brush
/// settings data sent across the Flutter-native boundary.

@ProviderFor(BrushSettingsService)
const brushSettingsServiceProvider = BrushSettingsServiceProvider._();

/// Service for managing brush settings communication with the native engine.
///
/// Uses MessagePack encoding for efficient binary serialization of brush
/// settings data sent across the Flutter-native boundary.
final class BrushSettingsServiceProvider
    extends $NotifierProvider<BrushSettingsService, BrushSettings> {
  /// Service for managing brush settings communication with the native engine.
  ///
  /// Uses MessagePack encoding for efficient binary serialization of brush
  /// settings data sent across the Flutter-native boundary.
  const BrushSettingsServiceProvider._()
    : super(
        from: null,
        argument: null,
        retry: null,
        name: r'brushSettingsServiceProvider',
        isAutoDispose: false,
        dependencies: null,
        $allTransitiveDependencies: null,
      );

  @override
  String debugGetCreateSourceHash() => _$brushSettingsServiceHash();

  @$internal
  @override
  BrushSettingsService create() => BrushSettingsService();

  /// {@macro riverpod.override_with_value}
  Override overrideWithValue(BrushSettings value) {
    return $ProviderOverride(
      origin: this,
      providerOverride: $SyncValueProvider<BrushSettings>(value),
    );
  }
}

String _$brushSettingsServiceHash() =>
    r'987bf4d89d889ffaca3ba2ec79931ca1e2f4d302';

/// Service for managing brush settings communication with the native engine.
///
/// Uses MessagePack encoding for efficient binary serialization of brush
/// settings data sent across the Flutter-native boundary.

abstract class _$BrushSettingsService extends $Notifier<BrushSettings> {
  BrushSettings build();
  @$mustCallSuper
  @override
  void runBuild() {
    final created = build();
    final ref = this.ref as $Ref<BrushSettings, BrushSettings>;
    final element =
        ref.element
            as $ClassProviderElement<
              AnyNotifier<BrushSettings, BrushSettings>,
              BrushSettings,
              Object?,
              Object?
            >;
    element.handleValue(ref, created);
  }
}
