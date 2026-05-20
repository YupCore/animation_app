import 'dart:math' as math;

import 'package:docking/src/docking_buttons_builder.dart';
import 'package:docking/src/drag_over_position.dart';
import 'package:docking/src/internal/widgets/draggable_config_mixin.dart';
import 'package:docking/src/internal/widgets/drop/content_wrapper.dart';
import 'package:docking/src/internal/widgets/drop/drop_feedback_widget.dart';
import 'package:docking/src/layout/docking_layout.dart';
import 'package:docking/src/layout/drop_position.dart';
import 'package:docking/src/on_item_close.dart';
import 'package:docking/src/on_item_selection.dart';
import 'package:docking/src/theme/docking_theme.dart';
import 'package:docking/src/theme/docking_theme_data.dart';
import 'package:flutter/material.dart';
import 'package:flutter/scheduler.dart';
import 'package:tabbed_view/tabbed_view.dart';

/// Represents a widget for [DockingTabs].
class DockingTabsWidget extends StatefulWidget {
  DockingTabsWidget(
      {Key? key,
      required this.layout,
      required this.dragOverPosition,
      required this.dockingTabs,
      this.onItemSelection,
      this.onItemClose,
      this.itemCloseInterceptor,
      this.dockingButtonsBuilder,
      required this.maximizableTab,
      required this.maximizableTabsArea,
      required this.draggable})
      : super(key: key);

  final DockingLayout layout;
  final DockingTabs dockingTabs;
  final OnItemSelection? onItemSelection;
  final OnItemClose? onItemClose;
  final ItemCloseInterceptor? itemCloseInterceptor;
  final DockingButtonsBuilder? dockingButtonsBuilder;
  final bool maximizableTab;
  final bool maximizableTabsArea;
  final DragOverPosition dragOverPosition;
  final bool draggable;

  @override
  State<StatefulWidget> createState() => DockingTabsWidgetState();
}

class DockingTabsWidgetState extends State<DockingTabsWidget>
    with DraggableConfigMixin {
  DropPosition? _activeDropPosition;

  @override
  Widget build(BuildContext context) {
    List<TabData> tabs = [];
    widget.dockingTabs.forEach((child) {
      Widget content = child.widget;
      if (child.globalKey != null) {
        content = KeyedSubtree(child: content, key: child.globalKey);
      }
      List<TabButton>? buttons;
      if (child.buttons != null && child.buttons!.isNotEmpty) {
        buttons = [];
        buttons.addAll(child.buttons!);
      }
      final bool maximizable = child.maximizable != null
          ? child.maximizable!
          : widget.maximizableTab;
      if (maximizable) {
        if (buttons == null) {
          buttons = [];
        }
        DockingThemeData data = DockingTheme.of(context);
        if (widget.layout.maximizedArea != null &&
            widget.layout.maximizedArea == child) {
          buttons.add(TabButton.icon(data.restoreIcon,
              onPressed: () => widget.layout.restore()));
        } else {
          buttons.add(TabButton.icon(data.maximizeIcon,
              onPressed: () => widget.layout.maximizeDockingItem(child)));
        }
      }
      tabs.add(TabData(
          id: child.id ?? child,
          value: child,
          text: child.name != null ? child.name! : '',
          view: content,
          closable: child.closable,
          keepAlive: child.globalKey != null,
          leading: child.leading,
          buttonsBuilder: buttons != null ? (_) => buttons! : null,
          draggable: widget.draggable));
    });
    TabbedViewController controller = TabbedViewController(
      tabs,
      onTabSelected: (selection) {
        if (selection != null) {
          widget.dockingTabs.selectedIndex = selection.index;
          widget.onItemSelection?.call(widget.dockingTabs.childAt(
            selection.index,
          ));
        }
      },
      onTabRemoved: _onTabClose,
    );
    controller.selectedIndex =
        math.min(widget.dockingTabs.selectedIndex, tabs.length - 1);

    Widget tabbedView = TabbedView(
        controller: controller,
        tabsAreaButtonsBuilder: _tabsAreaButtonsBuilder,
        tabRemoveInterceptor: _tabCloseInterceptor,
        onDraggableBuild: widget.draggable
            ? (int tabIndex, TabData tabData) {
                return buildDraggableConfig(
                    dockingDrag: widget.dragOverPosition, tabData: tabData);
              }
            : null,
        viewBuilder: (context, tabData) => TabsContentWrapper(
            listener: _updateActiveDropPosition,
            layout: widget.layout,
            dropAnchorsEnabled:
                widget.draggable && widget.dragOverPosition.enable,
            dockingTabs: widget.dockingTabs,
            child: tabData.view!),
        onBeforeDropAccept: widget.draggable ? _onBeforeDropAccept : null);
    if (widget.draggable && widget.dragOverPosition.enable) {
      return DropFeedbackWidget(
          dropPosition: _activeDropPosition, child: tabbedView);
    }
    return tabbedView;
  }

  void _updateActiveDropPosition(DropPosition? dropPosition) {
    if (_activeDropPosition != dropPosition) {
      SchedulerBinding.instance.addPostFrameCallback((_) {
        if (mounted) {
          setState(() {
            _activeDropPosition = dropPosition;
          });
        }
      });
    }
  }

  bool _onBeforeDropAccept(DraggableTabData source, int newIndex) {
    final dockingItem = source.tab.value as DockingItem;
    widget.layout.moveItem(
        draggedItem: dockingItem,
        targetArea: widget.dockingTabs,
        dropIndex: newIndex);
    return false;
  }

  List<TabButton> _tabsAreaButtonsBuilder(BuildContext context, int tabsCount) {
    List<TabButton> buttons = [];
    if (widget.dockingButtonsBuilder != null) {
      buttons.addAll(
          widget.dockingButtonsBuilder!(context, widget.dockingTabs, null));
    }
    final bool maximizable = widget.dockingTabs.maximizable != null
        ? widget.dockingTabs.maximizable!
        : widget.maximizableTabsArea;
    if (maximizable) {
      DockingThemeData data = DockingTheme.of(context);
      if (widget.layout.maximizedArea != null &&
          widget.layout.maximizedArea == widget.dockingTabs) {
        buttons.add(TabButton.icon(data.restoreIcon,
            onPressed: () => widget.layout.restore()));
      } else {
        buttons.add(TabButton.icon(data.maximizeIcon,
            onPressed: () =>
                widget.layout.maximizeDockingTabs(widget.dockingTabs)));
      }
    }
    return buttons;
  }

  bool _tabCloseInterceptor(
      BuildContext context, int tabIndex, TabData tabData) {
    if (widget.itemCloseInterceptor != null) {
      return widget.itemCloseInterceptor!(widget.dockingTabs.childAt(tabIndex));
    }
    return true;
  }

  void _onTabClose(TabData tabData) {
    final dockingItem = tabData.value as DockingItem;
    widget.layout.removeItem(item: dockingItem);
    if (widget.onItemClose != null) {
      widget.onItemClose!(dockingItem);
    }
  }
}
