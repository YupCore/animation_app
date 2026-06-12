import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/app_tooltip.dart';
import 'package:flutter_svg/flutter_svg.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

/// Unified icon button used throughout the app.
///
/// Two visual variants:
/// - Default (fill): toggle-style button whose background shifts on selection.
///   Used for tool palette buttons.
/// - Glow ([hoverGlow] = true): ghost icon button with a white glow on hover.
///   Used for small action icons (e.g. swap colours).
class AppIconButton extends StatelessWidget {
  final String asset;
  final String? tooltip;
  final double size;
  final bool selected;
  final bool hoverGlow;
  final bool preserveIconColors;
  final Color? iconColor;
  final VoidCallback? onClick;

  const AppIconButton(
    this.asset, {
    super.key,
    this.tooltip,
    this.size = AppDims.iconSm,
    this.selected = false,
    this.hoverGlow = false,
    this.preserveIconColors = false,
    this.iconColor,
    this.onClick,
  });

  @override
  Widget build(BuildContext context) {
    final Widget btn = hoverGlow
        ? _GlowIconButton(asset: asset, size: size, onPressed: onClick)
        : _FillIconButton(
            asset: asset,
            size: size,
            selected: selected,
            preserveIconColors: preserveIconColors,
            iconColor: iconColor,
            onPressed: onClick,
          );

    if (tooltip != null) {
      return AppTooltip(message: tooltip!, child: btn);
    }
    return btn;
  }
}

enum AppSmallIconButtonBackground { filled, ghost }

class AppSmallIconButton extends StatelessWidget {
  const AppSmallIconButton({
    required this.child,
    this.tooltip,
    this.selected = false,
    this.enabled = true,
    this.dimension = 18,
    this.iconSize = 12,
    this.background = AppSmallIconButtonBackground.ghost,
    this.showBorder = false,
    this.onPressed,
    super.key,
  });

  final Widget child;
  final String? tooltip;
  final bool selected;
  final bool enabled;
  final double dimension;
  final double iconSize;
  final AppSmallIconButtonBackground background;
  final bool showBorder;
  final VoidCallback? onPressed;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final button = SizedBox.square(
      dimension: dimension,
      child: Button(
        onPressed: enabled ? onPressed : null,
        style: ButtonStyle(
          variance: ButtonVariance.ghost.copyWith(
            decoration: (context, states, decoration) => BoxDecoration(
              color: _backgroundColor(colors, states.hovered),
              borderRadius: BorderRadius.circular(AppDims.radiusSm),
              border: showBorder
                  ? Border.all(
                      color: selected
                          ? colors.toolSelected
                          : colors.editorControlBorder,
                    )
                  : null,
            ),
            padding: (context, states, padding) => EdgeInsets.zero,
          ),
          density: ButtonDensity.icon,
        ),
        child: IconTheme(
          data: IconThemeData(
            color: enabled ? colors.foreground : colors.mutedForeground,
            size: iconSize,
          ),
          child: child,
        ),
      ),
    );

    if (tooltip == null) {
      return button;
    }
    return AppTooltip(message: tooltip!, child: button);
  }

  Color _backgroundColor(ColorScheme colors, bool hovered) {
    if (selected) {
      return colors.toolSelected;
    }
    return switch (background) {
      AppSmallIconButtonBackground.filled => hovered
          ? colors.toolHovered
          : colors.editorControlSurface,
      AppSmallIconButtonBackground.ghost => hovered
          ? colors.toolHovered
          : Colors.transparent,
    };
  }
}

/// Toggle-style tool button with selected/hovered background.
class _FillIconButton extends StatelessWidget {
  final String asset;
  final double size;
  final bool selected;
  final bool preserveIconColors;
  final Color? iconColor;
  final VoidCallback? onPressed;

  const _FillIconButton({
    required this.asset,
    required this.size,
    required this.selected,
    required this.preserveIconColors,
    this.iconColor,
    this.onPressed,
  });

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final tint = preserveIconColors ? null : iconColor ?? colors.foreground;
    final background = selected ? colors.toolSelected : colors.toolSlot;

    return SizedBox(
      width: size,
      height: size,
      child: Button(
        onPressed: onPressed,
        style: ButtonStyle(
          variance: ButtonVariance.ghost.copyWith(
            decoration: (context, states, decoration) => BoxDecoration(
              color: states.hovered && !selected
                  ? colors.toolHovered
                  : background,
              borderRadius: BorderRadius.circular(AppDims.radius),
            ),
            padding: (context, states, padding) => EdgeInsets.zero,
          ),
          density: ButtonDensity.icon,
        ),
        child: Padding(
          padding: const EdgeInsets.all(4),
          child: SvgPicture.asset(
            asset,
            colorFilter: tint != null
                ? ColorFilter.mode(tint, BlendMode.srcIn)
                : null,
          ),
        ),
      ),
    );
  }
}

/// Ghost icon button that uses shadcn button states for hover glow.
class _GlowIconButton extends StatelessWidget {
  final String asset;
  final double size;
  final VoidCallback? onPressed;

  const _GlowIconButton({
    required this.asset,
    required this.size,
    this.onPressed,
  });

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);

    return SizedBox.square(
      dimension: size,
      child: Button(
        onPressed: onPressed,
        style: ButtonStyle(
          variance: ButtonVariance.ghost
              .withBackgroundColor(hoverColor: colors.muted)
              .copyWith(
                decoration: (context, states, decoration) {
                  final box = decoration is BoxDecoration
                      ? decoration
                      : const BoxDecoration();

                  return box.copyWith(
                    borderRadius: BorderRadius.circular(AppDims.radius),
                    boxShadow: states.hovered
                        ? [
                            BoxShadow(
                              color: colors.foreground.withValues(alpha: 0.35),
                              blurRadius: 10,
                              spreadRadius: 1,
                            ),
                          ]
                        : null,
                  );
                },
                padding: (context, states, padding) => EdgeInsets.zero,
              ),
          density: ButtonDensity.icon,
        ),
        child: SvgPicture.asset(asset, width: size, height: size),
      ),
    );
  }
}
