import 'package:animation_app/features/editor_shell/application/editor_project_session_controller.dart';
import 'package:animation_app/features/editor_shell/application/project_file_dialog_client.dart';
import 'package:animation_app/features/editor_shell/domain/project_startup_state.dart';
import 'package:animation_app/shared/engine/engine_composition_settings.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'project_startup_controller.g.dart';

@Riverpod(keepAlive: true)
class ProjectStartupController extends _$ProjectStartupController {
  @override
  ProjectStartupState build() => const ProjectStartupState();

  void openCreateWindow() {
    state = state.copyWith(
      activeWindow: () => ProjectWindowKind.create,
      errorMessage: () => null,
    );
  }

  void openSettingsWindow() {
    final engineState = ref.read(engineServiceProvider);
    if (!engineState.initialized || !engineState.projectReady) {
      return;
    }
    state = state.copyWith(
      activeWindow: () => ProjectWindowKind.compositionSettings,
      errorMessage: () => null,
    );
  }

  void openCreateCompositionWindow() {
    final engineState = ref.read(engineServiceProvider);
    if (!engineState.initialized || !engineState.projectReady) {
      return;
    }
    state = state.copyWith(
      activeWindow: () => ProjectWindowKind.createComposition,
      errorMessage: () => null,
    );
  }

  void closeProjectWindow() {
    if (state.busy) {
      return;
    }
    state = state.copyWith(activeWindow: () => null, errorMessage: () => null);
  }

  void clearError() {
    if (state.errorMessage == null) {
      return;
    }
    state = state.copyWith(errorMessage: () => null);
  }

  Future<void> createProject(
    EngineCompositionSettings settings, {
    String projectName = '',
  }) async {
    if (state.busy) {
      return;
    }
    state = state.copyWith(busy: true, errorMessage: () => null);
    try {
      await ref
          .read(editorProjectSessionControllerProvider)
          .createProject(settings, projectName: projectName);
      state = state.copyWith(
        busy: false,
        activeWindow: () => null,
        errorMessage: () => null,
      );
    } catch (error) {
      state = state.copyWith(busy: false, errorMessage: () => error.toString());
      rethrow;
    }
  }

  Future<void> createComposition(
    EngineCompositionSettings settings, {
    String compositionName = '',
  }) async {
    if (state.busy) {
      return;
    }
    state = state.copyWith(busy: true, errorMessage: () => null);
    try {
      await ref
          .read(editorProjectSessionControllerProvider)
          .createComposition(settings, compositionName: compositionName);
      state = state.copyWith(
        busy: false,
        activeWindow: () => null,
        errorMessage: () => null,
      );
    } catch (error) {
      state = state.copyWith(busy: false, errorMessage: () => error.toString());
      rethrow;
    }
  }

  Future<void> updateDefaultCompositionSettings(
    EngineCompositionSettings settings,
  ) async {
    if (state.busy) {
      return;
    }
    state = state.copyWith(busy: true, errorMessage: () => null);
    try {
      await ref
          .read(editorProjectSessionControllerProvider)
          .updateDefaultCompositionSettings(settings);
      state = state.copyWith(
        busy: false,
        activeWindow: () => null,
        errorMessage: () => null,
      );
    } catch (error) {
      state = state.copyWith(busy: false, errorMessage: () => error.toString());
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

    state = state.copyWith(busy: true, errorMessage: () => null);
    try {
      await ref.read(editorProjectSessionControllerProvider).loadProject(path);
      state = state.copyWith(
        busy: false,
        activeWindow: () => null,
        errorMessage: () => null,
      );
    } catch (error) {
      state = state.copyWith(busy: false, errorMessage: () => error.toString());
      rethrow;
    }
  }
}
