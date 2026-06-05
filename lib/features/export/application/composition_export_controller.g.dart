// GENERATED CODE - DO NOT MODIFY BY HAND

part of 'composition_export_controller.dart';

// **************************************************************************
// RiverpodGenerator
// **************************************************************************

// GENERATED CODE - DO NOT MODIFY BY HAND
// ignore_for_file: type=lint, type=warning

@ProviderFor(CompositionExportController)
final compositionExportControllerProvider =
    CompositionExportControllerProvider._();

final class CompositionExportControllerProvider
    extends
        $NotifierProvider<CompositionExportController, CompositionExportState> {
  CompositionExportControllerProvider._()
    : super(
        from: null,
        argument: null,
        retry: null,
        name: r'compositionExportControllerProvider',
        isAutoDispose: false,
        dependencies: null,
        $allTransitiveDependencies: null,
      );

  @override
  String debugGetCreateSourceHash() => _$compositionExportControllerHash();

  @$internal
  @override
  CompositionExportController create() => CompositionExportController();

  /// {@macro riverpod.override_with_value}
  Override overrideWithValue(CompositionExportState value) {
    return $ProviderOverride(
      origin: this,
      providerOverride: $SyncValueProvider<CompositionExportState>(value),
    );
  }
}

String _$compositionExportControllerHash() =>
    r'812f0d2cc46eba9f019185f2e2d7cb0be0848485';

abstract class _$CompositionExportController
    extends $Notifier<CompositionExportState> {
  CompositionExportState build();

  @$mustCallSuper
  @override
  void runBuild() {
    final ref =
        this.ref as $Ref<CompositionExportState, CompositionExportState>;
    final element =
        ref.element
            as $ClassProviderElement<
              AnyNotifier<CompositionExportState, CompositionExportState>,
              CompositionExportState,
              Object?,
              Object?
            >;
    element.handleCreate(ref, build);
  }
}
