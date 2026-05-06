import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class EditorTabButton extends StatelessWidget {
  final bool selected;
  final VoidCallback onPressed;
  final Widget child;
  final Color activeColor;
  final Color inactiveColor;
  final AlignmentGeometry alignment;
  final EdgeInsetsGeometry padding;
  final double borderRadius;
  final double? width;
  final double? height;
  final BoxConstraints? constraints;

  const EditorTabButton({
    super.key,
    required this.selected,
    required this.onPressed,
    required this.child,
    required this.activeColor,
    required this.inactiveColor,
    this.alignment = Alignment.center,
    this.padding = EdgeInsets.zero,
    this.borderRadius = AppDims.radiusSm,
    this.width,
    this.height,
    this.constraints,
  });

  @override
  Widget build(BuildContext context) {
    Widget button = Button(
      onPressed: onPressed,
      style: ButtonStyle(
        variance: ButtonVariance.ghost.copyWith(
          decoration: (context, states, decoration) => BoxDecoration(
            color: selected || states.hovered ? activeColor : inactiveColor,
            borderRadius: BorderRadius.circular(borderRadius),
          ),
          padding: (context, states, basePadding) => padding,
        ),
        density: ButtonDensity.normal,
      ),
      alignment: alignment,
      child: child,
    );

    if (constraints != null) {
      button = ConstrainedBox(constraints: constraints!, child: button);
    }

    if (width != null || height != null) {
      button = SizedBox(width: width, height: height, child: button);
    }

    return button;
  }
}
