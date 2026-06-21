import 'package:animation_app/shared/theme/editor_scale.dart';
import 'package:animation_app/features/editor_shell/presentation/docked_editor_shell.dart';
import 'package:animation_app/features/editor_shell/presentation/editor_preferences_window.dart';
import 'package:animation_app/features/editor_shell/presentation/hardware_capability_window.dart';
import 'package:animation_app/features/editor_shell/presentation/project_window.dart';
import 'package:animation_app/features/editor_shell/presentation/top_panel.dart';
import 'package:animation_app/features/export/presentation/composition_export_window.dart';
import 'package:animation_app/features/timeline/presentation/onion_skin_settings_window.dart';
import 'package:animation_app/features/timeline/presentation/solid_layer_settings_dialog.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class MainWindow extends StatelessWidget {
  const MainWindow({super.key});

  @override
  Widget build(BuildContext context) {
    return LayoutBuilder(
      builder: (context, constraints) {
        final scale = EditorScale.fromSize(constraints.biggest);
        return Stack(
          children: [
            Column(
              children: [
                TopPanel(scale: scale),
                Expanded(
                  child: Stack(
                    children: [
                      const DockedEditorShell(),
                      const ProjectWindowHost(),
                      const EditorPreferencesWindowHost(),
                      const TimelineOnionSkinSettingsWindowHost(),
                      const CompositionExportWindowHost(),
                      const SolidLayerSettingsDialogHost(),
                    ],
                  ),
                ),
              ],
            ),
            const HardwareCapabilityWindowHost(),
          ],
        );
      },
    );
  }
}
