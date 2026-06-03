import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';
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
  }) {
    return EngineAnimationKeyframeSnapshot(
      compositionId: 1,
      layerId: layerId,
      domain: domain,
      slotIndex: slotIndex,
      componentIndex: componentIndex,
      frameIndex: frameIndex,
      value: value,
      interpolation: EngineAnimationInterpolationMode.linear,
      inTangentMode: EngineAnimationTangentMode.auto,
      outTangentMode: EngineAnimationTangentMode.auto,
      inTangentSlope: 0,
      outTangentSlope: 0,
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
          const TimelineAnimatedPropertyId(
            label: 'Effect 1',
            domain: EngineAnimatedPropertyDomain.layerEffectParameter,
            slotIndex: 0,
            componentCount: 4,
            componentLabels: ['P1', 'P2', 'P3', 'P4'],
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

      const propertyId = TimelineAnimatedPropertyId(
        label: 'Effect 1',
        domain: EngineAnimatedPropertyDomain.layerEffectParameter,
        slotIndex: 0,
        componentCount: 4,
        componentLabels: ['P1', 'P2', 'P3', 'P4'],
      );

      expect(
        timelineGraphChannelAddresses(layerId: 5, groups: groups).toList(),
        const [
          TimelineGraphChannelAddress(
            layerId: 5,
            propertyId: propertyId,
            componentIndex: 0,
          ),
          TimelineGraphChannelAddress(
            layerId: 5,
            propertyId: propertyId,
            componentIndex: 2,
          ),
        ],
      );
    });
  });
}
