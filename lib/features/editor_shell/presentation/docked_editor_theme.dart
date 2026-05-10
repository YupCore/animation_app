import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter/material.dart' as m;
import 'package:flutter/widgets.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' as shadcn;
import 'package:tabbed_view/tabbed_view.dart';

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
  const topTabRadius = m.BorderRadius.only(
    topLeft: Radius.circular(AppDims.radius),
    topRight: Radius.circular(AppDims.radius),
  );

  final theme = TabbedViewThemeData.minimalist(
    brightness: m.Brightness.dark,
    fontSize: 11,
    initialGap: AppDims.gapSm,
    gap: 2,
    tabRadius: AppDims.radius,
  );
  theme
    ..divider = m.BorderSide(color: borderColor, width: 1)
    ..isDividerWithinTabArea = false;
  theme.tabsArea
    ..color = tabBarColor
    ..border = m.BorderSide(color: borderColor, width: 1)
    ..position = TabBarPosition.top
    ..sideTabsLayout = SideTabsLayout.stacked
    ..buttonsAreaDecoration = m.BoxDecoration(color: tabBarColor)
    ..buttonsAreaPadding = const EdgeInsets.symmetric(
      horizontal: AppDims.gapSm,
      vertical: 2,
    )
    ..buttonPadding = const EdgeInsets.all(3)
    ..buttonsGap = 2
    ..buttonsOffset = AppDims.gapSm
    ..buttonIconSize = 13
    ..buttonColor = iconColor
    ..hoveredButtonColor = textColor
    ..disabledButtonColor = iconColor.withValues(alpha: 0.45)
    ..buttonBackground = m.BoxDecoration(
      color: m.Colors.transparent,
      borderRadius: buttonRadius,
    )
    ..hoveredButtonBackground = m.BoxDecoration(
      color: colors.toolHovered,
      borderRadius: buttonRadius,
    );

  theme.tab
    ..closeIcon = IconProvider.data(m.Icons.close_rounded)
    ..textStyle = m.TextStyle(
      fontSize: 11,
      color: textColor,
      fontWeight: m.FontWeight.w500,
    )
    ..padding = const EdgeInsets.fromLTRB(10, 6, 6, 5)
    ..paddingWithoutButton = const EdgeInsets.fromLTRB(10, 6, 10, 5)
    ..buttonsOffset = 2
    ..buttonPadding = const EdgeInsets.all(2)
    ..buttonsGap = 1
    ..buttonIconSize = 12
    ..buttonColor = iconColor
    ..hoveredButtonColor = textColor
    ..disabledButtonColor = iconColor.withValues(alpha: 0.45)
    ..decorationBuilder = ({required tabBarPosition, required styleContext}) {
      final background = switch (styleContext.status) {
        TabStatus.selected => selectedTabColor,
        TabStatus.hovered => hoveredTabColor,
        TabStatus.unselected => inactiveTabColor,
      };
      return TabDecoration(
        color: background,
        borderRadius: topTabRadius,
        border: m.Border.all(color: outlineColor, width: 1),
      );
    }
    ..draggingDecoration = m.BoxDecoration(
      color: selectedTabColor,
      borderRadius: topTabRadius,
      border: m.Border.all(color: outlineColor, width: 1),
    )
    ..buttonBackground = m.BoxDecoration(
      color: m.Colors.transparent,
      borderRadius: buttonRadius,
    )
    ..hoveredButtonBackground = m.BoxDecoration(
      color: colors.toolHovered,
      borderRadius: buttonRadius,
    );
  theme.tab.selectedStatus = TabStatusThemeData(
    fontColor: textColor,
    buttonColor: textColor,
    hoveredButtonBackground: m.BoxDecoration(
      color: colors.toolHovered,
      borderRadius: buttonRadius,
    ),
  );
  theme.tab.hoveredStatus = TabStatusThemeData(fontColor: textColor);

  theme.contentArea = ContentAreaThemeData(color: colors.panel);
  theme.menu = TabbedViewMenuThemeData(
    textStyle: m.TextStyle(fontSize: 12, color: textColor),
    padding: const EdgeInsets.symmetric(horizontal: 6, vertical: 4),
    menuIcon: IconProvider.data(m.Icons.keyboard_arrow_down_rounded),
    style: m.MenuStyle(
      backgroundColor: m.WidgetStatePropertyAll(colors.panel),
      shape: m.WidgetStatePropertyAll(
        m.RoundedRectangleBorder(
          borderRadius: m.BorderRadius.circular(AppDims.radius),
          side: m.BorderSide(color: borderColor, width: 1),
        ),
      ),
    ),
    menuItemStyle: m.ButtonStyle(
      foregroundColor: m.WidgetStatePropertyAll(textColor),
      overlayColor: m.WidgetStatePropertyAll(colors.toolHovered),
      padding: const m.WidgetStatePropertyAll(
        EdgeInsets.symmetric(horizontal: 8, vertical: 6),
      ),
    ),
  );

  return theme;
}
