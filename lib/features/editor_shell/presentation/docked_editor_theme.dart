import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:docking/docking.dart';
import 'package:flutter/material.dart' as m;
import 'package:flutter/widgets.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' as shadcn;

TabbedViewThemeData buildTabbedTheme(shadcn.ColorScheme colors) {
  final borderColor = colors.background.withValues(alpha: 0.92);
  final outlineColor = colors.foreground.withValues(alpha: 0.14);
  final tabBarColor = colors.topBar;
  final selectedTabColor = colors.panel;
  final textColor = colors.foreground;
  final iconColor = colors.mutedForeground;
  final inactiveTabColor = m.Color.lerp(tabBarColor, colors.panel, 0.28)!;
  final hoveredTabColor = m.Color.lerp(tabBarColor, colors.panel, 0.42)!;
  final buttonRadius = m.BorderRadius.circular(AppDims.radius);
  const tabRadius = m.BorderRadius.only(
    topLeft: Radius.circular(AppDims.radius),
    topRight: Radius.circular(AppDims.radius),
  );

  final theme = TabbedViewThemeData.minimalist();
  theme.tabsArea
    ..color = tabBarColor
    ..border = m.Border(bottom: m.BorderSide(color: borderColor, width: 1))
    ..buttonsAreaDecoration = m.BoxDecoration(color: tabBarColor)
    ..buttonsAreaPadding = const EdgeInsets.symmetric(
      horizontal: AppDims.gapSm,
      vertical: 2,
    )
    ..buttonPadding = const EdgeInsets.all(3)
    ..buttonsGap = 2
    ..buttonsOffset = AppDims.gapSm
    ..buttonIconSize = 13
    ..normalButtonColor = iconColor
    ..hoverButtonColor = textColor
    ..disabledButtonColor = iconColor.withValues(alpha: 0.45)
    ..normalButtonBackground = m.BoxDecoration(
      color: m.Colors.transparent,
      borderRadius: buttonRadius,
    )
    ..hoverButtonBackground = m.BoxDecoration(
      color: colors.toolHovered,
      borderRadius: buttonRadius,
    )
    ..menuIcon = IconProvider.data(m.Icons.keyboard_arrow_down_rounded);

  theme.tab
    ..closeIcon = IconProvider.data(m.Icons.close_rounded)
    ..textStyle = m.TextStyle(
      fontSize: 11,
      color: textColor,
      fontWeight: m.FontWeight.w500,
    )
    ..padding = const EdgeInsets.fromLTRB(10, 6, 6, 5)
    ..paddingWithoutButton = const EdgeInsets.fromLTRB(10, 6, 10, 5)
    ..margin = const EdgeInsets.fromLTRB(1, 3, 1, 0)
    ..buttonsOffset = 2
    ..buttonPadding = const EdgeInsets.all(2)
    ..buttonsGap = 1
    ..buttonIconSize = 12
    ..normalButtonColor = iconColor
    ..hoverButtonColor = textColor
    ..disabledButtonColor = iconColor.withValues(alpha: 0.45)
    ..decoration = m.BoxDecoration(
      color: inactiveTabColor,
      borderRadius: tabRadius,
      border: m.Border.all(color: outlineColor, width: 1),
    )
    ..draggingDecoration = m.BoxDecoration(
      color: selectedTabColor,
      borderRadius: tabRadius,
      border: m.Border.all(color: outlineColor, width: 1),
    )
    ..normalButtonBackground = m.BoxDecoration(
      color: m.Colors.transparent,
      borderRadius: buttonRadius,
    )
    ..hoverButtonBackground = m.BoxDecoration(
      color: colors.toolHovered,
      borderRadius: buttonRadius,
    )
    ..selectedStatus = TabStatusThemeData(
      decoration: m.BoxDecoration(
        color: selectedTabColor,
        borderRadius: tabRadius,
        border: m.Border.all(color: outlineColor, width: 1),
      ),
      innerBottomBorder: m.BorderSide(
        color: colors.primary.withValues(alpha: 0.9),
        width: 1.5,
      ),
      fontColor: textColor,
    )
    ..highlightedStatus = TabStatusThemeData(
      decoration: m.BoxDecoration(
        color: hoveredTabColor,
        borderRadius: tabRadius,
        border: m.Border.all(color: outlineColor, width: 1),
      ),
      fontColor: textColor,
    );

  theme.contentArea = ContentAreaThemeData(
    decoration: m.BoxDecoration(color: colors.panel),
    decorationNoTabsArea: m.BoxDecoration(color: colors.panel),
  );
  theme.menu = TabbedViewMenuThemeData(
    textStyle: m.TextStyle(fontSize: 12, color: textColor),
    padding: const EdgeInsets.symmetric(horizontal: 6, vertical: 4),
    menuItemPadding: const EdgeInsets.symmetric(horizontal: 8, vertical: 6),
    dividerColor: borderColor,
    dividerThickness: 1,
    color: colors.panel,
    hoverColor: colors.toolHovered,
    border: m.Border.all(color: borderColor, width: 1),
  );

  return theme;
}
