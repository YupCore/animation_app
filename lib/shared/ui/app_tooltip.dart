import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class AppTooltip extends StatelessWidget {
  const AppTooltip({
    required this.message,
    required this.child,
    super.key,
    this.alignment = Alignment.topCenter,
    this.anchorAlignment = Alignment.bottomCenter,
  });

  final String message;
  final Widget child;
  final AlignmentGeometry alignment;
  final AlignmentGeometry anchorAlignment;

  @override
  Widget build(BuildContext context) {
    return Tooltip(
      alignment: alignment,
      anchorAlignment: anchorAlignment,
      tooltip: (context) {
        final colors = ColorScheme.of(context);
        return TooltipContainer(
          surfaceOpacity: 1,
          surfaceBlur: 0,
          padding: const EdgeInsets.symmetric(horizontal: 8, vertical: 6),
          backgroundColor: colors.tooltipBackground,
          borderRadius: BorderRadius.circular(AppDims.radius),
          child: Padding(
            padding: const EdgeInsets.symmetric(horizontal: 6, vertical: 2),
            child: Text(
              message,
              style: TextStyle(
                color: Colors.white,
                fontSize: 12,
                fontWeight: FontWeight.w600,
              ),
            ),
          ),
        );
      },
      child: child,
    );
  }
}
