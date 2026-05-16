import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/theme/editor_scale.dart';
import 'package:animation_app/features/editor_shell/presentation/docked_editor_shell.dart';
import 'package:animation_app/features/editor_shell/presentation/project_startup_overlay.dart';
import 'package:animation_app/features/editor_shell/presentation/top_panel.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class MainWindow extends ConsumerWidget {
  const MainWindow({super.key});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    final projectReady = ref.watch(
      engineServiceProvider.select((state) => state.projectReady),
    );

    return LayoutBuilder(
      builder: (context, constraints) {
        final scale = EditorScale.fromSize(constraints.biggest);
        return Column(
          children: [
            TopPanel(scale: scale),
            Expanded(
              child: Stack(
                children: [
                  const DockedEditorShell(),
                  if (!projectReady) const ProjectStartupOverlay(),
                ],
              ),
            ),
            Container(
              height: AppDims.shellBottomBarHeight * scale,
              color: colors.bottomBar,
            ),
          ],
        );
      },
    );
  }
}
