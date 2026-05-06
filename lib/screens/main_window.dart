import 'package:animation_app/theme/app_colors.dart';
import 'package:animation_app/widgets/media_sidebar.dart';
import 'package:animation_app/widgets/timeline/timeline_panel.dart';
import 'package:animation_app/widgets/toolbar.dart';
import 'package:animation_app/widgets/top_panel.dart';
import 'package:animation_app/widgets/viewport_panel.dart';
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
              MediaSidebar(),
            ],
          ),
        ),
        const TimelinePanel(),
        Container(height: 34, color: colors.bottomBar),
      ],
    );
  }
}
