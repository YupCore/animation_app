import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/features/editor_shell/presentation/docked_editor_shell.dart';
import 'package:animation_app/features/editor_shell/presentation/top_panel.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class MainWindow extends StatelessWidget {
  const MainWindow({super.key});

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);

    return Column(
      children: [
        const TopPanel(),
        const Expanded(child: DockedEditorShell()),
        Container(
          height: AppDims.shellBottomBarHeight,
          color: colors.bottomBar,
        ),
      ],
    );
  }
}
