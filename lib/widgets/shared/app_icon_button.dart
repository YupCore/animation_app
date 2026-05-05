import 'package:animation_app/theme/app_colors.dart';
import 'package:animation_app/theme/app_dimensions.dart';
import 'package:animation_app/widgets/shared/hover_widget.dart';
import 'package:flutter/material.dart';
import 'package:flutter_svg/flutter_svg.dart';

/// Unified pressable icon button used throughout the app.
///
/// Two visual variants:
/// - Default (fill): 40×40 container whose background shifts on hover/selection.
///   Used for tool palette buttons.
/// - Glow ([hoverGlow] = true): bare icon that emits a white shadow on hover.
///   Used for small action icons (e.g. swap colours).
class AppIconButton extends StatelessWidget {
  final String asset;
  final String? tooltip;
  final double size;
  final bool selected;
  final bool hoverGlow;
  final Color? iconColor;
  final VoidCallback? onClick;

  const AppIconButton(
    this.asset, {
    super.key,
    this.tooltip,
    this.size = AppDims.iconSm,
    this.selected = false,
    this.hoverGlow = false,
    this.iconColor = Colors.white,
    this.onClick,
  });

  @override
  Widget build(BuildContext context) {
    final btn = HoverWidget(
      onClick: onClick,
      builder: (context, hovered) => hoverGlow
          ? UnconstrainedBox(
              child: AnimatedContainer(
                duration: const Duration(milliseconds: 150),
                decoration: BoxDecoration(
                  borderRadius: BorderRadius.circular(AppDims.radius),
                  boxShadow: hovered
                      ? [
                          BoxShadow(
                            color: Colors.white.withValues(alpha: 0.45),
                            blurRadius: 10,
                            spreadRadius: 1,
                          ),
                        ]
                      : [],
                ),
                child: SvgPicture.asset(asset, width: size, height: size),
              ),
            )
          : UnconstrainedBox(
              child: AnimatedContainer(
                duration: const Duration(milliseconds: 150),
                width: size,
                height: size,
                decoration: BoxDecoration(
                  color: selected
                      ? kToolSelected
                      : hovered
                      ? kToolHovered
                      : kBgDark,
                  borderRadius: BorderRadius.circular(AppDims.radius),
                ),
                padding: const EdgeInsets.all(4),
                child: SvgPicture.asset(
                  asset,
                  colorFilter: iconColor != null
                      ? ColorFilter.mode(iconColor!, BlendMode.srcIn)
                      : null,
                ),
              ),
            ),
    );

    if (tooltip != null) {
      return Tooltip(message: tooltip!, child: btn);
    }
    return btn;
  }
}
