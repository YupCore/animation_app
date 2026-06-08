import 'dart:async';

import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/toolbar/application/toolbar_controller.dart';
import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/features/viewport/domain/viewport_transform_tool.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/ui/editor_switch.dart';
import 'package:animation_app/shared/ui/floating_editor_window.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart'
    hide Column, Expanded, Positioned, Row;

class ViewportTransformControlsHost extends ConsumerWidget {
  const ViewportTransformControlsHost({super.key});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final transformToolSelected = ref.watch(
      toolbarControllerProvider.select(
        (state) => state.selectedTool == ToolId.transform,
      ),
    );
    if (!transformToolSelected) {
      return const SizedBox.shrink();
    }
    final projectReady = ref.watch(
      engineServiceProvider.select((state) => state.projectReady),
    );
    if (!projectReady) {
      return const SizedBox.shrink();
    }

    final transformState = ref.watch(
      viewportPanelControllerProvider.select((state) => state.transformTool),
    );
    return Positioned.fill(
      child: FloatingEditorWindow(
        key: const ValueKey('viewport-transform-floating-window'),
        title: 'Transform',
        preferredSize: const Size(282, 0),
        minSize: const Size(248, 0),
        margin: const EdgeInsets.all(12),
        shrinkWrapHeight: true,
        initialPlacement: FloatingEditorWindowInitialPlacement.bottomRight,
        surfaceKey: const ValueKey(
          'viewport-transform-floating-window-surface',
        ),
        titleBarKey: const ValueKey(
          'viewport-transform-floating-window-titlebar',
        ),
        onClose: () {
          ref
              .read(toolbarControllerProvider.notifier)
              .selectTool(ToolId.cursor);
        },
        child: _ViewportTransformControls(state: transformState),
      ),
    );
  }
}

class _ViewportTransformControls extends ConsumerWidget {
  const _ViewportTransformControls({required this.state});

  final ViewportTransformToolState state;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    final controller = ref.read(viewportPanelControllerProvider.notifier);
    final targetUiState = ref.watch(
      timelinePanelControllerProvider.select((timelineState) {
        final activeLayer = timelineState.layers.where(
          (layer) => layer.id == timelineState.activeLayerId,
        );
        final artworkAvailable =
            activeLayer.isNotEmpty &&
            activeLayer.first.kind == EngineLayerKind.raster &&
            _activeDrawingIdForTimelineState(timelineState) > 0;
        return (
          target: timelineState.transformTarget,
          artworkAvailable: artworkAvailable,
        );
      }),
    );
    final celTarget = targetUiState.target == TimelineTransformTarget.cel;
    return Column(
      key: const ValueKey('viewport-transform-controls'),
      mainAxisSize: MainAxisSize.min,
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        Padding(
          padding: const EdgeInsets.fromLTRB(12, 12, 12, 10),
          child: Column(
            spacing: 10,
            crossAxisAlignment: CrossAxisAlignment.stretch,
            children: [
              _TransformControlRow(
                label: 'Target',
                child: targetUiState.artworkAvailable
                    ? _TransformTargetSegmentedControl(
                        target: targetUiState.target,
                        artworkEnabled: targetUiState.artworkAvailable,
                        onTargetChanged: (target) {
                          unawaited(
                            ref
                                .read(timelinePanelControllerProvider.notifier)
                                .setTransformTarget(target),
                          );
                        },
                      )
                    : const _TransformSingleTargetValue(
                        label: 'Frame',
                        key: ValueKey(
                          'viewport-transform-target-frame-only-value',
                        ),
                      ),
              ),
              _TransformControlRow(
                label: 'Mode',
                child: SizedBox(
                  height: 28,
                  child: Select<ViewportTransformMode>(
                    key: const ValueKey('viewport-transform-mode-select'),
                    value: state.mode,
                    itemBuilder: (context, item) =>
                        Text(viewportTransformModeLabel(item)),
                    onChanged: (next) {
                      if (next != null) {
                        controller.setTransformMode(next);
                      }
                    },
                    popup: SelectPopup(
                      items: SelectItemList(
                        children: [
                          for (final item in ViewportTransformMode.values)
                            SelectItemButton(
                              value: item,
                              child: Text(viewportTransformModeLabel(item)),
                            ),
                        ],
                      ),
                    ).call,
                  ),
                ),
              ),
              if (!celTarget)
                _TransformControlRow(
                  label: 'Space',
                  child: SizedBox(
                    height: 28,
                    child: Select<ViewportTransformSpace>(
                      key: const ValueKey('viewport-transform-space-select'),
                      value: state.space,
                      itemBuilder: (context, item) =>
                          Text(viewportTransformSpaceLabel(item)),
                      onChanged: (next) {
                        if (next != null) {
                          controller.setTransformSpace(next);
                        }
                      },
                      popup: SelectPopup(
                        items: SelectItemList(
                          children: [
                            for (final item in ViewportTransformSpace.values)
                              SelectItemButton(
                                value: item,
                                child: Text(viewportTransformSpaceLabel(item)),
                              ),
                          ],
                        ),
                      ).call,
                    ),
                  ),
                ),
              _TransformControlRow(
                label: 'Snap',
                child: Align(
                  alignment: Alignment.centerRight,
                  child: EditorSwitch(
                    key: const ValueKey('viewport-transform-snap-switch'),
                    value: state.snapEnabled,
                    onChanged: (_) => controller.toggleTransformSnapEnabled(),
                  ),
                ),
              ),
              if (state.mode == ViewportTransformMode.rect ||
                  state.mode == ViewportTransformMode.scale)
                _TransformControlRow(
                  label: 'Maintain Aspect Ratio',
                  child: Align(
                    alignment: Alignment.centerRight,
                    child: EditorSwitch(
                      key: const ValueKey(
                        'viewport-transform-maintain-aspect-ratio-switch',
                      ),
                      value: state.maintainAspectRatioEnabled,
                      onChanged: (_) =>
                          controller.toggleTransformMaintainAspectRatio(),
                    ),
                  ),
                ),
              if (!celTarget)
                _TransformControlRow(
                  label: 'Pivot Compensate',
                  child: Align(
                    alignment: Alignment.centerRight,
                    child: EditorSwitch(
                      key: const ValueKey(
                        'viewport-transform-pivot-compensation-switch',
                      ),
                      value: state.pivotCompensationEnabled,
                      onChanged: (_) =>
                          controller.toggleTransformPivotCompensation(),
                    ),
                  ),
                ),
            ],
          ),
        ),
        DecoratedBox(
          decoration: BoxDecoration(
            border: Border(top: BorderSide(color: colors.border)),
          ),
          child: Padding(
            padding: const EdgeInsets.fromLTRB(12, 8, 12, 10),
            child: Text(
              viewportTransformModeLabel(state.mode),
              style: TextStyle(
                color: colors.mutedForeground.withValues(alpha: 0.9),
                fontSize: 11,
                fontWeight: FontWeight.w600,
              ),
            ),
          ),
        ),
      ],
    );
  }
}

int _activeDrawingIdForTimelineState(TimelinePanelState state) {
  final timeline = state.rasterLayerTimelinesByLayerId[state.activeLayerId];
  if (timeline == null) {
    return 0;
  }
  for (final exposure in timeline.exposures) {
    if (exposure.isBlank) {
      continue;
    }
    if (state.activeFrame >= exposure.start &&
        state.activeFrame < exposure.endExclusive) {
      return exposure.drawingId;
    }
  }
  return 0;
}

class _TransformControlRow extends StatelessWidget {
  const _TransformControlRow({required this.label, required this.child});

  final String label;
  final Widget child;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Row(
      children: [
        SizedBox(
          width: 110,
          child: Text(
            label,
            style: TextStyle(
              color: colors.mutedForeground,
              fontSize: 11,
              fontWeight: FontWeight.w600,
            ),
          ),
        ),
        Expanded(child: child),
      ],
    );
  }
}

class _TransformTargetSegmentedControl extends StatelessWidget {
  const _TransformTargetSegmentedControl({
    required this.target,
    required this.artworkEnabled,
    required this.onTargetChanged,
  });

  final TimelineTransformTarget target;
  final bool artworkEnabled;
  final ValueChanged<TimelineTransformTarget> onTargetChanged;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Container(
      height: 28,
      padding: const EdgeInsets.all(2),
      decoration: BoxDecoration(
        color: colors.editorControlSurfaceRaised,
        border: Border.all(color: colors.editorControlBorder),
        borderRadius: BorderRadius.circular(8),
      ),
      child: Row(
        children: [
          Expanded(
            child: _TransformTargetButton(
              label: 'Frame',
              selected: target == TimelineTransformTarget.layer,
              enabled: true,
              onTap: () => onTargetChanged(TimelineTransformTarget.layer),
            ),
          ),
          Expanded(
            child: _TransformTargetButton(
              label: 'Artwork',
              selected: target == TimelineTransformTarget.cel,
              enabled: artworkEnabled,
              onTap: () => onTargetChanged(TimelineTransformTarget.cel),
            ),
          ),
        ],
      ),
    );
  }
}

class _TransformSingleTargetValue extends StatelessWidget {
  const _TransformSingleTargetValue({required this.label, super.key});

  final String label;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Container(
      height: 28,
      padding: const EdgeInsets.symmetric(horizontal: 10),
      alignment: Alignment.centerLeft,
      decoration: BoxDecoration(
        color: colors.editorControlSurfaceRaised,
        border: Border.all(color: colors.editorControlBorder),
        borderRadius: BorderRadius.circular(8),
      ),
      child: Text(
        label,
        style: TextStyle(
          color: colors.foreground,
          fontSize: 11,
          fontWeight: FontWeight.w600,
        ),
      ),
    );
  }
}

class _TransformTargetButton extends StatefulWidget {
  const _TransformTargetButton({
    required this.label,
    required this.selected,
    required this.enabled,
    required this.onTap,
  });

  final String label;
  final bool selected;
  final bool enabled;
  final VoidCallback onTap;

  @override
  State<_TransformTargetButton> createState() => _TransformTargetButtonState();
}

class _TransformTargetButtonState extends State<_TransformTargetButton> {
  bool _hovered = false;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final background = widget.selected
        ? colors.primary
        : _hovered && widget.enabled
        ? colors.editorValueText.withValues(alpha: 0.10)
        : Colors.transparent;
    final foreground = widget.selected
        ? colors.primaryForeground
        : widget.enabled
        ? (_hovered ? colors.primary : colors.foreground)
        : colors.mutedForeground.withValues(alpha: 0.55);
    return MouseRegion(
      cursor: widget.enabled ? SystemMouseCursors.click : MouseCursor.defer,
      onEnter: (_) {
        if (widget.enabled) {
          setState(() => _hovered = true);
        }
      },
      onExit: (_) {
        if (_hovered) {
          setState(() => _hovered = false);
        }
      },
      child: GestureDetector(
        behavior: HitTestBehavior.opaque,
        onTap: widget.enabled ? widget.onTap : null,
        child: AnimatedContainer(
          duration: const Duration(milliseconds: 80),
          curve: Curves.easeOut,
          alignment: Alignment.center,
          decoration: BoxDecoration(
            color: background,
            borderRadius: BorderRadius.circular(6),
          ),
          child: Text(
            widget.label,
            style: TextStyle(
              color: foreground,
              fontSize: 11,
              fontWeight: FontWeight.w600,
            ),
          ),
        ),
      ),
    );
  }
}
