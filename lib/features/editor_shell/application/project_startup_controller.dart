import 'dart:io';

import 'package:animation_app/features/editor_shell/application/editor_project_session_controller.dart';
import 'package:animation_app/features/editor_shell/application/project_file_dialog_client.dart';
import 'package:animation_app/features/editor_shell/application/project_session_store.dart';
import 'package:animation_app/features/editor_shell/domain/project_startup_state.dart';
import 'package:animation_app/features/editor_shell/domain/project_session_state.dart';
import 'package:animation_app/shared/engine/engine_composition_settings.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'project_startup_controller.g.dart';

@Riverpod(keepAlive: true)
class ProjectStartupController extends _$ProjectStartupController {
  @override
  ProjectStartupState build() => const ProjectStartupState();

  Future<void> loadRestoreCandidate() async {
    if (state.restoreCandidateLoading || state.lastProjectPath != null) {
      return;
    }
    state = state.copyWith(
      restoreCandidateLoading: true,
      errorMessage: () => null,
    );
    final session = await ref.read(projectSessionStoreProvider).loadSession();
    if (state.lastProjectPath != null) {
      state = state.copyWith(restoreCandidateLoading: false);
      return;
    }
    final path = session.lastProjectPath?.trim();
    if (path == null || path.isEmpty || !await _fileExists(path)) {
      state = state.copyWith(
        restoreCandidateLoading: false,
        lastProjectPath: () => null,
      );
      if (path != null && path.isNotEmpty) {
        await _saveSession(null);
      }
      return;
    }
    state = state.copyWith(
      restoreCandidateLoading: false,
      lastProjectPath: () => path,
    );
  }

  Future<void> restoreLastProject() async {
    if (state.busy) {
      return;
    }
    final path = state.lastProjectPath?.trim();
    if (path == null || path.isEmpty) {
      return;
    }
    if (!await _fileExists(path)) {
      await clearRestoreCandidate();
      return;
    }

    state = state.copyWith(busy: true, errorMessage: () => null);
    try {
      await ref.read(editorProjectSessionControllerProvider).loadProject(path);
      state = state.copyWith(
        busy: false,
        activeWindow: () => null,
        errorMessage: () => null,
        lastProjectPath: () => path,
      );
      await recordProjectPath(path);
    } catch (error) {
      state = state.copyWith(
        busy: false,
        lastProjectPath: () => path,
        errorMessage: () => 'Restore project failed: $error',
      );
      await _saveSession(path);
    }
  }

  Future<void> recordProjectPath(String path) async {
    final trimmed = path.trim();
    if (trimmed.isEmpty) {
      return;
    }
    state = state.copyWith(lastProjectPath: () => trimmed);
    await _saveSession(trimmed);
  }

  Future<void> clearRestoreCandidate() async {
    state = state.copyWith(lastProjectPath: () => null);
    await _saveSession(null);
  }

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
      await recordProjectPath(path);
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

  Future<void> _saveSession(String? path) async {
    try {
      await ref
          .read(projectSessionStoreProvider)
          .saveSession(ProjectSessionState(lastProjectPath: path));
    } catch (_) {
      // Session restore must never make project open/save fail.
    }
  }

  Future<bool> _fileExists(String path) async {
    try {
      return File(path).exists();
    } catch (_) {
      return false;
    }
  }
}
