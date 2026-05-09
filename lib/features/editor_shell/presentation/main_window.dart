import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/features/right_panel/presentation/right_sidebar.dart';
import 'package:animation_app/features/timeline/presentation/timeline_panel.dart';
import 'package:animation_app/features/toolbar/presentation/toolbar.dart';
import 'package:animation_app/features/editor_shell/presentation/top_panel.dart';
import 'package:animation_app/features/viewport/presentation/viewport_panel.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class MainWindow extends StatelessWidget {
  const MainWindow({super.key});

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);

    return Column(
      children: [
        const TopPanel(),
        Expanded(
          child: Row(
            crossAxisAlignment: CrossAxisAlignment.stretch,
            children: const [
              Toolbar(),
              Expanded(child: ViewportPanel()),
              RightSidebar(),
            ],
          ),
        ),
        const TimelinePanel(),
        Container(
          height: AppDims.shellBottomBarHeight,
          color: colors.bottomBar,
        ),
      ],
    );
  }
}
