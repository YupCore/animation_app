import 'package:docking/src/drag_over_position.dart';
import 'package:flutter/material.dart';
import 'package:meta/meta.dart';
import 'package:tabbed_view/tabbed_view.dart';

/// Represents a draggable widget mixin.
@internal
mixin DraggableConfigMixin {
  DraggableConfig buildDraggableConfig(
      {required DragOverPosition dockingDrag, required TabData tabData}) {
    return DraggableConfig(
        dragAnchorStrategy: (Draggable<Object> draggable, BuildContext context,
                Offset position) =>
            Offset(20, 20),
        onDragStarted: () {
          dockingDrag.enable = true;
        },
        onDragCompleted: () {
          dockingDrag.enable = false;
        },
        onDraggableCanceled: (_, __) {
          dockingDrag.enable = false;
        },
        onDragEnd: (_) {
          dockingDrag.enable = false;
        });
  }
}
