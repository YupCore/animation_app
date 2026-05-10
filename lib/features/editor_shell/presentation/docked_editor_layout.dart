import 'package:animation_app/features/editor_shell/domain/editor_dock_models.dart';
import 'package:animation_app/features/right_panel/presentation/right_sidebar.dart';
import 'package:animation_app/features/timeline/presentation/timeline_panel.dart';
import 'package:animation_app/features/toolbar/presentation/toolbar.dart';
import 'package:animation_app/features/viewport/presentation/viewport_panel.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:docking/docking.dart';

DockingLayout buildDockingLayout(
  EditorDockState state,
  String viewportWindowTitle,
  double scale,
) {
  final tools = state.toolsVisible
      ? DockingItem(
          id: EditorDockPanelId.tools,
          name: 'Tools',
          widget: const Toolbar(),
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
          widget: const RightSidebar(),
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
    topRow.controller.areas = _buildTopRowAreas(topRowChildren, scale);
    topArea = topRow;
  } else if (topRowChildren.isNotEmpty) {
    topArea = topRowChildren.first;
  }

  DockingArea? root;
  if (timeline != null && topArea != null) {
    final rootColumn = DockingColumn([topArea, timeline], weight: 1);
    rootColumn.controller.areas = [
      Area(),
      Area(size: AppDims.timelinePanelHeight * scale),
    ];
    root = rootColumn;
  } else {
    root = topArea ?? timeline;
  }

  return DockingLayout(root: root);
}

List<Area> _buildTopRowAreas(List<DockingArea> children, double scale) {
  final areas = <Area>[];
  for (final child in children) {
    final id = child.id;
    if (id == EditorDockPanelId.tools) {
      areas.add(Area(size: AppDims.toolbarWidth * scale));
    } else if (id == EditorDockPanelId.properties) {
      areas.add(Area(size: AppDims.rightPanelSidebarWidth * scale));
    } else {
      areas.add(Area());
    }
  }
  return areas;
}
