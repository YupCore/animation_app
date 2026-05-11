import 'dart:math' as math;

import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_specs.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

const double brushControlHeight = 30;
const double brushLabelWidth = 104;
const double brushNumberInputWidth = 78;

class BrushControlRow extends StatelessWidget {
  const BrushControlRow({required this.label, required this.child, super.key});

  final String label;
  final Widget child;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Row(
      crossAxisAlignment: CrossAxisAlignment.center,
      spacing: AppDims.gapLg,
      children: [
        SizedBox(
          width: brushLabelWidth,
          child: Text(
            label,
            maxLines: 1,
            overflow: TextOverflow.ellipsis,
            style: TextStyle(
              color: colors.mutedForeground,
              fontSize: 12,
              height: 1.1,
              fontWeight: FontWeight.w700,
            ),
          ),
        ),
        Expanded(child: child),
      ],
    );
  }
}

class BrushControlFrame extends StatelessWidget {
  const BrushControlFrame({required this.child, super.key});

  final Widget child;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Container(
      height: brushControlHeight,
      decoration: BoxDecoration(
        color: colors.editorControlSurface,
        borderRadius: BorderRadius.circular(AppDims.radius),
        border: Border.all(color: colors.editorControlBorder),
      ),
      child: ClipRRect(
        borderRadius: BorderRadius.circular(AppDims.radius),
        child: child,
      ),
    );
  }
}

double clampBrushFloat(double value, NumericFieldSpec spec) {
  return math.min(spec.max, math.max(spec.min, value));
}
