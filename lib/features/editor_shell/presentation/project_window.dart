import 'package:animation_app/features/editor_shell/application/project_startup_controller.dart';
import 'package:animation_app/features/editor_shell/application/editor_project_session_controller.dart';
import 'package:animation_app/features/editor_shell/domain/project_startup_state.dart';
import 'package:animation_app/features/editor_shell/presentation/composition_settings_form.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_composition_settings.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/ui/floating_editor_window.dart';
import 'package:flutter/material.dart' as m;
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' show ColorScheme;

class ProjectWindowHost extends ConsumerWidget {
  const ProjectWindowHost({super.key});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final activeWindow = ref.watch(
      projectStartupControllerProvider.select((state) => state.activeWindow),
    );
    if (activeWindow == null) {
      return const SizedBox.shrink();
    }

    final engineInitialized = ref.watch(
      engineServiceProvider.select((state) => state.initialized),
    );
    final projectReady = ref.watch(
      engineServiceProvider.select((state) => state.projectReady),
    );
    final projectSnapshot = ref.watch(
      engineServiceProvider.select((state) => state.projectSnapshot),
    );
    final engineDefaults = ref.watch(
      engineServiceProvider.select((state) => state.engineDefaults),
    );
    if (engineDefaults == null) {
      return const SizedBox.shrink();
    }
    if (activeWindow == ProjectWindowKind.compositionSettings &&
        (projectSnapshot == null || projectSnapshot.compositions.isEmpty)) {
      return const SizedBox.shrink();
    }
    if (activeWindow == ProjectWindowKind.createComposition &&
        (projectSnapshot == null || projectSnapshot.compositions.isEmpty)) {
      return const SizedBox.shrink();
    }

    final startupState = ref.watch(projectStartupControllerProvider);
    final initialSettings = switch (activeWindow) {
      ProjectWindowKind.create => engineDefaults.newProjectComposition,
      ProjectWindowKind.createComposition => transparentCompositionSettingsFrom(
        sourceCompositionForNewComposition(projectSnapshot!),
        defaults: engineDefaults,
      ),
      ProjectWindowKind.compositionSettings => _settingsForDefaultComposition(
        projectSnapshot!,
      ),
    };

    return Positioned.fill(
      child: FloatingEditorWindow(
        key: const ValueKey('project-floating-window'),
        title: switch (activeWindow) {
          ProjectWindowKind.create => 'New Project',
          ProjectWindowKind.createComposition => 'New Composition',
          ProjectWindowKind.compositionSettings => 'Composition Settings',
        },
        titleIcon: Builder(
          builder: (context) => m.Icon(
            m.Icons.movie_creation_outlined,
            size: 16,
            color: ColorScheme.of(context).mutedForeground,
          ),
        ),
        preferredSize: const Size(440, 0),
        minSize: const Size(360, 0),
        margin: EdgeInsets.zero,
        shrinkWrapHeight: true,
        surfaceKey: const ValueKey('project-floating-window-surface'),
        titleBarKey: const ValueKey('project-floating-window-titlebar'),
        onClose: () {
          ref
              .read(projectStartupControllerProvider.notifier)
              .closeProjectWindow();
        },
        child: CompositionSettingsForm(
          initialSettings: initialSettings,
          showProjectName:
              activeWindow == ProjectWindowKind.create ||
              activeWindow == ProjectWindowKind.createComposition,
          submitLabel: switch (activeWindow) {
            ProjectWindowKind.create => 'Create Project',
            ProjectWindowKind.createComposition => 'Create Composition',
            ProjectWindowKind.compositionSettings => 'Apply Settings',
          },
          showPresets: true,
          busy: startupState.busy,
          enabled: activeWindow == ProjectWindowKind.createComposition
              ? engineInitialized && projectReady
              : engineInitialized,
          errorMessage: startupState.errorMessage,
          onCancel: () {
            ref
                .read(projectStartupControllerProvider.notifier)
                .closeProjectWindow();
          },
          onSubmit: (settings, projectName) async {
            try {
              final controller = ref.read(
                projectStartupControllerProvider.notifier,
              );
              switch (activeWindow) {
                case ProjectWindowKind.create:
                  await controller.createProject(
                    settings,
                    projectName: projectName,
                  );
                case ProjectWindowKind.createComposition:
                  await controller.createComposition(
                    settings,
                    compositionName: projectName,
                  );
                case ProjectWindowKind.compositionSettings:
                  await controller.updateDefaultCompositionSettings(settings);
              }
            } catch (_) {
              // Controller owns the visible error state.
            }
          },
        ),
      ),
    );
  }
}

EngineCompositionSettings _settingsForDefaultComposition(
  EngineProjectSnapshot snapshot,
) {
  for (final composition in snapshot.compositions) {
    if (composition.id == snapshot.defaultCompositionId) {
      return compositionSettingsFromSnapshot(composition);
    }
  }
  return compositionSettingsFromSnapshot(snapshot.compositions.first);
}
