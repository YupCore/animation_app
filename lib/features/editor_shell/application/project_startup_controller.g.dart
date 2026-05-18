// GENERATED CODE - DO NOT MODIFY BY HAND

part of 'project_startup_controller.dart';

// **************************************************************************
// RiverpodGenerator
// **************************************************************************

// GENERATED CODE - DO NOT MODIFY BY HAND
// ignore_for_file: type=lint, type=warning

@ProviderFor(ProjectStartupController)
const projectStartupControllerProvider = ProjectStartupControllerProvider._();

final class ProjectStartupControllerProvider
    extends $NotifierProvider<ProjectStartupController, ProjectStartupState> {
  const ProjectStartupControllerProvider._()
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
    r'f91b931372813d452c771dcd188acbdddd023450';

abstract class _$ProjectStartupController
    extends $Notifier<ProjectStartupState> {
  ProjectStartupState build();
  @$mustCallSuper
  @override
  void runBuild() {
    final created = build();
    final ref = this.ref as $Ref<ProjectStartupState, ProjectStartupState>;
    final element =
        ref.element
            as $ClassProviderElement<
              AnyNotifier<ProjectStartupState, ProjectStartupState>,
              ProjectStartupState,
              Object?,
              Object?
            >;
    element.handleValue(ref, created);
  }
}
