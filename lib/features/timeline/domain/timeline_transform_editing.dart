// Pure transform editing math used by `TimelinePanelController`'s transform
// action part. The functions take every input explicitly so they can be
// tested without spinning up a controller or an engine.
import 'dart:math' as math;

import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/viewport/domain/viewport_transform_tool.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';

/// Degrees per radian. The native engine stores rotation in radians; the
/// Flutter UI stores it in degrees. Centralized so conversions agree.
const double _kDegreesPerRadian = 180.0 / math.pi;

/// Converts an engine [EngineTransformOverride] (radians) to a UI
/// [TimelineCelTransform] (degrees). Position and scale pass through.
TimelineCelTransform timelineCelTransformFromEngineTransform(
  EngineTransformOverride transform,
) {
  return TimelineCelTransform(
    positionX: transform.positionX,
    positionY: transform.positionY,
    scaleX: transform.scaleX,
    scaleY: transform.scaleY,
    rotationDegrees: transform.rotationRadians * _kDegreesPerRadian,
  );
}

/// Clamps [TimelineLayerProperties.opacity] to `0.0..1.0` and returns a
/// fresh instance. The other fields pass through unchanged.
TimelineLayerProperties normalizeTimelineLayerProperties(
  TimelineLayerProperties properties,
) {
  return TimelineLayerProperties(
    anchorX: properties.anchorX,
    anchorY: properties.anchorY,
    positionX: properties.positionX,
    positionY: properties.positionY,
    scaleX: properties.scaleX,
    scaleY: properties.scaleY,
    rotationDegrees: properties.rotationDegrees,
    opacity: properties.opacity.clamp(0.0, 1.0).toDouble(),
  );
}

/// Returns a fresh [TimelineCelTransform] with the same field values.
/// Exists so callers can normalize before comparison / history recording.
TimelineCelTransform normalizeTimelineCelTransform(
  TimelineCelTransform transform,
) {
  return TimelineCelTransform(
    positionX: transform.positionX,
    positionY: transform.positionY,
    scaleX: transform.scaleX,
    scaleY: transform.scaleY,
    rotationDegrees: transform.rotationDegrees,
  );
}

/// Returns the composition center for a layer: the center of the layer's
/// own composition, or the center of the source composition for nested
/// composition layers. Falls back to the layer's own anchor when no
/// project snapshot is available or no matching composition is found.
(double, double) defaultTimelineLayerAnchor({
  required EngineLayerSnapshot layer,
  required EngineProjectSnapshot? projectSnapshot,
}) {
  if (projectSnapshot == null) {
    return (layer.anchorX, layer.anchorY);
  }
  if (layer.kind == EngineLayerKind.composition &&
      layer.sourceCompositionId > 0) {
    for (final composition in projectSnapshot.compositions) {
      if (composition.id == layer.sourceCompositionId) {
        return (composition.width * 0.5, composition.height * 0.5);
      }
    }
  }
  for (final composition in projectSnapshot.compositions) {
    if (composition.id == layer.compositionId) {
      return (composition.width * 0.5, composition.height * 0.5);
    }
  }
  return (layer.anchorX, layer.anchorY);
}

/// Resets a layer to identity: anchored at the composition center, no
/// translation, no rotation, no scale, full opacity. The anchor comes
/// from [defaultTimelineLayerAnchor].
TimelineLayerProperties defaultTimelineLayerPropertiesForLayer(
  EngineLayerSnapshot layer, {
  required EngineProjectSnapshot? projectSnapshot,
}) {
  final (anchorX, anchorY) = defaultTimelineLayerAnchor(
    layer: layer,
    projectSnapshot: projectSnapshot,
  );
  return TimelineLayerProperties(
    anchorX: anchorX,
    anchorY: anchorY,
    positionX: 0,
    positionY: 0,
    scaleX: 1,
    scaleY: 1,
    rotationDegrees: 0,
    opacity: 1,
  );
}

/// Maps a [TimelineTransformTarget] (timeline UI) to the matching
/// [ViewportTransformTarget] (viewport transform tool).
ViewportTransformTarget viewportTransformTargetForTimelineTarget(
  TimelineTransformTarget target,
) {
  return switch (target) {
    TimelineTransformTarget.layer => ViewportTransformTarget.layer,
    TimelineTransformTarget.cel => ViewportTransformTarget.cel,
  };
}

/// Capitalizes the first character of [value]. Returns [value] unchanged
/// when empty.
String capitalizeTimelineOperationLabel(String value) {
  if (value.isEmpty) {
    return value;
  }
  return '${value[0].toUpperCase()}${value.substring(1)}';
}
