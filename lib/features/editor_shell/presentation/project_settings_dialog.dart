import 'package:animation_app/features/editor_shell/application/project_startup_controller.dart';
import 'package:animation_app/features/editor_shell/presentation/project_settings_form.dart';
import 'package:animation_app/shared/engine/engine_project_settings.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class ProjectSettingsDialog extends ConsumerWidget {
  const ProjectSettingsDialog({required this.initialSettings, super.key});

  final EngineProjectSettings initialSettings;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final state = ref.watch(projectStartupControllerProvider);
    return AlertDialog(
      title: const Text('Project Settings'),
      content: SizedBox(
        width: 640,
        child: ConstrainedBox(
          constraints: BoxConstraints(
            maxHeight: MediaQuery.sizeOf(context).height * 0.76,
          ),
          child: SingleChildScrollView(
            padding: const EdgeInsets.only(top: AppDims.gapSm),
            child: ProjectSettingsForm(
              initialSettings: initialSettings,
              submitLabel: 'Apply',
              showPresets: true,
              busy: state.busy,
              errorMessage: state.errorMessage,
              onCancel: () => Navigator.of(context).pop(),
              onSubmit: (settings) async {
                try {
                  await ref
                      .read(projectStartupControllerProvider.notifier)
                      .updateProjectSettings(settings);
                  if (context.mounted) {
                    Navigator.of(context).pop();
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
  }
}
