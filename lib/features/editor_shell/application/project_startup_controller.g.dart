// GENERATED CODE - DO NOT MODIFY BY HAND

part of 'project_startup_controller.dart';

// **************************************************************************
// RiverpodGenerator
// **************************************************************************

// GENERATED CODE - DO NOT MODIFY BY HAND
// ignore_for_file: type=lint, type=warning

@ProviderFor(ProjectStartupController)
final projectStartupControllerProvider = ProjectStartupControllerProvider._();

final class ProjectStartupControllerProvider
    extends $NotifierProvider<ProjectStartupController, ProjectStartupState> {
  ProjectStartupControllerProvider._()
    : super(
        from: null,
        argument: null,
        retry: null,
        name: r'projectStartupControllerProvider',
        isAutoDispose: false,
        dependencies: null,
        $allTransitiveDependencies: null,
      );

  @override
  String debugGetCreateSourceHash() => _$projectStartupControllerHash();

  @$internal
  @override
  ProjectStartupController create() => ProjectStartupController();

  /// {@macro riverpod.override_with_value}
  Override overrideWithValue(ProjectStartupState value) {
    return $ProviderOverride(
      origin: this,
      providerOverride: $SyncValueProvider<ProjectStartupState>(value),
    );
  }
}

String _$projectStartupControllerHash() =>
    r'dd92ce2b9df4a836c186c8c1be0a47806da697d8';

abstract class _$ProjectStartupController
    extends $Notifier<ProjectStartupState> {
  ProjectStartupState build();
  @$mustCallSuper
  @override
  WhenComplete runBuild() {
    final ref = this.ref as $Ref<ProjectStartupState, ProjectStartupState>;
    final element =
        ref.element
            as $ClassProviderElement<
              AnyNotifier<ProjectStartupState, ProjectStartupState>,
              ProjectStartupState,
              Object?,
              Object?
            >;
    return element.handleCreate(ref, build);
  }
}
