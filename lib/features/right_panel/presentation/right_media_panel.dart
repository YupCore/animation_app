import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class RightMediaPanel extends StatelessWidget {
  const RightMediaPanel({super.key});

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return ColoredBox(
      color: colors.panel,
      child: const Center(child: Text('Media panel content scaffold')),
    );
  }
}
