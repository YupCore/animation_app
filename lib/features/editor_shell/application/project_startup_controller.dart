import 'package:animation_app/features/editor_shell/application/project_file_dialog_client.dart';
import 'package:animation_app/features/editor_shell/domain/project_startup_state.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/shared/engine/engine_project_settings.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'project_startup_controller.g.dart';

@Riverpod(keepAlive: true)
class ProjectStartupController extends _$ProjectStartupController {
  @override
  ProjectStartupState build() => const ProjectStartupState();

  void clearError() {
    if (state.errorMessage == null) {
      return;
    }
    state = state.copyWith(errorMessage: () => null);
  }

  Future<void> createProject(EngineProjectSettings settings) async {
    if (state.busy) {
      return;
    }
    state = const ProjectStartupState(busy: true);
    try {
      await ref.read(engineServiceProvider.notifier).createProject(settings);
      final appliedSettings =
          ref.read(engineServiceProvider).projectSettings ?? settings;
      ref
          .read(viewportPanelControllerProvider.notifier)
          .applyProjectSettings(appliedSettings);
      state = const ProjectStartupState();
    } catch (error) {
      state = ProjectStartupState(errorMessage: error.toString());
      rethrow;
    }
  }

  Future<void> updateProjectSettings(EngineProjectSettings settings) async {
    if (state.busy) {
      return;
    }
    state = const ProjectStartupState(busy: true);
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .updateProjectSettings(settings);
      final appliedSettings =
          ref.read(engineServiceProvider).projectSettings ?? settings;
      ref
          .read(viewportPanelControllerProvider.notifier)
          .applyProjectSettings(appliedSettings);
      state = const ProjectStartupState();
    } catch (error) {
      state = ProjectStartupState(errorMessage: error.toString());
      rethrow;
    }
  }

  Future<void> openProjectWithDialog() async {
    if (state.busy) {
      return;
    }
    final path = await ref
        .read(projectFileDialogClientProvider)
        .pickOpenProjectPath();
    if (path == null) {
      return;
    }

    state = const ProjectStartupState(busy: true);
    try {
      await ref.read(engineServiceProvider.notifier).load(path);
      final settings = ref.read(engineServiceProvider).projectSettings;
      if (settings != null) {
        ref
            .read(viewportPanelControllerProvider.notifier)
            .applyProjectSettings(settings);
      }
      state = const ProjectStartupState();
    } catch (error) {
      state = ProjectStartupState(errorMessage: error.toString());
      rethrow;
    }
  }
}
