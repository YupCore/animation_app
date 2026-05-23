// GENERATED CODE - DO NOT MODIFY BY HAND

part of 'editor_preferences_store.dart';

// **************************************************************************
// RiverpodGenerator
// **************************************************************************

// GENERATED CODE - DO NOT MODIFY BY HAND
// ignore_for_file: type=lint, type=warning

@ProviderFor(editorPreferencesStore)
final editorPreferencesStoreProvider = EditorPreferencesStoreProvider._();

final class EditorPreferencesStoreProvider
    extends
        $FunctionalProvider<
          EditorPreferencesStore,
          EditorPreferencesStore,
          EditorPreferencesStore
        >
    with $Provider<EditorPreferencesStore> {
  EditorPreferencesStoreProvider._()
    : super(
        from: null,
        argument: null,
        retry: null,
        name: r'editorPreferencesStoreProvider',
        isAutoDispose: false,
        dependencies: null,
        $allTransitiveDependencies: null,
      );

  @override
  String debugGetCreateSourceHash() => _$editorPreferencesStoreHash();

  @$internal
  @override
  $ProviderElement<EditorPreferencesStore> $createElement(
    $ProviderPointer pointer,
  ) => $ProviderElement(pointer);

  @override
  EditorPreferencesStore create(Ref ref) {
    return editorPreferencesStore(ref);
  }

  /// {@macro riverpod.override_with_value}
  Override overrideWithValue(EditorPreferencesStore value) {
    return $ProviderOverride(
      origin: this,
      providerOverride: $SyncValueProvider<EditorPreferencesStore>(value),
    );
  }
}

String _$editorPreferencesStoreHash() =>
    r'f18a29ed1060ce23e012452be3ed35681915274b';
