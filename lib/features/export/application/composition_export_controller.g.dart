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
    r'd7b95e9f7f750bda55a306db5acfce08684c12c8';

abstract class _$CompositionExportController
    extends $Notifier<CompositionExportState> {
  CompositionExportState build();
  @$mustCallSuper
  @override
  WhenComplete runBuild() {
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
    return element.handleCreate(ref, build);
  }
}
