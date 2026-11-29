// GENERATED CODE - DO NOT MODIFY BY HAND

part of 'editor_preferences_controller.dart';

// **************************************************************************
// RiverpodGenerator
// **************************************************************************

// GENERATED CODE - DO NOT MODIFY BY HAND
// ignore_for_file: type=lint, type=warning

@ProviderFor(EditorPreferencesController)
final editorPreferencesControllerProvider =
    EditorPreferencesControllerProvider._();

final class EditorPreferencesControllerProvider
    extends
        $AsyncNotifierProvider<
          EditorPreferencesController,
          EditorPreferencesState
        > {
  EditorPreferencesControllerProvider._()
    : super(
        from: null,
        argument: null,
        retry: null,
        name: r'editorPreferencesControllerProvider',
        isAutoDispose: false,
        dependencies: null,
        $allTransitiveDependencies: null,
      );

  @override
  String debugGetCreateSourceHash() => _$editorPreferencesControllerHash();

  @$internal
  @override
  EditorPreferencesController create() => EditorPreferencesController();
}

String _$editorPreferencesControllerHash() =>
    r'2dabb4dc5b50b51a2bc3ee6ab0d088d4afa968ea';

abstract class _$EditorPreferencesController
    extends $AsyncNotifier<EditorPreferencesState> {
  FutureOr<EditorPreferencesState> build();
  @$mustCallSuper
  @override
  WhenComplete runBuild() {
    final ref =
        this.ref
            as $Ref<AsyncValue<EditorPreferencesState>, EditorPreferencesState>;
    final element =
        ref.element
            as $ClassProviderElement<
              AnyNotifier<
                AsyncValue<EditorPreferencesState>,
                EditorPreferencesState
              >,
              AsyncValue<EditorPreferencesState>,
              Object?,
              Object?
            >;
    return element.handleCreate(ref, build);
  }
}
