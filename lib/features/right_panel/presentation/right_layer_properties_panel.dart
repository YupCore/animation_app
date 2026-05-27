import 'dart:async';

import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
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
          onReset: () {
            ref
                .read(timelinePanelControllerProvider.notifier)
                .resetActiveLayerProperties();
          },
          onPreview: (next) {
            unawaited(
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .previewLayerProperties(
                    activeLayer,
                    properties: TimelineLayerProperties(
                      anchorX: next.anchorX,
                      anchorY: next.anchorY,
                      positionX: next.positionX,
                      positionY: next.positionY,
                      scaleX: next.scaleX,
                      scaleY: next.scaleY,
                      rotationDegrees: next.rotationDegrees,
                      opacity: next.opacity,
                    ),
                  ),
            );
          },
          onCommit: (next) {
            ref
                .read(timelinePanelControllerProvider.notifier)
                .setLayerProperties(
                  activeLayer,
                  properties: TimelineLayerProperties(
                    anchorX: next.anchorX,
                    anchorY: next.anchorY,
                    positionX: next.positionX,
                    positionY: next.positionY,
                    scaleX: next.scaleX,
                    scaleY: next.scaleY,
                    rotationDegrees: next.rotationDegrees,
                    opacity: next.opacity,
                  ),
                );
          },
        ),
      ),
    );
  }
}
