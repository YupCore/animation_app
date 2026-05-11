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
import 'package:shadcn_flutter/shadcn_flutter.dart' show ColorScheme;

const Set<EditorDockPanelId> rightPanelIds = {
  EditorDockPanelId.properties,
  EditorDockPanelId.media,
  EditorDockPanelId.effects,
};

DockingLayout buildDockingLayout(
  EditorDockState state,
  String viewportWindowTitle,
) {
  final tools = state.toolsVisible
      ? DockingItem(
          id: EditorDockPanelId.tools,
          name: '',
          widget: const Toolbar(),
          size: AppDims.toolbarWidth,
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
          size: AppDims.rightPanelSidebarWidth,
        )
      : null;
  final media = state.mediaVisible
      ? DockingItem(
          id: EditorDockPanelId.media,
          name: '',
          widget: const RightMediaPanel(),
          size: AppDims.rightPanelSidebarWidth,
        )
      : null;
  final effects = state.effectsVisible
      ? DockingItem(
          id: EditorDockPanelId.effects,
          name: '',
          widget: const RightFxPanel(),
          size: AppDims.rightPanelSidebarWidth,
        )
      : null;
  final timeline = state.timelineVisible
      ? DockingItem(
          id: EditorDockPanelId.timeline,
          name: '',
          widget: const TimelinePanel(),
          size: AppDims.timelinePanelHeight,
        )
      : null;

  _bindDockTabLeading(
    item: tools,
    panelId: EditorDockPanelId.tools,
    title: _dockPanelTitle(EditorDockPanelId.tools),
    iconBuilder: (size) => m.Icon(m.Icons.handyman_rounded, size: size),
  );
  _bindCompositionTabLeading(item: viewport);
  _bindDockTabLeading(
    item: timeline,
    panelId: EditorDockPanelId.timeline,
    title: _dockPanelTitle(EditorDockPanelId.timeline),
    iconBuilder: (size) => m.Icon(m.Icons.view_timeline_rounded, size: size),
  );
  _bindDockTabLeading(
    item: properties,
    panelId: EditorDockPanelId.properties,
    title: _dockPanelTitle(EditorDockPanelId.properties),
    iconBuilder: (size) =>
        m.Icon(m.Icons.settings_input_component_rounded, size: size),
  );
  _bindDockTabLeading(
    item: media,
    panelId: EditorDockPanelId.media,
    title: _dockPanelTitle(EditorDockPanelId.media),
    iconBuilder: (size) =>
        SvgPicture.asset(CustomIcon.picture, width: size, height: size),
  );
  _bindDockTabLeading(
    item: effects,
    panelId: EditorDockPanelId.effects,
    title: _dockPanelTitle(EditorDockPanelId.effects),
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

DockingArea? _buildRightSideTabs({
  required DockingItem? properties,
  required DockingItem? media,
  required DockingItem? effects,
}) {
  final rightChildren = <DockingItem>[
    ...[properties, media, effects].whereType<DockingItem>(),
  ];

  if (rightChildren.length >= 2) {
    final tabs = DockingTabs(
      rightChildren,
      id: 'right-panel-tabs',
      size: AppDims.rightPanelSidebarWidth,
    );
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

void _bindDockTabLeading({
  required DockingItem? item,
  required EditorDockPanelId panelId,
  required String title,
  required Widget Function(double size) iconBuilder,
}) {
  if (item == null) {
    return;
  }
  item.leading = (context, status) {
    final multiTabMode = _isInMultiTabGroup(item);
    final selected = status == TabStatus.selected;
    return _DockTabLeading(
      key: ValueKey('dock-leading-${panelId.name}'),
      panelId: panelId,
      title: title,
      selected: selected,
      multiTabMode: multiTabMode,
      iconBuilder: iconBuilder,
    );
  };
}

void _bindCompositionTabLeading({required DockingItem? item}) {
  if (item == null) {
    return;
  }
  item.leading = (context, status) => const _CompositionTabLeading();
}

String _dockPanelTitle(EditorDockPanelId panelId) {
  switch (panelId) {
    case EditorDockPanelId.tools:
      return 'Tools';
    case EditorDockPanelId.viewport:
      return '';
    case EditorDockPanelId.timeline:
      return 'Timeline';
    case EditorDockPanelId.properties:
      return 'Properties';
    case EditorDockPanelId.media:
      return 'Media';
    case EditorDockPanelId.effects:
      return 'Effects';
  }
}

bool _isInMultiTabGroup(DockingItem item) {
  final parent = item.parent;
  if (parent is! DockingTabs) {
    return false;
  }
  return parent.childrenCount > 1;
}

class _DockTabLeading extends StatelessWidget {
  const _DockTabLeading({
    super.key,
    required this.panelId,
    required this.title,
    required this.selected,
    required this.multiTabMode,
    required this.iconBuilder,
  });

  final EditorDockPanelId panelId;
  final String title;
  final bool selected;
  final bool multiTabMode;
  final Widget Function(double size) iconBuilder;

  @override
  Widget build(BuildContext context) {
    final labelVisible = !multiTabMode || selected;
    final showTooltip = multiTabMode && !selected;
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
                    key: _dockTabLabelKey(panelId),
                    style: context.tabLabelTextStyle.copyWith(fontSize: 11),
                  ),
                )
              : const SizedBox.shrink(),
        ),
      ],
    );

    final wrappedContent = Container(
      key: _dockTabContentKey(panelId),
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

class _CompositionTabLeading extends StatelessWidget {
  const _CompositionTabLeading();

  @override
  Widget build(BuildContext context) {
    return Container(
      key: const ValueKey('dock-composition-color-chip'),
      width: 12,
      height: 12,
      margin: const EdgeInsets.only(right: AppDims.gapSm),
      decoration: BoxDecoration(
        color: const Color(0xff73a7ff),
        border: Border.all(
          color: ColorScheme.of(context).foreground.withValues(alpha: 0.65),
        ),
      ),
    );
  }
}

Key _dockTabLabelKey(EditorDockPanelId panelId) {
  if (rightPanelIds.contains(panelId)) {
    return ValueKey('right-dock-label-${panelId.name}');
  }
  return ValueKey('dock-label-${panelId.name}');
}

Key _dockTabContentKey(EditorDockPanelId panelId) {
  if (rightPanelIds.contains(panelId)) {
    return ValueKey('right-dock-tab-content-${panelId.name}');
  }
  return ValueKey('dock-tab-content-${panelId.name}');
}
