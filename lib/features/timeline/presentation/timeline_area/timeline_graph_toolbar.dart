import 'dart:async';

import 'package:animation_app/features/timeline/application/timeline_graph_controller.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/application/timeline_selection_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_graph_edit.dart';
import 'package:animation_app/features/timeline/domain/timeline_graph_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_command_controls.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_command_popovers.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_graph_interp_icons.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_graph_viewport_controller.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/app_tooltip.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' hide IconButton;

part 'timeline_graph_toolbar.g.dart';

/// Shared region key so all three popovers in the toolbar co-exclude each
/// other (opening Fit closes Channels, etc.).
const Object _timelineGraphToolbarPopoverRegion = Object();

/// Returns the engine interpolation mode of the single selected keyframe on
/// the active curve, or `null` if the selection is empty, mixed-mode, or
/// no keyframe on the active curve is selected.
@Riverpod(keepAlive: true)
EngineAnimationInterpolationMode? timelineGraphActiveInterpolation(Ref ref) {
  final activeCurve = ref.watch(timelineActiveGraphCurveProvider);
  final selection = ref.watch(
    timelineSelectionControllerProvider.select((s) => s.selectedKeyframes),
  );
  final groups = ref.watch(
    timelinePanelControllerProvider.select(
      (s) => s.animatedPropertyGroupsByLayerId,
    ),
  );
  if (activeCurve == null || selection.isEmpty) {
    return null;
  }
  final layerGroups = groups[activeCurve.layerId] ?? const [];
  final candidates = <EngineAnimationInterpolationMode>{};
  for (final kf in selection) {
    if (kf.layerId != activeCurve.layerId ||
        kf.propertyId != activeCurve.propertyId) {
      continue;
    }
    for (final channel in timelineChannelsForProperty(
      groups: layerGroups,
      propertyId: activeCurve.propertyId,
    )) {
      if (channel.componentIndex != activeCurve.componentIndex) {
        continue;
      }
      for (final snap in channel.keyframes) {
        if (snap.timeUnits == kf.timeUnits) {
          candidates.add(snap.interpolation);
        }
      }
    }
  }
  if (candidates.length != 1) {
    return null;
  }
  return candidates.first;
}

/// AE-style icon-first graph-mode toolbar.
///
/// Replaces the previous inlined `if (graphMode) ...[ ... ]` block in
/// `TimelineCommandStrip`. Eight groups laid out left-to-right inside the
/// existing 24-px strip row: View / Show / Fit / Snap / Channels / Keys /
/// Interp / Fold.
class TimelineGraphToolbar extends ConsumerWidget {
  const TimelineGraphToolbar({
    required this.graphViewportController,
    super.key,
  });

  final TimelineGraphViewportController graphViewportController;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    final graph = ref.watch(
      timelineGraphControllerProvider.select(
        (s) => (s.view, s.visibility.selectedOnly, s.snapToFrames),
      ),
    );
    final hasHiddenChannels = ref.watch(
      timelineGraphControllerProvider.select(
        (s) => s.visibility.hiddenChannels.isNotEmpty,
      ),
    );
    final activeCurve = ref.watch(timelineActiveGraphCurveProvider);
    final activeInterpolation = ref.watch(
      timelineGraphActiveInterpolationProvider,
    );
    final selectedKeyframes = ref.watch(
      timelineSelectionControllerProvider.select((s) => s.selectedKeyframes),
    );
    final selectionEmpty = selectedKeyframes.isEmpty;
    final lockState = ref.watch(
      timelinePanelControllerProvider.select(
        (s) => (s.layers, s.softLockedLayerIds),
      ),
    );
    bool layerIsLocked(int layerId) {
      for (final layer in lockState.$1) {
        if (layer.id == layerId) {
          return layer.locked ||
              lockState.$2.contains(timelineLayerLockKeyForLayer(layer));
        }
      }
      return false;
    }

    final activeCurveLocked =
        activeCurve != null && layerIsLocked(activeCurve.layerId);
    final selectionHitsLockedLayer = selectedKeyframes.any(
      (keyframe) => layerIsLocked(keyframe.layerId),
    );
    final hasAnyAnimatedChannel = ref.watch(
      timelinePanelControllerProvider.select((s) {
        for (final groups in s.animatedPropertyGroupsByLayerId.values) {
          if (groups.any(
            (g) => g.channels.any((c) => c.keyframes.isNotEmpty),
          )) {
            return true;
          }
        }
        return false;
      }),
    );

    final graphController = ref.read(timelineGraphControllerProvider.notifier);

    return Row(
      mainAxisSize: MainAxisSize.min,
      children: [
        // View (Value / Speed)
        TimelineCommandGroup(
          label: 'View',
          children: [
            _ToggleIconButton(
              key: const ValueKey('timeline-graph-view-value'),
              icon: Icons.timeline,
              tooltip: 'Value graph',
              selected: graph.$1 == TimelineGraphView.value,
              onTap: () => graphController.setGraphViewState(
                view: TimelineGraphView.value,
              ),
            ),
            _ToggleIconButton(
              key: const ValueKey('timeline-graph-view-speed'),
              icon: Icons.speed,
              tooltip: 'Speed graph',
              selected: graph.$1 == TimelineGraphView.speed,
              onTap: () => graphController.setGraphViewState(
                view: TimelineGraphView.speed,
              ),
            ),
          ],
        ),
        // Show (Selected / All)
        TimelineCommandGroup(
          label: 'Show',
          children: [
            _ToggleIconButton(
              key: const ValueKey('timeline-graph-show-toggle'),
              icon: graph.$2 ? Icons.checklist : Icons.list,
              tooltip: graph.$2
                  ? 'Selected properties only'
                  : 'All animated properties',
              selected: graph.$2,
              onTap: () =>
                  graphController.setGraphViewState(selectedOnly: !graph.$2),
            ),
          ],
        ),
        // Fit (popover)
        TimelineCommandGroup(
          label: 'Fit',
          children: [
            _PopoverTriggerButton(
              key: const ValueKey('timeline-graph-fit-trigger'),
              icon: Icons.fit_screen,
              tooltip: 'Fit curve',
              onTap: (buttonContext) =>
                  _showFitPopover(buttonContext, graphViewportController),
            ),
          ],
        ),
        // Snap (Snap / Free)
        TimelineCommandGroup(
          label: 'Snap',
          children: [
            _ToggleIconButton(
              key: const ValueKey('timeline-graph-snap-toggle'),
              icon: graph.$3 ? Icons.align_horizontal_left : Icons.gesture,
              tooltip: graph.$3 ? 'Snap to frames' : 'Free move',
              selected: graph.$3,
              onTap: () =>
                  graphController.setGraphViewState(snapToFrames: !graph.$3),
            ),
          ],
        ),
        _ToolbarDivider(color: colors.editorControlBorder),
        // Channels (popover)
        _PopoverTriggerButton(
          key: const ValueKey('timeline-graph-channels-trigger'),
          icon: Icons.visibility,
          tooltip: 'Channel visibility',
          selected: hasHiddenChannels,
          onTap: (buttonContext) => _showChannelsPopover(buttonContext),
        ),
        _ToolbarDivider(color: colors.editorControlBorder),
        // Keys (Add / Delete)
        Row(
          mainAxisSize: MainAxisSize.min,
          children: [
            _IconActionButton(
              key: const ValueKey('timeline-graph-add-key'),
              icon: Icons.add_box_outlined,
              tooltip: 'Add keyframe at playhead',
              enabled: activeCurve != null && !activeCurveLocked,
              onTap: () => unawaited(graphController.addKeyframeAtPlayhead()),
            ),
            _IconActionButton(
              key: const ValueKey('timeline-graph-delete-key'),
              icon: Icons.delete_outline,
              tooltip: 'Delete selected keyframes',
              enabled: !selectionEmpty && !selectionHitsLockedLayer,
              onTap: () => unawaited(
                graphController.applyGraphEdit(
                  TimelineGraphEditTransaction(
                    selection: ref.read(timelineSelectionControllerProvider),
                    operation: const TimelineGraphDeleteOperation(),
                  ),
                ),
              ),
            ),
          ],
        ),
        _ToolbarDivider(color: colors.editorControlBorder),
        // Interp (4 inline + overflow)
        Row(
          mainAxisSize: MainAxisSize.min,
          children: [
            for (final preset in timelineGraphInlinePresets)
              _ToggleIconButton(
                key: ValueKey('timeline-graph-preset-${preset.name}'),
                icon: _iconForPreset(preset),
                tooltip: timelineGraphInlineTooltip(preset),
                selected:
                    activeInterpolation != null &&
                    timelineGraphPresetToEngineMode(preset) ==
                        activeInterpolation,
                enabled:
                    hasAnyAnimatedChannel &&
                    !selectionEmpty &&
                    !selectionHitsLockedLayer,
                onTap: () =>
                    unawaited(graphController.applyGraphPreset(preset)),
              ),
            _PopoverTriggerButton(
              key: const ValueKey('timeline-graph-interp-more'),
              icon: Icons.expand_more,
              tooltip: 'More interpolation',
              onTap: (buttonContext) => _showInterpOverflowPopover(
                buttonContext,
                enabled:
                    hasAnyAnimatedChannel &&
                    !selectionEmpty &&
                    !selectionHitsLockedLayer,
              ),
            ),
          ],
        ),
      ],
    );
  }

  static IconData _iconForPreset(TimelineGraphPreset preset) {
    return switch (preset) {
      TimelineGraphPreset.hold => TimelineGraphInterpIcons.holdIcon,
      TimelineGraphPreset.linear => TimelineGraphInterpIcons.linearIcon,
      TimelineGraphPreset.autoBezier => TimelineGraphInterpIcons.autoIcon,
      TimelineGraphPreset.easeInOut => TimelineGraphInterpIcons.easyIcon,
      _ => Icons.show_chart,
    };
  }

  static void _showFitPopover(
    BuildContext context,
    TimelineGraphViewportController viewportController,
  ) {
    unawaited(
      showPopover<void>(
        context: context,
        alignment: Alignment.topLeft,
        anchorAlignment: Alignment.bottomLeft,
        widthConstraint: PopoverConstraint.intrinsic,
        heightConstraint: PopoverConstraint.flexible,
        modal: false,
        regionGroupId: _timelineGraphToolbarPopoverRegion,
        builder: (_) => TimelinePopoverPanel(
          title: 'Fit',
          child: Column(
            key: const ValueKey('timeline-graph-fit-menu'),
            crossAxisAlignment: CrossAxisAlignment.start,
            mainAxisSize: MainAxisSize.min,
            children: [
              _PopoverMenuRow(
                key: const ValueKey('timeline-graph-fit-all'),
                icon: Icons.crop_landscape,
                label: 'Fit all curves',
                onTap: () => viewportController.requestFitAll(),
              ),
              _PopoverMenuRow(
                key: const ValueKey('timeline-graph-fit-selection'),
                icon: Icons.crop_din,
                label: 'Fit selection only',
                onTap: () => viewportController.requestFitSelection(),
              ),
              _PopoverMenuRow(
                key: const ValueKey('timeline-graph-fit-active'),
                icon: Icons.center_focus_strong,
                label: 'Fit active curve only',
                onTap: () => viewportController.requestFitActiveCurve(),
              ),
              _PopoverMenuRow(
                key: const ValueKey('timeline-graph-fit-reset'),
                icon: Icons.refresh,
                label: 'Reset zoom',
                onTap: () => viewportController.requestFitAll(),
              ),
            ],
          ),
        ),
      ).future,
    );
  }

  static void _showChannelsPopover(BuildContext context) {
    final container = ProviderScope.containerOf(context, listen: false);
    unawaited(
      showPopover<void>(
        context: context,
        alignment: Alignment.topLeft,
        anchorAlignment: Alignment.bottomLeft,
        widthConstraint: PopoverConstraint.intrinsic,
        heightConstraint: PopoverConstraint.flexible,
        modal: false,
        regionGroupId: _timelineGraphToolbarPopoverRegion,
        builder: (_) {
          return UncontrolledProviderScope(
            container: container,
            child: const _ChannelsMenu(),
          );
        },
      ).future,
    );
  }

  static void _showInterpOverflowPopover(
    BuildContext context, {
    required bool enabled,
  }) {
    final container = ProviderScope.containerOf(context, listen: false);
    unawaited(
      showPopover<void>(
        context: context,
        alignment: Alignment.topLeft,
        anchorAlignment: Alignment.bottomLeft,
        widthConstraint: PopoverConstraint.intrinsic,
        heightConstraint: PopoverConstraint.flexible,
        modal: false,
        regionGroupId: _timelineGraphToolbarPopoverRegion,
        builder: (_) {
          return UncontrolledProviderScope(
            container: container,
            child: _InterpOverflowMenu(
              enabled: enabled,
              onPreset: (preset) {
                final controller = container.read(
                  timelineGraphControllerProvider.notifier,
                );
                unawaited(controller.applyGraphPreset(preset));
              },
            ),
          );
        },
      ).future,
    );
  }
}

class _ChannelsMenu extends ConsumerWidget {
  const _ChannelsMenu();

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    final layers = ref.watch(
      timelinePanelControllerProvider.select((s) => s.layers),
    );
    final groups = ref.watch(
      timelinePanelControllerProvider.select(
        (s) => s.animatedPropertyGroupsByLayerId,
      ),
    );
    final selectedOnly = ref.watch(
      timelineGraphControllerProvider.select((s) => s.visibility.selectedOnly),
    );
    final selectedProperty = ref.watch(
      timelineSelectionControllerProvider.select((s) => s.primaryProperty),
    );
    final selectedProperties = ref.watch(
      timelineSelectionControllerProvider.select((s) => s.selectedProperties),
    );
    final selectedKeyframes = ref.watch(
      timelineSelectionControllerProvider.select((s) => s.selectedKeyframes),
    );
    final hidden = ref.watch(
      timelineGraphControllerProvider.select(
        (s) => s.visibility.hiddenChannels,
      ),
    );
    final series = timelineGraphSeriesForLayers(
      layers: layers,
      groupsByLayerId: groups,
      selectedProperty: selectedProperty,
      selectedProperties: selectedProperties,
      selectedKeyframes: selectedKeyframes,
      selectedOnly: selectedOnly,
      hiddenChannels: const {},
    );
    final controller = ref.read(timelineGraphControllerProvider.notifier);
    final all = <MapEntry<String, TimelineGraphChannelAddress>>[
      for (final entry in series) MapEntry(entry.label, entry.address),
    ];
    return TimelinePopoverPanel(
      title: 'Channels',
      child: SizedBox(
        width: 220,
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          mainAxisSize: MainAxisSize.min,
          children: [
            if (all.isEmpty)
              const Text('No animated channels').xSmall.muted
            else
              for (final entry in all)
                _ChannelRow(
                  address: entry.value,
                  label: entry.key,
                  hidden: hidden.contains(entry.value),
                  onToggle: () => controller.setCurveVisibility(
                    entry.value,
                    hidden: !hidden.contains(entry.value),
                  ),
                ),
            const SizedBox(height: 6),
            if (hidden.isNotEmpty)
              GestureDetector(
                onTap: controller.revealAllCurves,
                behavior: HitTestBehavior.opaque,
                child: Padding(
                  padding: const EdgeInsets.symmetric(vertical: 2),
                  child: Text(
                    'Show All',
                    style: TextStyle(color: colors.primary),
                  ).xSmall,
                ),
              ),
          ],
        ),
      ),
    );
  }
}

class _ChannelRow extends StatelessWidget {
  const _ChannelRow({
    required this.address,
    required this.label,
    required this.hidden,
    required this.onToggle,
  });

  final TimelineGraphChannelAddress address;
  final String label;
  final bool hidden;
  final VoidCallback onToggle;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return GestureDetector(
      behavior: HitTestBehavior.opaque,
      onTap: onToggle,
      child: Padding(
        padding: const EdgeInsets.symmetric(vertical: 2),
        child: Row(
          mainAxisSize: MainAxisSize.min,
          children: [
            Icon(
              hidden ? Icons.visibility_off_outlined : Icons.visibility,
              size: 13,
              color: hidden ? colors.mutedForeground : colors.foreground,
            ),
            const SizedBox(width: 6),
            Text(label).xSmall.foreground,
          ],
        ),
      ),
    );
  }
}

class _InterpOverflowMenu extends StatelessWidget {
  const _InterpOverflowMenu({required this.enabled, required this.onPreset});

  final bool enabled;
  final void Function(TimelineGraphPreset preset) onPreset;

  @override
  Widget build(BuildContext context) {
    return TimelinePopoverPanel(
      title: 'Keyframe Interpolation',
      child: SizedBox(
        width: 200,
        child: Column(
          key: const ValueKey('timeline-graph-interp-overflow'),
          crossAxisAlignment: CrossAxisAlignment.start,
          mainAxisSize: MainAxisSize.min,
          children: [
            for (final preset in timelineGraphOverflowPresets)
              _PopoverMenuRow(
                key: ValueKey('timeline-graph-preset-${preset.name}'),
                icon: _iconForOverflowPreset(preset),
                label: _labelForOverflowPreset(preset),
                enabled: enabled,
                onTap: () => onPreset(preset),
              ),
            const _PopoverDivider(),
            _PopoverMenuRow(
              key: const ValueKey('timeline-graph-preset-manualBezier'),
              icon: TimelineGraphInterpIcons.manualIcon,
              label: 'Manual Bezier',
              enabled: enabled,
              onTap: () {
                final container = ProviderScope.containerOf(
                  context,
                  listen: false,
                );
                final graphController = container.read(
                  timelineGraphControllerProvider.notifier,
                );
                final selection = container.read(
                  timelineSelectionControllerProvider,
                );
                unawaited(
                  graphController.applyGraphEdit(
                    TimelineGraphEditTransaction(
                      selection: selection,
                      operation: const TimelineGraphInterpolationModeOperation(
                        interpolation:
                            EngineAnimationInterpolationMode.manualBezier,
                      ),
                    ),
                  ),
                );
              },
            ),
          ],
        ),
      ),
    );
  }

  static IconData _iconForOverflowPreset(TimelineGraphPreset preset) {
    return switch (preset) {
      TimelineGraphPreset.continuousBezier =>
        TimelineGraphInterpIcons.continuousIcon,
      TimelineGraphPreset.easeIn => TimelineGraphInterpIcons.easeInIcon,
      TimelineGraphPreset.easeOut => TimelineGraphInterpIcons.easeOutIcon,
      TimelineGraphPreset.easeInOut => TimelineGraphInterpIcons.easeInOutIcon,
      _ => Icons.show_chart,
    };
  }

  static String _labelForOverflowPreset(TimelineGraphPreset preset) {
    return switch (preset) {
      TimelineGraphPreset.continuousBezier => 'Continuous Bezier',
      TimelineGraphPreset.easeIn => 'Ease In',
      TimelineGraphPreset.easeOut => 'Ease Out',
      TimelineGraphPreset.easeInOut => 'Ease In/Out',
      _ => preset.name,
    };
  }
}

class _PopoverMenuRow extends StatelessWidget {
  const _PopoverMenuRow({
    required this.icon,
    required this.label,
    required this.onTap,
    this.enabled = true,
    super.key,
  });

  final IconData icon;
  final String label;
  final VoidCallback onTap;
  final bool enabled;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return GestureDetector(
      behavior: HitTestBehavior.opaque,
      onTap: enabled ? onTap : null,
      child: Padding(
        padding: const EdgeInsets.symmetric(vertical: 3),
        child: Row(
          mainAxisSize: MainAxisSize.min,
          children: [
            Icon(
              icon,
              size: 13,
              color: enabled ? colors.foreground : colors.mutedForeground,
            ),
            const SizedBox(width: 6),
            enabled ? Text(label).xSmall.foreground : Text(label).xSmall.muted,
          ],
        ),
      ),
    );
  }
}

class _PopoverDivider extends StatelessWidget {
  const _PopoverDivider();

  @override
  Widget build(BuildContext context) {
    return Padding(
      padding: const EdgeInsets.symmetric(vertical: 4),
      child: Container(
        height: 1,
        width: double.infinity,
        color: ColorScheme.of(context).border,
      ),
    );
  }
}

class _ToolbarDivider extends StatelessWidget {
  const _ToolbarDivider({required this.color});

  final Color color;

  @override
  Widget build(BuildContext context) {
    return Padding(
      padding: const EdgeInsets.symmetric(horizontal: 3),
      child: Container(
        width: 1,
        height: 18,
        color: color.withValues(alpha: 0.5),
      ),
    );
  }
}

/// 28x24 icon-only toggle button with hover glow. Used by View/Show/Snap
/// groups and inline interp buttons. When [selected] is true the background
/// tints primary.
class _ToggleIconButton extends StatefulWidget {
  const _ToggleIconButton({
    required this.icon,
    required this.tooltip,
    required this.selected,
    required this.onTap,
    this.enabled = true,
    super.key,
  });

  final IconData icon;
  final String tooltip;
  final bool selected;
  final bool enabled;
  final VoidCallback onTap;

  @override
  State<_ToggleIconButton> createState() => _ToggleIconButtonState();
}

class _ToggleIconButtonState extends State<_ToggleIconButton> {
  bool _hovered = false;

  @override
  Widget build(BuildContext context) {
    final hoverColor = ColorScheme.of(
      context,
    ).foreground.withValues(alpha: 0.25);
    final colors = ColorScheme.of(context);
    final background = widget.selected
        ? Color.lerp(colors.editorControlSurfaceRaised, colors.primary, 0.5)!
        : colors.editorControlSurfaceRaised;
    return MouseRegion(
      onEnter: (_) => setState(() => _hovered = true),
      onExit: (_) => setState(() => _hovered = false),
      child: Container(
        decoration: BoxDecoration(
          border: Border.all(
            color: _hovered ? hoverColor : const Color(0x00000000),
          ),
          borderRadius: BorderRadius.circular(AppDims.radiusSm),
        ),
        child: AppTooltip(
          message: widget.tooltip,
          child: GestureDetector(
            behavior: HitTestBehavior.opaque,
            onTap: widget.enabled ? widget.onTap : null,
            child: Container(
              width: 28,
              height: 24,
              alignment: Alignment.center,
              decoration: BoxDecoration(
                color: widget.enabled
                    ? background
                    : colors.editorControlSurface.withValues(alpha: 0.45),
                border: Border.all(
                  color: widget.selected
                      ? colors.primary
                      : colors.editorControlBorder,
                ),
                borderRadius: BorderRadius.circular(AppDims.radiusSm),
              ),
              child: Icon(
                widget.icon,
                size: 14,
                color: widget.enabled
                    ? colors.foreground
                    : colors.mutedForeground,
              ),
            ),
          ),
        ),
      ),
    );
  }
}

/// 28x24 icon-only action button (for Add/Delete key). No caret — these
/// are direct actions, not popover triggers.
class _IconActionButton extends StatefulWidget {
  const _IconActionButton({
    required this.icon,
    required this.tooltip,
    required this.enabled,
    required this.onTap,
    super.key,
  });

  final IconData icon;
  final String tooltip;
  final bool enabled;
  final VoidCallback onTap;

  @override
  State<_IconActionButton> createState() => _IconActionButtonState();
}

class _IconActionButtonState extends State<_IconActionButton> {
  bool _hovered = false;

  @override
  Widget build(BuildContext context) {
    final hoverColor = ColorScheme.of(
      context,
    ).foreground.withValues(alpha: 0.25);
    final colors = ColorScheme.of(context);
    return MouseRegion(
      onEnter: (_) => setState(() => _hovered = true),
      onExit: (_) => setState(() => _hovered = false),
      child: Container(
        decoration: BoxDecoration(
          border: Border.all(
            color: _hovered ? hoverColor : const Color(0x00000000),
          ),
          borderRadius: BorderRadius.circular(AppDims.radiusSm),
        ),
        child: AppTooltip(
          message: widget.tooltip,
          child: GestureDetector(
            behavior: HitTestBehavior.opaque,
            onTap: widget.enabled ? widget.onTap : null,
            child: Container(
              width: 28,
              height: 24,
              alignment: Alignment.center,
              decoration: BoxDecoration(
                color: widget.enabled
                    ? colors.editorControlSurfaceRaised
                    : colors.editorControlSurface.withValues(alpha: 0.45),
                border: Border.all(color: colors.editorControlBorder),
                borderRadius: BorderRadius.circular(AppDims.radiusSm),
              ),
              child: Icon(
                widget.icon,
                size: 14,
                color: widget.enabled
                    ? colors.foreground
                    : colors.mutedForeground,
              ),
            ),
          ),
        ),
      ),
    );
  }
}

/// Icon-only button that opens a popover. Includes a small trailing caret.
/// 28x24 with icon 14 to match the action buttons.
class _PopoverTriggerButton extends StatelessWidget {
  const _PopoverTriggerButton({
    required this.icon,
    required this.tooltip,
    required this.onTap,
    this.selected = false,
    super.key,
  });

  final IconData icon;
  final String tooltip;
  final bool selected;
  final void Function(BuildContext buttonContext) onTap;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final background = selected
        ? Color.lerp(colors.editorControlSurfaceRaised, colors.primary, 0.5)!
        : colors.editorControlSurfaceRaised;
    return Padding(
      padding: const EdgeInsets.only(right: 2),
      child: AppTooltip(
        message: tooltip,
        child: GestureDetector(
          behavior: HitTestBehavior.opaque,
          onTap: () => onTap(context),
          child: Container(
            width: 28,
            height: 24,
            alignment: Alignment.center,
            decoration: BoxDecoration(
              color: background,
              border: Border.all(
                color: selected ? colors.primary : colors.editorControlBorder,
              ),
              borderRadius: BorderRadius.circular(AppDims.radiusSm),
            ),
            child: Row(
              mainAxisSize: MainAxisSize.min,
              mainAxisAlignment: MainAxisAlignment.center,
              children: [
                Icon(icon, size: 14, color: colors.foreground),
                const SizedBox(width: 2),
                Icon(Icons.expand_more, size: 11, color: colors.foreground),
              ],
            ),
          ),
        ),
      ),
    );
  }
}
