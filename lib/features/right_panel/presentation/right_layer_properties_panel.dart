import 'dart:async';

import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/layer_transform_editor.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class RightLayerPropertiesPanel extends ConsumerWidget {
  const RightLayerPropertiesPanel({super.key});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    final activeLayer = ref.watch(
      timelinePanelControllerProvider.select((state) {
        final activeLayerId = state.activeLayerId;
        if (activeLayerId == 0) {
          return null;
        }
        for (final layer in state.layers) {
          if (layer.id == activeLayerId) {
            return layer;
          }
        }
        return null;
      }),
    );

    if (activeLayer == null) {
      return ColoredBox(
        color: colors.panel,
        child: const Center(child: Text('No layer selected.')),
      );
    }
    final propertyUiState = ref.watch(
      timelinePanelControllerProvider.select((state) {
        final groups =
            state.animatedPropertyGroupsByLayerId[activeLayer.id] ?? const [];
        return {
          for (final propertyId in TimelineTransformPropertyId.values)
            propertyId: LayerTransformEditorPropertyState(
              animated: timelinePropertyIsAnimated(
                groups: groups,
                propertyId: propertyId.animatedProperty,
              ),
              selected:
                  state.selectedProperty?.layerId == activeLayer.id &&
                  state.selectedProperty?.propertyId == propertyId.animatedProperty,
              keyAtCurrentFrame: timelinePropertyHasKeyAtFrame(
                groups: groups,
                propertyId: propertyId.animatedProperty,
                frameIndex: state.activeFrame,
              ),
              canJumpToPreviousKey: timelineKeyframesByFrame(
                groups: groups,
                propertyId: propertyId.animatedProperty,
              ).keys.any((frame) => frame < state.activeFrame),
              canJumpToNextKey: timelineKeyframesByFrame(
                groups: groups,
                propertyId: propertyId.animatedProperty,
              ).keys.any((frame) => frame > state.activeFrame),
            ),
        };
      }),
    );

    return ColoredBox(
      color: colors.panel,
      child: SingleChildScrollView(
        key: const ValueKey('layer-properties-scroll-view'),
        padding: const EdgeInsets.fromLTRB(
          AppDims.gapLg,
          AppDims.gapLg,
          AppDims.gapLg,
          AppDims.gapLg,
        ),
        child: LayerTransformEditor(
          keyPrefix: 'inspector-layer-${activeLayer.id}',
          showReset: true,
          showStopwatch: true,
          readOnly: activeLayer.locked,
          propertyStates: propertyUiState,
          value: LayerTransformEditorValue(
            anchorX: activeLayer.anchorX,
            anchorY: activeLayer.anchorY,
            positionX: activeLayer.positionX,
            positionY: activeLayer.positionY,
            scaleX: activeLayer.scaleX,
            scaleY: activeLayer.scaleY,
            rotationDegrees: activeLayer.rotationDegrees,
            opacity: activeLayer.opacity,
          ),
          onResetValue: (before) {
            unawaited(
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .resetLayerProperties(
                    activeLayer,
                    beforeProperties: _timelinePropertiesFromValue(before),
                  ),
            );
          },
          onSelectProperty: (propertyId) => ref
              .read(timelinePanelControllerProvider.notifier)
              .selectProperty(
                layerId: activeLayer.id,
                propertyId: propertyId.animatedProperty,
              ),
          onTogglePropertyAnimation: (propertyId) {
            unawaited(
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .togglePropertyAnimationForLayer(
                    layer: activeLayer,
                    propertyId: propertyId,
                  ),
            );
          },
          onTogglePropertyKeyframe: (propertyId) {
            unawaited(
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .togglePropertyKeyAtCurrentFrame(
                    layer: activeLayer,
                    propertyId: propertyId.animatedProperty,
                  ),
            );
          },
          onPreviousPropertyKeyframe: (propertyId) {
            unawaited(
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .jumpToPropertyKeyframe(
                    layerId: activeLayer.id,
                    propertyId: propertyId.animatedProperty,
                    direction: -1,
                  ),
            );
          },
          onNextPropertyKeyframe: (propertyId) {
            unawaited(
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .jumpToPropertyKeyframe(
                    layerId: activeLayer.id,
                    propertyId: propertyId.animatedProperty,
                    direction: 1,
                  ),
            );
          },
          onPreview: (next) {
            unawaited(
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .previewLayerProperties(
                    activeLayer,
                    properties: _timelinePropertiesFromValue(next),
                  ),
            );
          },
          onCommit: (next) {
            ref
                .read(timelinePanelControllerProvider.notifier)
                .setLayerProperties(
                  activeLayer,
                  properties: _timelinePropertiesFromValue(next),
                );
          },
        ),
      ),
    );
  }
}

TimelineLayerProperties _timelinePropertiesFromValue(
  LayerTransformEditorValue value,
) {
  return TimelineLayerProperties(
    anchorX: value.anchorX,
    anchorY: value.anchorY,
    positionX: value.positionX,
    positionY: value.positionY,
    scaleX: value.scaleX,
    scaleY: value.scaleY,
    rotationDegrees: value.rotationDegrees,
    opacity: value.opacity,
  );
}
