import 'package:animation_app/features/editor_shell/application/project_startup_controller.dart';
import 'package:animation_app/features/editor_shell/presentation/project_settings_form.dart';
import 'package:animation_app/shared/engine/engine_project_settings.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class ProjectStartupOverlay extends ConsumerStatefulWidget {
  const ProjectStartupOverlay({super.key});

  @override
  ConsumerState<ProjectStartupOverlay> createState() =>
      _ProjectStartupOverlayState();
}

class _ProjectStartupOverlayState extends ConsumerState<ProjectStartupOverlay> {
  bool _showNewProjectForm = false;

  @override
  Widget build(BuildContext context) {
    final engineInitialized = ref.watch(
      engineServiceProvider.select((state) => state.initialized),
    );
    final startupState = ref.watch(projectStartupControllerProvider);
    final colors = ColorScheme.of(context);

    return Positioned.fill(
      child: Listener(
        key: const ValueKey('project-startup-overlay'),
        behavior: HitTestBehavior.opaque,
        child: ColoredBox(
          color: colors.background.withValues(alpha: 0.88),
          child: Center(
            child: ConstrainedBox(
              constraints: BoxConstraints(
                maxWidth: 640,
                maxHeight: MediaQuery.sizeOf(context).height * 0.86,
              ),
              child: DecoratedBox(
                decoration: BoxDecoration(
                  color: colors.popover,
                  border: Border.all(color: colors.border),
                  borderRadius: BorderRadius.circular(AppDims.radius),
                  boxShadow: [
                    BoxShadow(
                      color: colors.background.withValues(alpha: 0.45),
                      blurRadius: 24,
                      offset: const Offset(0, 14),
                    ),
                  ],
                ),
                child: Padding(
                  padding: const EdgeInsets.all(AppDims.panelPadLg),
                  child: SingleChildScrollView(
                    child: _showNewProjectForm
                        ? _buildNewProjectForm(
                            engineInitialized: engineInitialized,
                            busy: startupState.busy,
                            errorMessage: startupState.errorMessage,
                          )
                        : _buildChoicePanel(
                            context,
                            engineInitialized: engineInitialized,
                            busy: startupState.busy,
                            errorMessage: startupState.errorMessage,
                          ),
                  ),
                ),
              ),
            ),
          ),
        ),
      ),
    );
  }

  Widget _buildChoicePanel(
    BuildContext context, {
    required bool engineInitialized,
    required bool busy,
    required String? errorMessage,
  }) {
    return Column(
      key: const ValueKey('project-startup-choice'),
      mainAxisSize: MainAxisSize.min,
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        Row(
          children: [
            Container(
              width: 42,
              height: 42,
              decoration: BoxDecoration(
                color: ColorScheme.of(context).primary.withValues(alpha: 0.14),
                borderRadius: BorderRadius.circular(AppDims.radius),
                border: Border.all(color: ColorScheme.of(context).border),
              ),
              child: const Icon(Icons.movie_creation_outlined),
            ),
            const SizedBox(width: AppDims.panelPadMd),
            Expanded(
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  Text('Start Project').large().semiBold(),
                  const SizedBox(height: 2),
                  Text(
                    engineInitialized
                        ? 'Create a composition with real canvas settings, or open an existing project.'
                        : 'Initializing viewport engine...',
                  ).small().muted(),
                ],
              ),
            ),
          ],
        ),
        const SizedBox(height: AppDims.panelPadLg),
        _StartupActionTile(
          icon: Icons.add_box_outlined,
          title: 'New Composition',
          detail: 'Pick format, frame rate, duration, and background alpha.',
          enabled: engineInitialized && !busy,
          onPressed: () {
            ref.read(projectStartupControllerProvider.notifier).clearError();
            setState(() => _showNewProjectForm = true);
          },
        ),
        const SizedBox(height: AppDims.gapMd),
        _StartupActionTile(
          icon: Icons.folder_open,
          title: 'Open Project',
          detail: 'Load an existing AnimationAPP project from disk.',
          enabled: engineInitialized && !busy,
          onPressed: _openProject,
        ),
        Text(
          'Project commands stay disabled until a document is active.',
        ).xSmall.muted(),
        if (errorMessage != null) ...[
          const SizedBox(height: AppDims.gapMd),
          Text(
            errorMessage,
            style: TextStyle(color: ColorScheme.of(context).destructive),
          ).small(),
        ],
      ],
    );
  }

  Widget _buildNewProjectForm({
    required bool engineInitialized,
    required bool busy,
    required String? errorMessage,
  }) {
    return Column(
      key: const ValueKey('project-startup-new-form'),
      mainAxisSize: MainAxisSize.min,
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        Row(
          children: [
            IconButton.ghost(
              onPressed: busy
                  ? null
                  : () {
                      setState(() => _showNewProjectForm = false);
                    },
              icon: const Icon(Icons.arrow_back),
            ),
            const SizedBox(width: AppDims.gapSm),
            Expanded(child: Text('Composition Settings').large().semiBold()),
          ],
        ),
        const SizedBox(height: AppDims.panelPadMd),
        ProjectSettingsForm(
          initialSettings: const EngineProjectSettings(
            width: 1920,
            height: 1080,
            fpsNumerator: 60,
            fpsDenominator: 1,
            durationFrames: 600,
            backgroundR: 0.0,
            backgroundG: 0.0,
            backgroundB: 0.0,
            backgroundA: 1.0,
          ),
          submitLabel: 'Create',
          cancelLabel: 'Back',
          showPresets: true,
          busy: busy,
          enabled: engineInitialized,
          errorMessage: errorMessage,
          onCancel: () {
            setState(() => _showNewProjectForm = false);
          },
          onSubmit: (settings) async {
            await _createProject(settings);
          },
        ),
      ],
    );
  }

  Future<void> _openProject() async {
    try {
      await ref
          .read(projectStartupControllerProvider.notifier)
          .openProjectWithDialog();
    } catch (_) {
      // Controller owns the visible error state.
    }
  }

  Future<void> _createProject(EngineProjectSettings settings) async {
    try {
      await ref
          .read(projectStartupControllerProvider.notifier)
          .createProject(settings);
    } catch (_) {
      // Controller owns the visible error state.
    }
  }
}

class _StartupActionTile extends StatelessWidget {
  const _StartupActionTile({
    required this.icon,
    required this.title,
    required this.detail,
    required this.enabled,
    required this.onPressed,
  });

  final IconData icon;
  final String title;
  final String detail;
  final bool enabled;
  final VoidCallback onPressed;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return GestureDetector(
      key: title == 'New Composition'
          ? const ValueKey('project-startup-new')
          : const ValueKey('project-startup-open'),
      onTap: enabled ? onPressed : null,
      child: DecoratedBox(
        decoration: BoxDecoration(
          color: colors.card.withValues(alpha: enabled ? 0.66 : 0.34),
          border: Border.all(
            color: enabled
                ? colors.border
                : colors.border.withValues(alpha: 0.55),
          ),
          borderRadius: BorderRadius.circular(AppDims.radius),
        ),
        child: Padding(
          padding: const EdgeInsets.all(AppDims.panelPadMd),
          child: Row(
            children: [
              Icon(icon, size: 24),
              const SizedBox(width: AppDims.panelPadMd),
              Expanded(
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    Text(
                      title,
                      style: const TextStyle(fontWeight: FontWeight.w700),
                    ).small(),
                    const SizedBox(height: 2),
                    Text(detail).xSmall.muted,
                  ],
                ),
              ),
              const Icon(Icons.chevron_right, size: 18),
            ],
          ),
        ),
      ),
    );
  }
}
