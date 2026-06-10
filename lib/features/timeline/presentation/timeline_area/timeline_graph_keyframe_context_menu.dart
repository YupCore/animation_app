import 'dart:async';

import 'package:animation_app/features/timeline/application/timeline_graph_controller.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/application/timeline_selection_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_graph_edit.dart';
import 'package:animation_app/features/timeline/domain/timeline_graph_state.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_graph_interp_icons.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' hide IconButton;

/// Wraps the graph editor canvas with a right-click context menu that mirrors
/// After Effects' keyframe menu: edit value, go to time, hold toggle,
/// interpolation submenu, keyframe assistant, copy/paste/delete, and
/// select-by-direction submenu.
class TimelineGraphKeyframeContextMenu extends ConsumerWidget {
  const TimelineGraphKeyframeContextMenu({
    required this.child,
    this.enabled = true,
    super.key,
  });

  final Widget child;
  final bool enabled;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    if (!enabled) {
      return child;
    }
    return ContextMenu(items: _buildItems(ref), child: child);
  }

  static List<MenuItem> _buildItems(WidgetRef ref) {
    void applyPreset(TimelineGraphPreset preset) {
      unawaited(
        ref
            .read(timelineGraphControllerProvider.notifier)
            .applyGraphPreset(preset),
      );
    }

    return [
      MenuButton(
        leading: const Icon(Icons.edit),
        enabled: false,
        child: const Text('Edit Value...'),
      ),
      MenuButton(
        leading: const Icon(Icons.center_focus_strong),
        onPressed: (_) {
          final selected = ref
              .read(timelineSelectionControllerProvider)
              .selectedKeyframes;
          if (selected.isEmpty) {
            return;
          }
          final ordered = selected.toList()
            ..sort((a, b) => a.timeUnits.compareTo(b.timeUnits));
          final first = ordered.first;
          unawaited(
            ref
                .read(timelinePanelControllerProvider.notifier)
                .setActiveFrame(first.frameIndex),
          );
        },
        child: const Text('Go To Keyframe Time'),
      ),
      const MenuDivider(),
      MenuButton(
        leading: const Icon(Icons.label_outline),
        enabled: false,
        child: const Text('Label'),
      ),
      MenuButton(
        leading: const Icon(Icons.palette_outlined),
        enabled: false,
        child: const Text('Select Keyframe Label Group'),
      ),
      const MenuDivider(),
      MenuButton(
        leading: const Icon(Icons.select_all),
        onPressed: (_) => _selectEqualKeyframes(ref),
        child: const Text('Select Equal Keyframes'),
      ),
      MenuButton(
        leading: const Icon(Icons.skip_previous),
        onPressed: (_) => _selectPreviousFollowing(ref, previous: true),
        child: const Text('Select Previous Keyframes'),
      ),
      MenuButton(
        leading: const Icon(Icons.skip_next),
        onPressed: (_) => _selectPreviousFollowing(ref, previous: false),
        child: const Text('Select Following Keyframes'),
      ),
      const MenuDivider(),
      MenuButton(
        leading: const Icon(TimelineGraphInterpIcons.holdIcon),
        onPressed: (_) => applyPreset(TimelineGraphPreset.hold),
        child: const Text('Toggle Hold Keyframe'),
      ),
      MenuButton(
        leading: const Icon(Icons.tune),
        subMenu: [
          MenuButton(
            leading: const Icon(TimelineGraphInterpIcons.holdIcon),
            onPressed: (_) => applyPreset(TimelineGraphPreset.hold),
            child: const Text('Hold'),
          ),
          MenuButton(
            leading: const Icon(TimelineGraphInterpIcons.linearIcon),
            onPressed: (_) => applyPreset(TimelineGraphPreset.linear),
            child: const Text('Linear'),
          ),
          MenuButton(
            leading: const Icon(TimelineGraphInterpIcons.autoIcon),
            onPressed: (_) => applyPreset(TimelineGraphPreset.autoBezier),
            child: const Text('Auto Bezier'),
          ),
          MenuButton(
            leading: const Icon(TimelineGraphInterpIcons.continuousIcon),
            onPressed: (_) => applyPreset(TimelineGraphPreset.continuousBezier),
            child: const Text('Continuous Bezier'),
          ),
          MenuButton(
            leading: const Icon(TimelineGraphInterpIcons.easyIcon),
            onPressed: (_) => applyPreset(TimelineGraphPreset.easeInOut),
            child: const Text('Easy Ease'),
          ),
          const MenuDivider(),
          MenuButton(
            leading: const Icon(TimelineGraphInterpIcons.manualIcon),
            enabled: false,
            child: const Text('Open Tangent Editor'),
          ),
        ],
        child: const Text('Keyframe Interpolation'),
      ),
      MenuButton(
        leading: const Icon(Icons.av_timer_outlined),
        enabled: false,
        child: const Text('Rove Across Time'),
      ),
      MenuButton(
        leading: const Icon(Icons.speed),
        enabled: false,
        child: const Text('Keyframe Velocity...'),
      ),
      MenuButton(
        leading: const Icon(Icons.auto_awesome),
        subMenu: [
          MenuButton(
            leading: const Icon(TimelineGraphInterpIcons.easyIcon),
            onPressed: (_) => applyPreset(TimelineGraphPreset.easeInOut),
            child: const Text('Apply Easy Ease'),
          ),
          MenuButton(
            leading: const Icon(TimelineGraphInterpIcons.autoIcon),
            onPressed: (_) => applyPreset(TimelineGraphPreset.autoBezier),
            child: const Text('Convert to Auto Bezier'),
          ),
          MenuButton(
            leading: const Icon(TimelineGraphInterpIcons.linearIcon),
            onPressed: (_) => applyPreset(TimelineGraphPreset.linear),
            child: const Text('Convert to Linear'),
          ),
          MenuButton(
            leading: const Icon(TimelineGraphInterpIcons.holdIcon),
            onPressed: (_) => applyPreset(TimelineGraphPreset.hold),
            child: const Text('Convert to Hold'),
          ),
        ],
        child: const Text('Keyframe Assistant'),
      ),
      const MenuDivider(),
      MenuButton(
        leading: const Icon(Icons.content_copy),
        onPressed: (_) => unawaited(
          ref
              .read(timelineGraphControllerProvider.notifier)
              .copySelectedKeyframesToClipboard(),
        ),
        child: const Text('Copy'),
      ),
      MenuButton(
        leading: const Icon(Icons.content_paste),
        onPressed: (_) {
          final clipboard = ref
              .read(timelineSelectionControllerProvider)
              .keyframeClipboard;
          if (clipboard.isEmpty) {
            return;
          }
          final playhead = ref
              .read(timelinePanelControllerProvider)
              .activeFrame;
          unawaited(
            ref
                .read(timelineGraphControllerProvider.notifier)
                .applyGraphEdit(
                  TimelineGraphEditTransaction(
                    selection: ref.read(timelineSelectionControllerProvider),
                    operation: TimelineGraphPasteOperation(
                      clipboard: clipboard,
                      anchorFrame: playhead,
                      label: 'Paste Keyframes',
                    ),
                  ),
                ),
          );
        },
        child: const Text('Paste'),
      ),
      MenuButton(
        leading: const Icon(Icons.delete_outline),
        onPressed: (_) => unawaited(
          ref
              .read(timelineGraphControllerProvider.notifier)
              .applyGraphEdit(
                TimelineGraphEditTransaction(
                  selection: ref.read(timelineSelectionControllerProvider),
                  operation: const TimelineGraphDeleteOperation(),
                ),
              ),
        ),
        child: const Text('Delete'),
      ),
    ];
  }

  static void _selectEqualKeyframes(WidgetRef ref) {
    final selected = ref
        .read(timelineSelectionControllerProvider)
        .selectedKeyframes;
    if (selected.isEmpty) {
      return;
    }
    final ordered = selected.toList()
      ..sort((a, b) => a.timeUnits.compareTo(b.timeUnits));
    final pivot = ordered.first;
    final group = {
      for (final k in selected)
        if (k.layerId == pivot.layerId &&
            k.propertyId == pivot.propertyId &&
            k.timeUnits == pivot.timeUnits)
          k,
    };
    if (group.isEmpty) {
      return;
    }
    ref
        .read(timelineSelectionControllerProvider.notifier)
        .replaceSelectedKeyframes(group);
  }

  static void _selectPreviousFollowing(
    WidgetRef ref, {
    required bool previous,
  }) {
    final selected = ref
        .read(timelineSelectionControllerProvider)
        .selectedKeyframes;
    if (selected.isEmpty) {
      return;
    }
    final ordered = selected.toList()
      ..sort((a, b) => a.timeUnits.compareTo(b.timeUnits));
    final pivot = previous ? ordered.first : ordered.last;
    final group = {
      for (final k in selected)
        if (k.layerId == pivot.layerId &&
            k.propertyId == pivot.propertyId &&
            (previous
                ? k.timeUnits <= pivot.timeUnits
                : k.timeUnits >= pivot.timeUnits))
          k,
    };
    if (group.isEmpty) {
      return;
    }
    ref
        .read(timelineSelectionControllerProvider.notifier)
        .replaceSelectedKeyframes(group);
  }
}
