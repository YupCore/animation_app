// GENERATED CODE - DO NOT MODIFY BY HAND

part of 'toolbar_repository.dart';

// **************************************************************************
// RiverpodGenerator
// **************************************************************************

// GENERATED CODE - DO NOT MODIFY BY HAND
// ignore_for_file: type=lint, type=warning

@ProviderFor(toolbarRepository)
const toolbarRepositoryProvider = ToolbarRepositoryProvider._();

final class ToolbarRepositoryProvider
    extends
        $FunctionalProvider<
          ToolbarRepository,
          ToolbarRepository,
          ToolbarRepository
        >
    with $Provider<ToolbarRepository> {
  const ToolbarRepositoryProvider._()
    : super(
        from: null,
        argument: null,
        retry: null,
        name: r'toolbarRepositoryProvider',
        isAutoDispose: false,
        dependencies: null,
        $allTransitiveDependencies: null,
      );

  @override
  String debugGetCreateSourceHash() => _$toolbarRepositoryHash();

  @$internal
  @override
  $ProviderElement<ToolbarRepository> $createElement(
    $ProviderPointer pointer,
  ) => $ProviderElement(pointer);

  @override
  ToolbarRepository create(Ref ref) {
    return toolbarRepository(ref);
  }

  /// {@macro riverpod.override_with_value}
  Override overrideWithValue(ToolbarRepository value) {
    return $ProviderOverride(
      origin: this,
      providerOverride: $SyncValueProvider<ToolbarRepository>(value),
    );
  }
}

String _$toolbarRepositoryHash() => r'0a1afb08b4192f04fa64c0b41617c76708739591';
