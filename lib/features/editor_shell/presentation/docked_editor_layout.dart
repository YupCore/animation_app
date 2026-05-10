import 'package:animation_app/features/editor_shell/domain/editor_dock_models.dart';
import 'package:animation_app/features/right_panel/presentation/right_fx_panel.dart';
import 'package:animation_app/features/right_panel/presentation/right_media_panel.dart';
import 'package:animation_app/features/right_panel/presentation/right_sidebar.dart';
import 'package:animation_app/features/timeline/presentation/timeline_panel.dart';
import 'package:animation_app/features/toolbar/presentation/toolbar.dart';
import 'package:animation_app/features/viewport/presentation/viewport_panel.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/theme/icons.dart';
import 'package:animation_app/shared/theme/app_typography.dart';
import 'package:animation_app/shared/ui/app_tooltip.dart';
import 'package:docking/docking.dart';
import 'package:flutter/material.dart' as m;
import 'package:flutter/widgets.dart';
import 'package:flutter_svg/flutter_svg.dart';

const Set<EditorDockPanelId> rightPanelIds = {
  EditorDockPanelId.properties,
  EditorDockPanelId.media,
  EditorDockPanelId.effects,
};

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
          name: '',
          widget: const RightSidebar(),
        )
      : null;
  final media = state.mediaVisible
      ? DockingItem(
          id: EditorDockPanelId.media,
          name: '',
          widget: const RightMediaPanel(),
        )
      : null;
  final effects = state.effectsVisible
      ? DockingItem(
          id: EditorDockPanelId.effects,
          name: '',
          widget: const RightFxPanel(),
        )
      : null;
  final timeline = state.timelineVisible
      ? DockingItem(
          id: EditorDockPanelId.timeline,
          name: 'Timeline',
          widget: const TimelinePanel(),
        )
      : null;

  _bindRightPanelLeading(
    item: properties,
    panelId: EditorDockPanelId.properties,
    title: 'Properties',
    iconBuilder: (size) => m.Icon(m.Icons.settings_input_component, size: size),
  );
  _bindRightPanelLeading(
    item: media,
    panelId: EditorDockPanelId.media,
    title: 'Media',
    iconBuilder: (size) =>
        SvgPicture.asset(CustomIcon.picture, width: size, height: size),
  );
  _bindRightPanelLeading(
    item: effects,
    panelId: EditorDockPanelId.effects,
    title: 'FX',
    iconBuilder: (size) =>
        SvgPicture.asset(CustomIcon.fx, width: size, height: size),
  );

  final rightSide = _buildRightSideTabs(
    properties: properties,
    media: media,
    effects: effects,
  );

  final topRowChildren = <DockingArea>[
    ...[tools, viewport, rightSide].whereType<DockingArea>(),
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

DockingArea? _buildRightSideTabs({
  required DockingItem? properties,
  required DockingItem? media,
  required DockingItem? effects,
}) {
  final rightChildren = <DockingItem>[
    ...[properties, media, effects].whereType<DockingItem>(),
  ];

  if (rightChildren.length >= 2) {
    final tabs = DockingTabs(rightChildren, id: 'right-panel-tabs');
    tabs.selectedIndex = rightChildren.indexWhere(
      (item) => item.id == EditorDockPanelId.properties,
    );
    if (tabs.selectedIndex < 0) {
      tabs.selectedIndex = 0;
    }
    return tabs;
  }
  if (rightChildren.isNotEmpty) {
    return rightChildren.first;
  }
  return null;
}

void _bindRightPanelLeading({
  required DockingItem? item,
  required EditorDockPanelId panelId,
  required String title,
  required Widget Function(double size) iconBuilder,
}) {
  if (item == null) {
    return;
  }
  item.leading = (context, status) {
    final groupedMode = _isGroupedRightPanelTab(item);
    final selected = status == TabStatus.selected;
    return _RightDockTabLeading(
      key: ValueKey('right-dock-leading-${panelId.name}'),
      panelId: panelId,
      title: title,
      selected: selected,
      groupedMode: groupedMode,
      iconBuilder: iconBuilder,
    );
  };
}

bool _isGroupedRightPanelTab(DockingItem item) {
  final parent = item.parent;
  if (parent is! DockingTabs) {
    return false;
  }
  var rightCount = 0;
  parent.forEach((child) {
    if (child.id is EditorDockPanelId &&
        rightPanelIds.contains(child.id as EditorDockPanelId)) {
      rightCount++;
    }
  });
  return rightCount >= 2;
}

List<Area> _buildTopRowAreas(List<DockingArea> children, double scale) {
  final areas = <Area>[];
  for (final child in children) {
    final id = child.id;
    if (id == EditorDockPanelId.tools) {
      areas.add(Area(size: AppDims.toolbarWidth * scale));
    } else if (id == 'right-panel-tabs' ||
        id == EditorDockPanelId.properties ||
        id == EditorDockPanelId.media ||
        id == EditorDockPanelId.effects) {
      areas.add(Area(size: AppDims.rightPanelSidebarWidth * scale));
    } else {
      areas.add(Area());
    }
  }
  return areas;
}

class _RightDockTabLeading extends StatelessWidget {
  const _RightDockTabLeading({
    super.key,
    required this.panelId,
    required this.title,
    required this.selected,
    required this.groupedMode,
    required this.iconBuilder,
  });

  final EditorDockPanelId panelId;
  final String title;
  final bool selected;
  final bool groupedMode;
  final Widget Function(double size) iconBuilder;

  @override
  Widget build(BuildContext context) {
    final labelVisible = !groupedMode || selected;
    final showTooltip = groupedMode && !selected;
    final icon = SizedBox(width: 16, height: 16, child: iconBuilder(16));
    final content = Row(
      mainAxisSize: MainAxisSize.min,
      children: [
        icon,
        AnimatedSize(
          duration: const Duration(milliseconds: 210),
          curve: Curves.easeOutCubic,
          child: labelVisible
              ? Padding(
                  padding: const EdgeInsets.only(left: AppDims.gapSm),
                  child: Text(
                    title,
                    key: ValueKey('right-dock-label-${panelId.name}'),
                    style: context.tabLabelTextStyle.copyWith(fontSize: 11),
                  ),
                )
              : const SizedBox.shrink(),
        ),
      ],
    );

    final wrappedContent = Container(
      key: ValueKey('right-dock-tab-content-${panelId.name}'),
      alignment: Alignment.centerLeft,
      constraints: const BoxConstraints(minHeight: 16),
      child: content,
    );
    if (!showTooltip) {
      return wrappedContent;
    }
    return AppTooltip(
      message: title,
      alignment: Alignment.topCenter,
      anchorAlignment: Alignment.bottomCenter,
      child: wrappedContent,
    );
  }
}
