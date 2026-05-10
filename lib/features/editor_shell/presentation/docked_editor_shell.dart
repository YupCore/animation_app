import 'package:animation_app/features/editor_shell/application/editor_dock_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_dock_models.dart';
import 'package:animation_app/features/right_panel/presentation/right_sidebar.dart';
import 'package:animation_app/features/timeline/presentation/timeline_panel.dart';
import 'package:animation_app/features/toolbar/presentation/toolbar.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/features/viewport/presentation/viewport_panel.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:docking/docking.dart';
import 'package:flutter/material.dart' as m;
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' as shadcn;

class DockedEditorShell extends ConsumerStatefulWidget {
  const DockedEditorShell({super.key, this.scale = 1.0});

  final double scale;

  @override
  ConsumerState<DockedEditorShell> createState() => _DockedEditorShellState();
}

class _DockedEditorShellState extends ConsumerState<DockedEditorShell> {
  late DockingLayout _layout;
  EditorDockState? _lastDockState;
  String? _lastViewportTitle;
  double? _lastScale;
  Size? _lastWindowSize;

  @override
  void initState() {
    super.initState();
    final initialState = ref.read(editorDockControllerProvider);
    final initialViewportTitle = ref.read(
      viewportPanelControllerProvider.select(
        (state) => state.activeComposition.title,
      ),
    );
    _lastDockState = initialState;
    _lastViewportTitle = initialViewportTitle;
    _lastScale = widget.scale;
    _layout = _buildLayout(initialState, initialViewportTitle);
  }

  @override
  Widget build(BuildContext context) {
    final dockState = ref.watch(editorDockControllerProvider);
    final viewportWindowTitle = ref.watch(
      viewportPanelControllerProvider.select(
        (state) => state.activeComposition.title,
      ),
    );
    final windowSize = MediaQuery.sizeOf(context);
    if (_lastDockState != dockState ||
        _lastViewportTitle != viewportWindowTitle ||
        _lastScale != widget.scale ||
        _lastWindowSize != windowSize) {
      _layout = _buildLayout(dockState, viewportWindowTitle);
      _lastDockState = dockState;
      _lastViewportTitle = viewportWindowTitle;
      _lastScale = widget.scale;
      _lastWindowSize = windowSize;
    }

    final colors = shadcn.ColorScheme.of(context);
    return MultiSplitViewTheme(
      data: MultiSplitViewThemeData(
        dividerThickness: AppDims.dividerAreaThickness,
        dividerHandleBuffer: AppDims.dividerInvisibleThickness,
        dividerPainter: DividerPainters.centerLine(
          color: colors.background.withValues(alpha: 0.95),
          highlightedColor: colors.toolHovered,
          thickness: AppDims.dividerThickness,
          highlightedThickness: AppDims.dividerHighlightThickness,
        ),
      ),
      child: TabbedViewTheme(
        data: _buildTabbedTheme(colors),
        child: DockingTheme(
          data: DockingThemeData(
            maximizeIcon: IconProvider.data(m.Icons.open_in_full_rounded),
            restoreIcon: IconProvider.data(m.Icons.close_fullscreen_rounded),
          ),
          child: Docking(layout: _layout, antiAliasingWorkaround: true),
        ),
      ),
    );
  }

  DockingLayout _buildLayout(
    EditorDockState state,
    String viewportWindowTitle,
  ) {
    final tools = state.toolsVisible
        ? DockingItem(
            id: EditorDockPanelId.tools,
            name: 'Tools',
            widget: Toolbar(),
          )
        : null;
    final viewport = state.viewportVisible
        ? DockingItem(
            id: EditorDockPanelId.viewport,
            name: viewportWindowTitle,
            widget: const ViewportPanel(),
          )
        : null;
    final properties = state.propertiesVisible
        ? DockingItem(
            id: EditorDockPanelId.properties,
            name: 'Properties',
            widget: RightSidebar(),
          )
        : null;
    final timeline = state.timelineVisible
        ? DockingItem(
            id: EditorDockPanelId.timeline,
            name: 'Timeline',
            widget: const TimelinePanel(),
          )
        : null;

    final topRowChildren = <DockingArea>[
      ...[tools, viewport, properties].whereType<DockingArea>(),
    ];

    DockingArea? topArea;
    if (topRowChildren.length >= 2) {
      final topRow = DockingRow(topRowChildren, weight: 1);
      topRow.controller.areas = _buildTopRowAreas(topRowChildren);
      topArea = topRow;
    } else if (topRowChildren.isNotEmpty) {
      topArea = topRowChildren.first;
    }

    DockingArea? root;
    if (timeline != null && topArea != null) {
      final rootColumn = DockingColumn([topArea, timeline], weight: 1);
      rootColumn.controller.areas = [
        Area(),
        Area(size: AppDims.timelinePanelHeight * widget.scale),
      ];
      root = rootColumn;
    } else {
      root = topArea ?? timeline;
    }

    return DockingLayout(root: root);
  }

  List<Area> _buildTopRowAreas(List<DockingArea> children) {
    final areas = <Area>[];
    for (final child in children) {
      final id = child.id;
      if (id == EditorDockPanelId.tools) {
        areas.add(Area(size: AppDims.toolbarWidth * widget.scale));
      } else if (id == EditorDockPanelId.properties) {
        areas.add(Area(size: AppDims.rightPanelSidebarWidth * widget.scale));
      } else {
        areas.add(Area());
      }
    }
    return areas;
  }

  TabbedViewThemeData _buildTabbedTheme(shadcn.ColorScheme colors) {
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
}
