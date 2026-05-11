// GENERATED CODE - DO NOT MODIFY BY HAND

part of 'editor_dock_controller.dart';

// **************************************************************************
// RiverpodGenerator
// **************************************************************************

// GENERATED CODE - DO NOT MODIFY BY HAND
// ignore_for_file: type=lint, type=warning

@ProviderFor(EditorDockController)
const editorDockControllerProvider = EditorDockControllerProvider._();

final class EditorDockControllerProvider
    extends $NotifierProvider<EditorDockController, EditorDockState> {
  const EditorDockControllerProvider._()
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
    r'17bef2f36f3af9bab92fb0ee0a9a0a73fe74a5a8';

abstract class _$EditorDockController extends $Notifier<EditorDockState> {
  EditorDockState build();
  @$mustCallSuper
  @override
  void runBuild() {
    final created = build();
    final ref = this.ref as $Ref<EditorDockState, EditorDockState>;
    final element =
        ref.element
            as $ClassProviderElement<
              AnyNotifier<EditorDockState, EditorDockState>,
              EditorDockState,
              Object?,
              Object?
            >;
    element.handleValue(ref, created);
  }
}
