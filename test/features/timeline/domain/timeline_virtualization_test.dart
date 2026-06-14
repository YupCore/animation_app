import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  EngineAnimationKeyframeSnapshot keyframe({
    required int layerId,
    required EngineAnimatedPropertyDomain domain,
    required int slotIndex,
    required int componentIndex,
    required int frameIndex,
    required double value,
    EngineAnimationInterpolationMode interpolation =
        EngineAnimationInterpolationMode.linear,
    double inTangentSlope = 0,
    double outTangentSlope = 0,
    double inTangentFrameDelta = 0,
    double outTangentFrameDelta = 0,
  }) {
    return EngineAnimationKeyframeSnapshot(
      compositionId: 1,
      layerId: layerId,
      domain: domain,
      slotIndex: slotIndex,
      componentIndex: componentIndex,
      frameIndex: frameIndex,
      value: value,
      interpolation: interpolation,
      inTangentMode: EngineAnimationTangentMode.auto,
      outTangentMode: EngineAnimationTangentMode.auto,
      inTangentSlope: inTangentSlope,
      outTangentSlope: outTangentSlope,
      inTangentFrameDelta: inTangentFrameDelta,
      outTangentFrameDelta: outTangentFrameDelta,
    );
  }

  EngineAnimatedPropertyChannelSnapshot channel({
    required int layerId,
    required EngineAnimatedPropertyDomain domain,
    required int slotIndex,
    required int componentIndex,
    required List<EngineAnimationKeyframeSnapshot> keyframes,
  }) {
    return EngineAnimatedPropertyChannelSnapshot(
      compositionId: 1,
      layerId: layerId,
      domain: domain,
      slotIndex: slotIndex,
      componentIndex: componentIndex,
      keyframes: keyframes,
    );
  }

  EngineLayerSnapshot layer({
    int id = 5,
    double positionX = 0,
    double positionY = 0,
    double opacity = 1,
  }) {
    return EngineLayerSnapshot(
      compositionId: 1,
      id: id,
      order: 0,
      kind: EngineLayerKind.raster,
      name: 'Paint $id',
      visible: true,
      locked: false,
      fxCount: 0,
      sourceCompositionId: 0,
      positionX: positionX,
      positionY: positionY,
      opacity: opacity,
    );
  }

  group('timeline virtualization', () {
    test(
      'animated properties include effect groups after transform properties',
      () {
        final groups = [
          EngineAnimatedPropertyGroupSnapshot(
            compositionId: 1,
            layerId: 5,
            domain: EngineAnimatedPropertyDomain.layerTransform,
            slotIndex: TimelineTransformPropertyId.position.slotIndex,
            channels: [
              channel(
                layerId: 5,
                domain: EngineAnimatedPropertyDomain.layerTransform,
                slotIndex: TimelineTransformPropertyId.position.slotIndex,
                componentIndex: 0,
                keyframes: [
                  keyframe(
                    layerId: 5,
                    domain: EngineAnimatedPropertyDomain.layerTransform,
                    slotIndex: TimelineTransformPropertyId.position.slotIndex,
                    componentIndex: 0,
                    frameIndex: 0,
                    value: 10,
                  ),
                ],
              ),
            ],
          ),
          EngineAnimatedPropertyGroupSnapshot(
            compositionId: 1,
            layerId: 5,
            domain: EngineAnimatedPropertyDomain.layerEffectParameter,
            slotIndex: 0,
            channels: [
              channel(
                layerId: 5,
                domain: EngineAnimatedPropertyDomain.layerEffectParameter,
                slotIndex: 0,
                componentIndex: 0,
                keyframes: [
                  keyframe(
                    layerId: 5,
                    domain: EngineAnimatedPropertyDomain.layerEffectParameter,
                    slotIndex: 0,
                    componentIndex: 0,
                    frameIndex: 0,
                    value: 1,
                  ),
                ],
              ),
            ],
          ),
        ];

        expect(timelineAnimatedPropertiesForGroups(groups: groups).toList(), [
          TimelineTransformPropertyId.position.animatedProperty,
          TimelineAnimatedPropertyId.fromEffectParameter(
            slotIndex: 0,
            componentIndex: 0,
          ),
        ]);
      },
    );

    test('graph channel discovery exposes effect parameter components', () {
      final groups = [
        EngineAnimatedPropertyGroupSnapshot(
          compositionId: 1,
          layerId: 5,
          domain: EngineAnimatedPropertyDomain.layerEffectParameter,
          slotIndex: 0,
          channels: [
            channel(
              layerId: 5,
              domain: EngineAnimatedPropertyDomain.layerEffectParameter,
              slotIndex: 0,
              componentIndex: 0,
              keyframes: [
                keyframe(
                  layerId: 5,
                  domain: EngineAnimatedPropertyDomain.layerEffectParameter,
                  slotIndex: 0,
                  componentIndex: 0,
                  frameIndex: 0,
                  value: 1,
                ),
              ],
            ),
            channel(
              layerId: 5,
              domain: EngineAnimatedPropertyDomain.layerEffectParameter,
              slotIndex: 0,
              componentIndex: 2,
              keyframes: [
                keyframe(
                  layerId: 5,
                  domain: EngineAnimatedPropertyDomain.layerEffectParameter,
                  slotIndex: 0,
                  componentIndex: 2,
                  frameIndex: 12,
                  value: 0.5,
                ),
              ],
            ),
          ],
        ),
      ];

      expect(
        timelineGraphChannelAddresses(layerId: 5, groups: groups).toList(),
        [
          TimelineGraphChannelAddress(
            layerId: 5,
            propertyId: TimelineAnimatedPropertyId.fromEffectParameter(
              slotIndex: 0,
              componentIndex: 0,
            ),
            componentIndex: 0,
          ),
          TimelineGraphChannelAddress(
            layerId: 5,
            propertyId: TimelineAnimatedPropertyId.fromEffectParameter(
              slotIndex: 0,
              componentIndex: 2,
            ),
            componentIndex: 2,
          ),
        ],
      );
    });

    test(
      'bezier evaluation clamps explicit handle frame distance to segment bounds',
      () {
        final defaultHandleValue = timelineEvaluateChannelValueAtFrame([
          keyframe(
            layerId: 5,
            domain: EngineAnimatedPropertyDomain.layerTransform,
            slotIndex: TimelineTransformPropertyId.position.slotIndex,
            componentIndex: 0,
            frameIndex: 0,
            value: 0,
            interpolation: EngineAnimationInterpolationMode.manualBezier,
            outTangentSlope: 8,
          ),
          keyframe(
            layerId: 5,
            domain: EngineAnimatedPropertyDomain.layerTransform,
            slotIndex: TimelineTransformPropertyId.position.slotIndex,
            componentIndex: 0,
            frameIndex: 12,
            value: 12,
            interpolation: EngineAnimationInterpolationMode.manualBezier,
            inTangentSlope: 0,
          ),
        ], 6);
        final weightedHandleValue = timelineEvaluateChannelValueAtFrame([
          keyframe(
            layerId: 5,
            domain: EngineAnimatedPropertyDomain.layerTransform,
            slotIndex: TimelineTransformPropertyId.position.slotIndex,
            componentIndex: 0,
            frameIndex: 0,
            value: 0,
            interpolation: EngineAnimationInterpolationMode.manualBezier,
            outTangentSlope: 8,
            outTangentFrameDelta: 1,
          ),
          keyframe(
            layerId: 5,
            domain: EngineAnimatedPropertyDomain.layerTransform,
            slotIndex: TimelineTransformPropertyId.position.slotIndex,
            componentIndex: 0,
            frameIndex: 12,
            value: 12,
            interpolation: EngineAnimationInterpolationMode.manualBezier,
            inTangentSlope: 0,
          ),
        ], 6);
        final backwardHandleValue = timelineEvaluateChannelValueAtFrame([
          keyframe(
            layerId: 5,
            domain: EngineAnimatedPropertyDomain.layerTransform,
            slotIndex: TimelineTransformPropertyId.position.slotIndex,
            componentIndex: 0,
            frameIndex: 0,
            value: 0,
            interpolation: EngineAnimationInterpolationMode.manualBezier,
            outTangentSlope: 8,
            outTangentFrameDelta: -3,
          ),
          keyframe(
            layerId: 5,
            domain: EngineAnimatedPropertyDomain.layerTransform,
            slotIndex: TimelineTransformPropertyId.position.slotIndex,
            componentIndex: 0,
            frameIndex: 12,
            value: 12,
            interpolation: EngineAnimationInterpolationMode.manualBezier,
            inTangentSlope: 0,
          ),
        ], 6);
        final mirroredHandleValue = timelineEvaluateChannelValueAtFrame([
          keyframe(
            layerId: 5,
            domain: EngineAnimatedPropertyDomain.layerTransform,
            slotIndex: TimelineTransformPropertyId.position.slotIndex,
            componentIndex: 0,
            frameIndex: 0,
            value: 0,
            interpolation: EngineAnimationInterpolationMode.manualBezier,
            outTangentSlope: 8,
            outTangentFrameDelta: 3,
          ),
          keyframe(
            layerId: 5,
            domain: EngineAnimatedPropertyDomain.layerTransform,
            slotIndex: TimelineTransformPropertyId.position.slotIndex,
            componentIndex: 0,
            frameIndex: 12,
            value: 12,
            interpolation: EngineAnimationInterpolationMode.manualBezier,
            inTangentSlope: 0,
          ),
        ], 6);
        final oversizedHandleValue = timelineEvaluateChannelValueAtFrame([
          keyframe(
            layerId: 5,
            domain: EngineAnimatedPropertyDomain.layerTransform,
            slotIndex: TimelineTransformPropertyId.position.slotIndex,
            componentIndex: 0,
            frameIndex: 0,
            value: 0,
            interpolation: EngineAnimationInterpolationMode.manualBezier,
            outTangentSlope: 8,
            outTangentFrameDelta: 30,
          ),
          keyframe(
            layerId: 5,
            domain: EngineAnimatedPropertyDomain.layerTransform,
            slotIndex: TimelineTransformPropertyId.position.slotIndex,
            componentIndex: 0,
            frameIndex: 12,
            value: 12,
            interpolation: EngineAnimationInterpolationMode.manualBezier,
            inTangentSlope: 0,
          ),
        ], 6);

        expect(defaultHandleValue, isNot(closeTo(weightedHandleValue, 0.0001)));
        expect(backwardHandleValue, closeTo(mirroredHandleValue, 0.0001));
        expect(oversizedHandleValue.isFinite, isTrue);
        expect(
          oversizedHandleValue,
          isNot(closeTo(defaultHandleValue, 0.0001)),
        );
        expect(
          timelineBezierSegmentGeometry(
            keyframe(
              layerId: 5,
              domain: EngineAnimatedPropertyDomain.layerTransform,
              slotIndex: TimelineTransformPropertyId.position.slotIndex,
              componentIndex: 0,
              frameIndex: 0,
              value: 0,
              outTangentFrameDelta: -3,
            ),
            keyframe(
              layerId: 5,
              domain: EngineAnimatedPropertyDomain.layerTransform,
              slotIndex: TimelineTransformPropertyId.position.slotIndex,
              componentIndex: 0,
              frameIndex: 12,
              value: 12,
            ),
          ).outFrameDelta,
          3,
        );
        expect(
          timelineBezierSegmentGeometry(
            keyframe(
              layerId: 5,
              domain: EngineAnimatedPropertyDomain.layerTransform,
              slotIndex: TimelineTransformPropertyId.position.slotIndex,
              componentIndex: 0,
              frameIndex: 0,
              value: 0,
              outTangentFrameDelta: 30,
            ),
            keyframe(
              layerId: 5,
              domain: EngineAnimatedPropertyDomain.layerTransform,
              slotIndex: TimelineTransformPropertyId.position.slotIndex,
              componentIndex: 0,
              frameIndex: 12,
              value: 12,
            ),
          ).outFrameDelta,
          12,
        );
      },
    );

    test('sampled layer properties prefer animated active-frame values', () {
      final groups = [
        EngineAnimatedPropertyGroupSnapshot(
          compositionId: 1,
          layerId: 5,
          domain: EngineAnimatedPropertyDomain.layerTransform,
          slotIndex: TimelineTransformPropertyId.position.slotIndex,
          channels: [
            channel(
              layerId: 5,
              domain: EngineAnimatedPropertyDomain.layerTransform,
              slotIndex: TimelineTransformPropertyId.position.slotIndex,
              componentIndex: 0,
              keyframes: [
                keyframe(
                  layerId: 5,
                  domain: EngineAnimatedPropertyDomain.layerTransform,
                  slotIndex: TimelineTransformPropertyId.position.slotIndex,
                  componentIndex: 0,
                  frameIndex: 2,
                  value: 10,
                ),
                keyframe(
                  layerId: 5,
                  domain: EngineAnimatedPropertyDomain.layerTransform,
                  slotIndex: TimelineTransformPropertyId.position.slotIndex,
                  componentIndex: 0,
                  frameIndex: 6,
                  value: 30,
                ),
              ],
            ),
          ],
        ),
        EngineAnimatedPropertyGroupSnapshot(
          compositionId: 1,
          layerId: 5,
          domain: EngineAnimatedPropertyDomain.layerOpacity,
          slotIndex: TimelineTransformPropertyId.opacity.slotIndex,
          channels: [
            channel(
              layerId: 5,
              domain: EngineAnimatedPropertyDomain.layerOpacity,
              slotIndex: TimelineTransformPropertyId.opacity.slotIndex,
              componentIndex: 0,
              keyframes: [
                keyframe(
                  layerId: 5,
                  domain: EngineAnimatedPropertyDomain.layerOpacity,
                  slotIndex: TimelineTransformPropertyId.opacity.slotIndex,
                  componentIndex: 0,
                  frameIndex: 0,
                  value: 1,
                ),
                keyframe(
                  layerId: 5,
                  domain: EngineAnimatedPropertyDomain.layerOpacity,
                  slotIndex: TimelineTransformPropertyId.opacity.slotIndex,
                  componentIndex: 0,
                  frameIndex: 6,
                  value: 0.5,
                ),
              ],
            ),
          ],
        ),
      ];

      final sampled = timelineSampleLayerProperties(
        layer: layer(positionX: 99, positionY: 12, opacity: 1),
        groups: groups,
        frameIndex: 6,
      );

      expect(sampled.positionX, 30);
      expect(sampled.positionY, 12);
      expect(sampled.opacity, 0.5);
    });
  });
}
