import 'dart:math' as math;

import 'package:animation_app/features/editor_shell/application/project_startup_controller.dart';
import 'package:animation_app/features/editor_shell/domain/project_startup_state.dart';
import 'package:animation_app/features/editor_shell/presentation/docked_editor_theme.dart';
import 'package:animation_app/features/editor_shell/presentation/project_settings_form.dart';
import 'package:animation_app/shared/engine/engine_project_settings.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:docking/docking.dart' as docking;
import 'package:flutter/material.dart' as m;
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' as shadcn;

const _defaultCreateSettings = EngineProjectSettings(
  width: 1920,
  height: 1080,
  fpsNumerator: 60,
  fpsDenominator: 1,
  durationFrames: 600,
  backgroundR: 0.0,
  backgroundG: 0.0,
  backgroundB: 0.0,
  backgroundA: 1.0,
);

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
    final currentSettings = ref.watch(
      engineServiceProvider.select((state) => state.projectSettings),
    );
    if (activeWindow == ProjectWindowKind.settings && currentSettings == null) {
      return const SizedBox.shrink();
    }

    final startupState = ref.watch(projectStartupControllerProvider);
    final initialSettings = activeWindow == ProjectWindowKind.create
        ? _defaultCreateSettings
        : currentSettings!;

    return Positioned.fill(
      child: LayoutBuilder(
        builder: (context, constraints) {
          final width = math.min(
            760.0,
            math.max(360.0, constraints.maxWidth - 48.0),
          );
          final height = math.min(
            720.0,
            math.max(420.0, constraints.maxHeight - 48.0),
          );
          return Align(
            alignment: Alignment.center,
            child: SizedBox(
              width: width,
              height: height,
              child: _FloatingProjectDockWindow(
                kind: activeWindow,
                initialSettings: initialSettings,
                engineInitialized: engineInitialized,
                busy: startupState.busy,
                errorMessage: startupState.errorMessage,
              ),
            ),
          );
        },
      ),
    );
  }
}

class _FloatingProjectDockWindow extends ConsumerWidget {
  const _FloatingProjectDockWindow({
    required this.kind,
    required this.initialSettings,
    required this.engineInitialized,
    required this.busy,
    required this.errorMessage,
  });

  final ProjectWindowKind kind;
  final EngineProjectSettings initialSettings;
  final bool engineInitialized;
  final bool busy;
  final String? errorMessage;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = shadcn.ColorScheme.of(context);
    final layout = docking.DockingLayout(
      root: docking.DockingItem(
        id: kind,
        name: switch (kind) {
          ProjectWindowKind.create => 'New Project',
          ProjectWindowKind.settings => 'Project Settings',
        },
        maximizable: false,
        widget: ColoredBox(
          color: colors.panel,
          child: Padding(
            padding: const EdgeInsets.all(AppDims.panelPadLg),
            child: ProjectSettingsForm(
              initialSettings: initialSettings,
              submitLabel: switch (kind) {
                ProjectWindowKind.create => 'Create',
                ProjectWindowKind.settings => 'Apply',
              },
              showPresets: true,
              busy: busy,
              enabled: engineInitialized,
              errorMessage: errorMessage,
              onCancel: () {
                ref
                    .read(projectStartupControllerProvider.notifier)
                    .closeProjectWindow();
              },
              onSubmit: (settings) async {
                try {
                  final controller = ref.read(
                    projectStartupControllerProvider.notifier,
                  );
                  switch (kind) {
                    case ProjectWindowKind.create:
                      await controller.createProject(settings);
                    case ProjectWindowKind.settings:
                      await controller.updateProjectSettings(settings);
                  }
                } catch (_) {
                  // Controller owns the visible error state.
                }
              },
            ),
          ),
        ),
      ),
    );

    return DecoratedBox(
      key: const ValueKey('project-floating-window'),
      decoration: BoxDecoration(
        border: Border.all(color: colors.border),
        boxShadow: [
          BoxShadow(
            color: colors.background.withValues(alpha: 0.52),
            blurRadius: 28,
            offset: const Offset(0, 16),
          ),
        ],
      ),
      child: docking.TabbedViewTheme(
        data: buildTabbedTheme(colors),
        child: docking.DockingTheme(
          data: docking.DockingThemeData(
            maximizeIcon: docking.IconProvider.data(
              m.Icons.open_in_full_rounded,
            ),
            restoreIcon: docking.IconProvider.data(
              m.Icons.close_fullscreen_rounded,
            ),
          ),
          child: docking.Docking(
            layout: layout,
            draggable: false,
            maximizableItem: false,
            maximizableTab: false,
            maximizableTabsArea: false,
            onItemClose: (_) {
              ref
                  .read(projectStartupControllerProvider.notifier)
                  .closeProjectWindow();
            },
          ),
        ),
      ),
    );
  }
}
