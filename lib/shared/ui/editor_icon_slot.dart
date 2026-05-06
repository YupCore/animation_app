import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class EditorIconSlot extends StatelessWidget {
  final double width;
  final double height;
  final Widget child;

  const EditorIconSlot({
    super.key,
    required this.width,
    required this.child,
    this.height = 16,
  });

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);

    return Container(
      width: width,
      height: height,
      color: colors.iconSlot,
      alignment: Alignment.center,
      child: child,
    );
  }
}
