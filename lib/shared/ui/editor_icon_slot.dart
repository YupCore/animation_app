import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class EditorIconSlot extends StatelessWidget {
  final double width;
  final double height;
  final Widget child;
  final BorderRadiusGeometry? borderRadius;

  const EditorIconSlot({
    super.key,
    required this.width,
    required this.child,
    this.height = 16,
    this.borderRadius,
  });

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);

    return DecoratedBox(
      decoration: BoxDecoration(
        color: colors.iconSlot,
        borderRadius: borderRadius,
      ),
      child: SizedBox(
        width: width,
        height: height,
        child: Center(child: child),
      ),
    );
  }
}
