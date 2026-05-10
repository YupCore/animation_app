import 'package:animation_app/features/editor_shell/application/editor_dock_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_dock_models.dart';
import 'package:animation_app/features/right_panel/presentation/right_sidebar.dart';
import 'package:animation_app/features/timeline/presentation/timeline_panel.dart';
import 'package:animation_app/features/toolbar/presentation/toolbar.dart';
import 'package:animation_app/features/viewport/presentation/viewport_panel.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:docking/docking.dart';
import 'package:flutter/material.dart' as m;
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' as shadcn;

class DockedEditorShell extends ConsumerStatefulWidget {
  const DockedEditorShell({super.key});

  @override
  ConsumerState<DockedEditorShell> createState() => _DockedEditorShellState();
}

class _DockedEditorShellState extends ConsumerState<DockedEditorShell> {
  late DockingLayout _layout;
  EditorDockState? _lastDockState;

  @override
  void initState() {
    super.initState();
    final initialState = ref.read(editorDockControllerProvider);
    _lastDockState = initialState;
    _layout = _buildLayout(initialState);
  }

  @override
  Widget build(BuildContext context) {
    final dockState = ref.watch(editorDockControllerProvider);
    if (_lastDockState != dockState) {
      _layout = _buildLayout(dockState);
      _lastDockState = dockState;
    }
    final colors = shadcn.ColorScheme.of(context);
    return MultiSplitViewTheme(
      data: MultiSplitViewThemeData(
        dividerThickness: 2,
        dividerPainter: DividerPainters.background(
          color: colors.background,
          highlightedColor: colors.toolHovered,
        ),
      ),
      child: TabbedViewTheme(
        data: _buildTabbedTheme(colors),
        child: DockingTheme(
          data: DockingThemeData(
            maximizeIcon: IconProvider.data(m.Icons.crop_square),
            restoreIcon: IconProvider.data(m.Icons.filter_none),
          ),
          child: Docking(layout: _layout),
        ),
      ),
    );
  }

  DockingLayout _buildLayout(EditorDockState state) {
    final tools = state.toolsVisible
        ? DockingItem(
            id: EditorDockPanelId.tools,
            name: 'Tools',
            weight: 0,
            minimalSize: AppDims.toolbarWidth,
            widget: const Toolbar(),
          )
        : null;
    final viewport = state.viewportVisible
        ? DockingItem(
            id: EditorDockPanelId.viewport,
            name: 'Viewport',
            weight: 1,
            widget: const ViewportPanel(),
          )
        : null;
    final properties = state.propertiesVisible
        ? DockingItem(
            id: EditorDockPanelId.properties,
            name: 'Properties',
            weight: 0,
            minimalSize: AppDims.rightPanelSidebarWidth,
            widget: const RightSidebar(),
          )
        : null;
    final timeline = state.timelineVisible
        ? DockingItem(
            id: EditorDockPanelId.timeline,
            name: 'Timeline',
            weight: 0,
            minimalSize: AppDims.timelinePanelHeight,
            widget: const TimelinePanel(),
          )
        : null;

    final topRowChildren = <DockingArea>[
      ...[tools, viewport, properties].whereType<DockingArea>(),
    ];

    DockingArea? topArea;
    if (topRowChildren.length >= 2) {
      topArea = DockingRow(topRowChildren, weight: 1);
    } else if (topRowChildren.isNotEmpty) {
      topArea = topRowChildren.first;
    }

    DockingArea? root;
    if (timeline != null && topArea != null) {
      root = DockingColumn([topArea, timeline], weight: 1);
    } else {
      root = topArea ?? timeline;
    }

    return DockingLayout(root: root);
  }

  TabbedViewThemeData _buildTabbedTheme(shadcn.ColorScheme colors) {
    final borderColor = colors.background.withValues(alpha: 0.9);
    final tabBarColor = colors.topBar;
    final selectedTabColor = colors.panel;
    final textColor = colors.foreground;
    final iconColor = colors.mutedForeground;

    return TabbedViewThemeData(
      tabsArea: TabsAreaThemeData(
        color: tabBarColor,
        border: m.Border(bottom: m.BorderSide(color: borderColor, width: 1)),
        buttonsAreaDecoration: m.BoxDecoration(color: tabBarColor),
        buttonsAreaPadding: const EdgeInsets.symmetric(horizontal: 2),
        buttonPadding: const EdgeInsets.all(4),
        buttonsGap: 2,
        buttonIconSize: 13,
        normalButtonColor: iconColor,
        hoverButtonColor: textColor,
        normalButtonBackground: m.BoxDecoration(
          color: m.Colors.transparent,
          borderRadius: m.BorderRadius.circular(AppDims.radiusSm),
        ),
        hoverButtonBackground: m.BoxDecoration(
          color: colors.toolHovered,
          borderRadius: m.BorderRadius.circular(AppDims.radiusSm),
        ),
      ),
      tab: TabThemeData(
        textStyle: m.TextStyle(
          fontSize: 12,
          color: textColor,
          fontWeight: m.FontWeight.w500,
        ),
        padding: const EdgeInsets.symmetric(horizontal: 8, vertical: 6),
        paddingWithoutButton: const EdgeInsets.symmetric(
          horizontal: 8,
          vertical: 6,
        ),
        margin: const EdgeInsets.symmetric(horizontal: 1, vertical: 1),
        decoration: m.BoxDecoration(
          color: tabBarColor,
          borderRadius: m.BorderRadius.circular(AppDims.radiusSm),
        ),
        selectedStatus: TabStatusThemeData(
          decoration: m.BoxDecoration(
            color: selectedTabColor,
            borderRadius: m.BorderRadius.circular(AppDims.radiusSm),
          ),
          fontColor: textColor,
        ),
        highlightedStatus: TabStatusThemeData(
          decoration: m.BoxDecoration(
            color: colors.toolHovered,
            borderRadius: m.BorderRadius.circular(AppDims.radiusSm),
          ),
          fontColor: textColor,
        ),
        normalButtonColor: iconColor,
        hoverButtonColor: textColor,
        buttonPadding: const EdgeInsets.all(2),
        buttonsGap: 2,
        buttonIconSize: 13,
        normalButtonBackground: m.BoxDecoration(
          color: m.Colors.transparent,
          borderRadius: m.BorderRadius.circular(AppDims.radiusSm),
        ),
        hoverButtonBackground: m.BoxDecoration(
          color: colors.toolHovered,
          borderRadius: m.BorderRadius.circular(AppDims.radiusSm),
        ),
      ),
      contentArea: ContentAreaThemeData(
        decoration: m.BoxDecoration(color: colors.panel),
        decorationNoTabsArea: m.BoxDecoration(color: colors.panel),
      ),
      menu: TabbedViewMenuThemeData(
        textStyle: m.TextStyle(fontSize: 12, color: textColor),
        padding: const EdgeInsets.symmetric(horizontal: 6, vertical: 4),
        menuItemPadding: const EdgeInsets.symmetric(horizontal: 8, vertical: 6),
        dividerColor: borderColor,
        color: colors.panel,
        hoverColor: colors.toolHovered,
        border: m.Border.all(color: borderColor, width: 1),
      ),
    );
  }
}
