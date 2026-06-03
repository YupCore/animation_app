// GENERATED CODE - DO NOT MODIFY BY HAND

part of 'editor_dock_controller.dart';

// **************************************************************************
// RiverpodGenerator
// **************************************************************************

// GENERATED CODE - DO NOT MODIFY BY HAND
// ignore_for_file: type=lint, type=warning

@ProviderFor(EditorDockController)
final editorDockControllerProvider = EditorDockControllerProvider._();

final class EditorDockControllerProvider
    extends $NotifierProvider<EditorDockController, EditorDockState> {
  EditorDockControllerProvider._()
    : super(
        from: null,
        argument: null,
        retry: null,
        name: r'editorDockControllerProvider',
        isAutoDispose: false,
        dependencies: null,
        $allTransitiveDependencies: null,
      );

  @override
  String debugGetCreateSourceHash() => _$editorDockControllerHash();

  @$internal
  @override
  EditorDockController create() => EditorDockController();

  /// {@macro riverpod.override_with_value}
  Override overrideWithValue(EditorDockState value) {
    return $ProviderOverride(
      origin: this,
      providerOverride: $SyncValueProvider<EditorDockState>(value),
    );
  }
}

String _$editorDockControllerHash() =>
    r'ae599460be386300cd11ae66d1e08ad95aec9f3e';

abstract class _$EditorDockController extends $Notifier<EditorDockState> {
  EditorDockState build();
  @$mustCallSuper
  @override
  void runBuild() {
    final ref = this.ref as $Ref<EditorDockState, EditorDockState>;
    final element =
        ref.element
            as $ClassProviderElement<
              AnyNotifier<EditorDockState, EditorDockState>,
              EditorDockState,
              Object?,
              Object?
            >;
    element.handleCreate(ref, build);
  }
}
