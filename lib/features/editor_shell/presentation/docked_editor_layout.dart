import 'package:animation_app/features/editor_shell/application/active_editor_window_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_dock_models.dart';
import 'package:animation_app/features/editor_shell/presentation/active_editor_window_frame.dart';
import 'package:animation_app/features/right_panel/presentation/right_fx_panel.dart';
import 'package:animation_app/features/right_panel/presentation/right_media_panel.dart';
import 'package:animation_app/features/right_panel/presentation/right_sidebar.dart';
import 'package:animation_app/features/timeline/presentation/timeline_panel.dart';
import 'package:animation_app/features/toolbar/presentation/toolbar.dart';
import 'package:animation_app/features/viewport/domain/viewport_panel_state.dart';
import 'package:animation_app/features/viewport/presentation/viewport_panel.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/theme/icons.dart';
import 'package:animation_app/shared/theme/app_typography.dart';
import 'package:animation_app/shared/ui/app_tooltip.dart';
import 'package:docking/docking.dart';
import 'package:flutter/material.dart' as m;
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_svg/flutter_svg.dart';

typedef _DockPanelWidgetBuilder = Widget Function();
typedef _DockPanelTitleBuilder = String Function(String viewportWindowTitle);
typedef _DockPanelIconBuilder = Widget Function(double size);

class _DockPanelMeta {
  const _DockPanelMeta({
    required this.id,
    required this.title,
    required this.windowTitleBuilder,
    required this.widgetBuilder,
    this.defaultSize,
    this.iconBuilder,
    this.groupWithRightTabs = false,
  });

  final EditorDockPanelId id;
  final String title;
  final _DockPanelTitleBuilder windowTitleBuilder;
  final _DockPanelWidgetBuilder widgetBuilder;
  final double? defaultSize;
  final _DockPanelIconBuilder? iconBuilder;
  final bool groupWithRightTabs;
}

final List<_DockPanelMeta> _dockPanels = [
  _DockPanelMeta(
    id: EditorDockPanelId.tools,
    title: 'Tools',
    windowTitleBuilder: _emptyWindowTitle,
    widgetBuilder: _buildToolsPanel,
    defaultSize: AppDims.toolbarWidth,
    iconBuilder: _toolsTabIcon,
  ),
  _DockPanelMeta(
    id: EditorDockPanelId.timeline,
    title: 'Timeline',
    windowTitleBuilder: _emptyWindowTitle,
    widgetBuilder: _buildTimelinePanel,
    defaultSize: AppDims.timelinePanelHeight,
    iconBuilder: _timelineTabIcon,
  ),
  _DockPanelMeta(
    id: EditorDockPanelId.properties,
    title: 'Properties',
    windowTitleBuilder: _emptyWindowTitle,
    widgetBuilder: _buildPropertiesPanel,
    defaultSize: AppDims.rightPanelSidebarWidth,
    iconBuilder: _propertiesTabIcon,
    groupWithRightTabs: true,
  ),
  _DockPanelMeta(
    id: EditorDockPanelId.media,
    title: 'Media',
    windowTitleBuilder: _emptyWindowTitle,
    widgetBuilder: _buildMediaPanel,
    defaultSize: AppDims.rightPanelSidebarWidth,
    iconBuilder: _mediaTabIcon,
    groupWithRightTabs: true,
  ),
  _DockPanelMeta(
    id: EditorDockPanelId.effects,
    title: 'Effects',
    windowTitleBuilder: _emptyWindowTitle,
    widgetBuilder: _buildEffectsPanel,
    defaultSize: AppDims.rightPanelSidebarWidth,
    iconBuilder: _effectsTabIcon,
    groupWithRightTabs: true,
  ),
];

final Map<EditorDockPanelId, _DockPanelMeta> _dockPanelById = {
  for (final panel in _dockPanels) panel.id: panel,
};

DockingLayout buildDockingLayout(
  EditorDockState state,
  ViewportPanelState viewportState,
) {
  final itemsById = <EditorDockPanelId, DockingItem>{};
  for (final panel in _dockPanels) {
    if (!state.visible(panel.id)) {
      continue;
    }
    itemsById[panel.id] = DockingItem(
      id: panel.id,
      name: panel.windowTitleBuilder(''),
      widget: RepaintBoundary(
        child: ActiveEditorWindowFrame(
          panelId: panel.id,
          child: panel.widgetBuilder(),
        ),
      ),
      size: panel.defaultSize,
    );
  }
  _bindTabLeading(itemsById: itemsById);

  final tools = itemsById[EditorDockPanelId.tools];
  final viewport = state.viewportVisible
      ? _buildViewportDockArea(viewportState)
      : null;
  final timeline = itemsById[EditorDockPanelId.timeline];
  final rightSide = _buildRightSideTabs(itemsById: itemsById);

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

DockingArea _buildViewportDockArea(ViewportPanelState viewportState) {
  return DockingItem(
    id: 'viewport-active-composition',
    name: viewportState.activeCompositionTitle,
    widget: const RepaintBoundary(
      child: ActiveEditorWindowFrame(
        panelId: EditorDockPanelId.viewport,
        child: ViewportPanel(),
      ),
    ),
    keepAlive: true,
  );
}

void _bindTabLeading({required Map<EditorDockPanelId, DockingItem> itemsById}) {
  for (final panel in _dockPanels) {
    final item = itemsById[panel.id];
    if (item == null) {
      continue;
    }
    final iconBuilder = panel.iconBuilder;
    if (iconBuilder == null) {
      continue;
    }
    _bindDockTabLeading(
      item: item,
      panelId: panel.id,
      title: panel.title,
      iconBuilder: iconBuilder,
    );
  }
}

DockingArea? _buildRightSideTabs({
  required Map<EditorDockPanelId, DockingItem> itemsById,
}) {
  final rightChildren = <DockingItem>[];
  for (final panel in _dockPanels.where((panel) => panel.groupWithRightTabs)) {
    final item = itemsById[panel.id];
    if (item != null) {
      rightChildren.add(item);
    }
  }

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

bool _isInMultiTabGroup(DockingItem item) {
  final parent = item.parent;
  if (parent is! DockingTabs) {
    return false;
  }
  return parent.childrenCount > 1;
}

class _DockTabLeading extends ConsumerStatefulWidget {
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
  ConsumerState<_DockTabLeading> createState() => _DockTabLeadingState();
}

class _DockTabLeadingState extends ConsumerState<_DockTabLeading> {
  late final FocusNode _focusNode;

  @override
  void initState() {
    super.initState();
    _focusNode = FocusNode(debugLabel: 'dock-tab-${widget.panelId.name}');
  }

  @override
  void dispose() {
    _focusNode.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final labelVisible = !widget.multiTabMode || widget.selected;
    final showTooltip = widget.multiTabMode && !widget.selected;
    final icon = SizedBox(width: 16, height: 16, child: widget.iconBuilder(16));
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
                    widget.title,
                    key: _dockTabLabelKey(widget.panelId),
                    style: context.tabLabelTextStyle.copyWith(fontSize: 11),
                  ),
                )
              : const SizedBox.shrink(),
        ),
      ],
    );

    final wrappedContent = Focus(
      focusNode: _focusNode,
      child: Listener(
        behavior: HitTestBehavior.translucent,
        onPointerDown: (_) {
          ref
              .read(activeEditorWindowControllerProvider.notifier)
              .activate(widget.panelId);
          _focusNode.requestFocus();
        },
        child: Container(
          key: _dockTabContentKey(widget.panelId),
          alignment: Alignment.centerLeft,
          constraints: const BoxConstraints(minHeight: 16),
          child: content,
        ),
      ),
    );
    if (!showTooltip) {
      return wrappedContent;
    }
    return AppTooltip(
      message: widget.title,
      alignment: Alignment.topCenter,
      anchorAlignment: Alignment.bottomCenter,
      child: wrappedContent,
    );
  }
}

Key _dockTabLabelKey(EditorDockPanelId panelId) {
  if (_isRightDockPanel(panelId)) {
    return ValueKey('right-dock-label-${panelId.name}');
  }
  return ValueKey('dock-label-${panelId.name}');
}

Key _dockTabContentKey(EditorDockPanelId panelId) {
  if (_isRightDockPanel(panelId)) {
    return ValueKey('right-dock-tab-content-${panelId.name}');
  }
  return ValueKey('dock-tab-content-${panelId.name}');
}

bool _isRightDockPanel(EditorDockPanelId panelId) =>
    _dockPanelById[panelId]?.groupWithRightTabs ?? false;

String _emptyWindowTitle(String viewportWindowTitle) => '';

Widget _buildToolsPanel() => const Toolbar();
Widget _buildTimelinePanel() => const TimelinePanel();
Widget _buildPropertiesPanel() => const RightSidebar();
Widget _buildMediaPanel() => const RightMediaPanel();
Widget _buildEffectsPanel() => const RightFxPanel();

Widget _toolsTabIcon(double size) =>
    m.Icon(m.Icons.handyman_rounded, size: size);
Widget _timelineTabIcon(double size) =>
    m.Icon(m.Icons.view_timeline_rounded, size: size);
Widget _propertiesTabIcon(double size) =>
    m.Icon(m.Icons.settings_input_component_rounded, size: size);
Widget _mediaTabIcon(double size) =>
    SvgPicture.asset(CustomIcon.picture, width: size, height: size);
Widget _effectsTabIcon(double size) =>
    SvgPicture.asset(CustomIcon.fx, width: size, height: size);
