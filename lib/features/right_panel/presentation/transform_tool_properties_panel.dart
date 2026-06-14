import 'dart:async';

import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_section.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/layer_transform_editor.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' hide Column, Expanded, Row;

class TransformToolPropertiesPanel extends ConsumerWidget {
  const TransformToolPropertiesPanel({super.key});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final timelineState = ref.watch(timelinePanelControllerProvider);
    final activeLayer = _activeLayerForState(timelineState);
    if (activeLayer == null) {
      return const Center(child: Text('No active layer selected'));
    }

    final readOnly = timelineLayerIsEditLocked(timelineState, activeLayer);
    final isRaster = activeLayer.kind == EngineLayerKind.raster;
    final artworkAvailable =
        isRaster &&
        !readOnly &&
        timelineState.activeCelDrawingId > 0 &&
        timelineState.activeCelTransform != null;
    final artworkTransform = timelineState.activeCelTransform;

    return CustomScrollView(
      key: const Key('transform-tool-properties-scroll'),
      slivers: [
        SliverPadding(
          padding: const EdgeInsets.all(AppDims.gapXl),
          sliver: SliverList(
            delegate: SliverChildListDelegate.fixed([
              _TransformScopeSection(
                key: const Key('transform-tool-section-frame'),
                title: 'Frame Transform',
                active:
                    timelineState.transformTarget ==
                    TimelineTransformTarget.layer,
                editable: !readOnly,
                onActivate: () => unawaited(
                  ref
                      .read(timelinePanelControllerProvider.notifier)
                      .setTransformTarget(TimelineTransformTarget.layer),
                ),
                child: LayerTransformEditor(
                  key: ValueKey(
                    'transform-frame-editor-${activeLayer.id}-${timelineState.transformTarget.name}',
                  ),
                  keyPrefix: 'transform-frame',
                  value: LayerTransformEditorValue.fromTimelineProperties(
                    timelineLayerPropertiesFromLayer(activeLayer),
                  ),
                  showStopwatch: false,
                  showReset: false,
                  readOnly:
                      readOnly ||
                      timelineState.transformTarget !=
                          TimelineTransformTarget.layer,
                  onPreview: (next) {
                    unawaited(
                      ref
                          .read(timelinePanelControllerProvider.notifier)
                          .applyLayerTransform(
                            layer: activeLayer,
                            properties: next.toTimelineProperties(),
                            recordHistory: false,
                            refreshTimeline: false,
                          ),
                    );
                  },
                  onCommit: (next) {
                    return ref
                        .read(timelinePanelControllerProvider.notifier)
                        .setLayerProperties(
                          activeLayer,
                          properties: next.toTimelineProperties(),
                        );
                  },
                ),
              ),
              if (isRaster) ...[
                const SizedBox(height: AppDims.gapLg),
                _TransformScopeSection(
                  key: const Key('transform-tool-section-artwork'),
                  title: 'Artwork Transform',
                  active:
                      timelineState.transformTarget ==
                      TimelineTransformTarget.cel,
                  editable: artworkAvailable,
                  onActivate: artworkAvailable
                      ? () => unawaited(
                          ref
                              .read(timelinePanelControllerProvider.notifier)
                              .setTransformTarget(TimelineTransformTarget.cel),
                        )
                      : null,
                  child: artworkAvailable && artworkTransform != null
                      ? LayerTransformEditor(
                          key: ValueKey(
                            'transform-artwork-editor-${activeLayer.id}-${timelineState.activeCelDrawingId}-${timelineState.transformTarget.name}',
                          ),
                          keyPrefix: 'transform-artwork',
                          value: _artworkEditorValue(artworkTransform),
                          showStopwatch: false,
                          showAnchor: false,
                          showOpacity: false,
                          showReset: false,
                          readOnly:
                              readOnly ||
                              timelineState.transformTarget !=
                                  TimelineTransformTarget.cel,
                          onPreview: (next) {
                            unawaited(
                              ref
                                  .read(
                                    timelinePanelControllerProvider.notifier,
                                  )
                                  .previewCelTransform(
                                    compositionId:
                                        timelineState.activeCompositionId ?? 0,
                                    layerId: activeLayer.id,
                                    drawingId: timelineState.activeCelDrawingId,
                                    transform: _timelineCelTransformFromEditor(
                                      next,
                                    ),
                                  ),
                            );
                          },
                          onCommit: (next) {
                            return ref
                                .read(timelinePanelControllerProvider.notifier)
                                .setCelTransform(
                                  compositionId:
                                      timelineState.activeCompositionId ?? 0,
                                  layerId: activeLayer.id,
                                  drawingId: timelineState.activeCelDrawingId,
                                  transform: _timelineCelTransformFromEditor(
                                    next,
                                  ),
                                );
                          },
                        )
                      : const _TransformDisabledState(
                          key: Key('transform-tool-artwork-empty'),
                          message:
                              'No artwork in the active frame. Artwork transform becomes available once this raster layer has a visible drawing here.',
                        ),
                ),
              ],
            ]),
          ),
        ),
      ],
    );
  }
}

EngineLayerSnapshot? _activeLayerForState(TimelinePanelState state) {
  for (final layer in state.layers) {
    if (layer.id == state.activeLayerId) {
      return layer;
    }
  }
  return null;
}

LayerTransformEditorValue _artworkEditorValue(TimelineCelTransform transform) {
  return LayerTransformEditorValue(
    anchorX: 0,
    anchorY: 0,
    positionX: transform.positionX,
    positionY: transform.positionY,
    scaleX: transform.scaleX,
    scaleY: transform.scaleY,
    rotationDegrees: transform.rotationDegrees,
    opacity: 1,
  );
}

TimelineCelTransform _timelineCelTransformFromEditor(
  LayerTransformEditorValue value,
) {
  return TimelineCelTransform(
    positionX: value.positionX,
    positionY: value.positionY,
    scaleX: value.scaleX,
    scaleY: value.scaleY,
    rotationDegrees: value.rotationDegrees,
  );
}

class _TransformScopeSection extends StatelessWidget {
  const _TransformScopeSection({
    required this.title,
    required this.active,
    required this.editable,
    required this.child,
    this.onActivate,
    super.key,
  });

  final String title;
  final bool active;
  final bool editable;
  final VoidCallback? onActivate;
  final Widget child;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Container(
      decoration: BoxDecoration(
        color: colors.editorSectionSurface,
        borderRadius: BorderRadius.circular(AppDims.radius),
        border: Border.all(
          color: active ? colors.primary : colors.editorControlBorder,
          width: active ? 1.5 : 1.0,
        ),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          GestureDetector(
            behavior: HitTestBehavior.opaque,
            onTap: editable ? onActivate : null,
            child: Padding(
              padding: const EdgeInsets.fromLTRB(
                AppDims.panelPadMd,
                AppDims.gapSm,
                AppDims.panelPadMd,
                0,
              ),
              child: Row(
                children: [
                  Expanded(
                    child: Text(
                      title,
                      style: TextStyle(
                        color: colors.foreground,
                        fontSize: 12,
                        fontWeight: FontWeight.w800,
                      ),
                    ),
                  ),
                  _TransformScopeAction(
                    label: active ? 'Editing' : 'Edit',
                    active: active,
                    enabled: editable,
                    onPressed: editable ? onActivate : null,
                  ),
                ],
              ),
            ),
          ),
          Padding(
            padding: const EdgeInsets.fromLTRB(
              AppDims.gapSm,
              AppDims.gapSm,
              AppDims.gapSm,
              AppDims.gapSm,
            ),
            child: child,
          ),
        ],
      ),
    );
  }
}

class _TransformScopeAction extends StatelessWidget {
  const _TransformScopeAction({
    required this.label,
    required this.active,
    required this.enabled,
    this.onPressed,
  });

  final String label;
  final bool active;
  final bool enabled;
  final VoidCallback? onPressed;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final background = active
        ? colors.primary
        : enabled
        ? colors.editorSubsectionSurface
        : colors.editorSubsectionSurface.withValues(alpha: 0.6);
    final foreground = active
        ? colors.primaryForeground
        : enabled
        ? colors.foreground
        : colors.mutedForeground.withValues(alpha: 0.7);
    return GestureDetector(
      behavior: HitTestBehavior.opaque,
      onTap: enabled ? onPressed : null,
      child: Container(
        padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 4),
        decoration: BoxDecoration(
          color: background,
          borderRadius: BorderRadius.circular(AppDims.radiusSm),
          border: Border.all(
            color: active ? colors.primary : colors.editorControlBorder,
          ),
        ),
        child: Text(
          label,
          style: TextStyle(
            color: foreground,
            fontSize: 10,
            fontWeight: FontWeight.w700,
          ),
        ),
      ),
    );
  }
}

class _TransformDisabledState extends StatelessWidget {
  const _TransformDisabledState({required this.message, super.key});

  final String message;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return BrushSubsection(
      title: 'Artwork unavailable',
      child: Text(
        message,
        style: TextStyle(
          color: colors.mutedForeground,
          fontSize: 11,
          height: 1.35,
        ),
      ),
    );
  }
}
