import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/theme/icons.dart';
import 'package:animation_app/shared/ui/app_icon_button.dart';
import 'package:animation_app/shared/ui/app_tooltip.dart';
import 'package:animation_app/shared/ui/section_label.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class ToolbarToolGrid extends StatelessWidget {
  const ToolbarToolGrid({
    required this.selectedTool,
    required this.onToolSelected,
    super.key,
  });

  final ToolId selectedTool;
  final ValueChanged<ToolId> onToolSelected;

  @override
  Widget build(BuildContext context) {
    return Wrap(
      spacing: AppDims.gapSm,
      runSpacing: AppDims.gapSm,
      children: toolbarTools.map((tool) {
        return AppIconButton(
          tool.asset,
          tooltip: tool.tooltip,
          size: AppDims.toolSize,
          selected: selectedTool == tool.id,
          preserveIconColors: tool.preserveIconColors,
          onClick: () => onToolSelected(tool.id),
        );
      }).toList(),
    );
  }
}

class ToolbarColorSection extends StatelessWidget {
  const ToolbarColorSection({
    required this.primary,
    required this.secondary,
    required this.onPrimaryTap,
    required this.onSecondaryTap,
    required this.onSwap,
    super.key,
  });

  final ColorDerivative primary;
  final ColorDerivative secondary;
  final void Function(BuildContext context) onPrimaryTap;
  final void Function(BuildContext context) onSecondaryTap;
  final VoidCallback onSwap;

  @override
  Widget build(BuildContext context) {
    return SizedBox(
      height: 92,
      child: Stack(
        clipBehavior: Clip.none,
        children: [
          const Positioned(left: 0, top: 19, child: SectionLabel('Primary')),
          Positioned(
            left: 56,
            top: 0,
            child: _ColorSwatch(
              color: primary,
              tooltip: 'Primary color',
              onTap: onPrimaryTap,
            ),
          ),
          Positioned(
            left: 83,
            top: 29,
            child: _ColorSwatch(
              color: secondary,
              tooltip: 'Secondary color',
              onTap: onSecondaryTap,
            ),
          ),
          Positioned(
            left: 97,
            top: 4,
            child: AppIconButton(
              CustomIcon.convert,
              hoverGlow: true,
              size: 24,
              tooltip: 'Swap colors',
              onClick: onSwap,
            ),
          ),
          const Positioned(left: 12, top: 48, child: SectionLabel('Secondary')),
        ],
      ),
    );
  }
}

class ToolbarLastUsedGrid extends StatelessWidget {
  const ToolbarLastUsedGrid({
    required this.colors,
    required this.lastUsed,
    required this.onTapColor,
    super.key,
  });

  final ColorScheme colors;
  final List<ColorDerivative> lastUsed;
  final ValueChanged<ColorDerivative> onTapColor;

  @override
  Widget build(BuildContext context) {
    return Wrap(
      spacing: AppDims.gapSm,
      runSpacing: AppDims.gapSm,
      children: List.generate(12, (i) {
        final color = i < lastUsed.length ? lastUsed[i] : null;
        return SizedBox.square(
          dimension: AppDims.toolSize,
          child: color != null
              ? GestureDetector(
                  onTap: () => onTapColor(color),
                  child: ColoredBox(color: color.toColor()),
                )
              : ColoredBox(color: colors.timelineClip),
        );
      }),
    );
  }
}

class _ColorSwatch extends StatelessWidget {
  const _ColorSwatch({
    required this.color,
    required this.tooltip,
    required this.onTap,
  });

  final ColorDerivative color;
  final String tooltip;
  final void Function(BuildContext context) onTap;

  @override
  Widget build(BuildContext context) {
    return AppTooltip(
      message: tooltip,
      child: GestureDetector(
        onTap: () => onTap(context),
        child: Container(
          width: AppDims.toolSize,
          height: AppDims.toolSize,
          decoration: BoxDecoration(
            color: color.toColor(),
            border: Border.all(
              color: ColorScheme.of(context).background,
              width: 2,
            ),
          ),
          foregroundDecoration: BoxDecoration(
            border: Border.all(
              color: ColorScheme.of(context).foreground.withValues(alpha: 0.2),
              width: 2,
            ),
          ),
        ),
      ),
    );
  }
}
