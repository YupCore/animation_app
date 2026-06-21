import 'dart:async';
import 'dart:typed_data';

import 'package:animation_app/features/editor_shell/application/editor_preferences_controller.dart';
import 'package:animation_app/features/editor_shell/application/editor_history_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_preferences_models.dart';
import 'package:animation_app/features/timeline/application/timeline_graph_controller.dart';
import 'package:animation_app/features/timeline/application/playback/timeline_playback_driver.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_graph_edit.dart';
import 'package:animation_app/features/timeline/domain/timeline_graph_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/features/viewport/domain/viewport_transform_tool.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_effect_animation.dart';
import 'package:animation_app/shared/engine/engine_presentation_status.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';

import '../../../test_helpers/timeline_test_accessors.dart';

void main() {
  TestWidgetsFlutterBinding.ensureInitialized();

  test(
    'refreshActiveCompositionLayers reads native rows for active comp',
    () async {
      final fakeEngine = _TimelineEngineService(layers: [_layer(id: 10)]);
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );

      await container
          .read(timelinePanelControllerProvider.notifier)
          .refreshActiveCompositionLayers();

      final state = container.read(timelinePanelControllerProvider);
      expect(fakeEngine.layerQueries, [1]);
      expect(fakeEngine.timelineQueries, [1]);
      expect(state.activeCompositionId, 1);
      expect(state.activeLayerId, 10);
      expect(state.durationFrames, 600);
      expect(state.layers, [_layer(id: 10)]);
      expect(state.errorMessage, isNull);
    },
  );

  test(
    'revealAnimatedPropertiesForActiveLayer expands layer and selects current key',
    () async {
      final layer = _layer(id: 12);
      final animatedGroups = [
        _animatedGroup(
          layerId: 12,
          propertyId: TimelineTransformPropertyId.position,
          valuesByFrame: const {
            5: [120, 240],
            9: [180, 300],
          },
        ),
      ];
      final fakeEngine = _TimelineEngineService(layers: [layer])
        ..activeFrame = 5;
      fakeEngine.animatedPropertyGroupOverrides[12] = animatedGroups;
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [layer],
        ),
        timeline: _timelineWithAnimatedGroups(
          activeLayerId: 12,
          activeFrame: 5,
          animatedPropertyGroups: animatedGroups,
        ),
      );

      controller.revealAnimatedPropertiesForActiveLayer();

      final state = container.read(timelinePanelControllerProvider);
      expect(state.expandedLayerIds, {12});
      expect(state.expandedTransformLayerIds, {12});
      expect(
        timelineSelectionState(container).primaryProperty,
        TimelineAnimatedPropertySelection(
          layerId: 12,
          propertyId: TimelineTransformPropertyId.position.animatedProperty,
        ),
      );
      expect(timelineSelectionState(container).selectedKeyframes, {
        TimelineKeyframeSelection(
          layerId: 12,
          propertyId: TimelineTransformPropertyId.position.animatedProperty,
          frameIndex: 5,
        ),
      });
    },
  );

  test(
    'togglePropertyAnimationForLayer and current-frame key toggles round-trip with undo',
    () async {
      final layer = _layer(id: 12, positionX: 14, positionY: 18);
      final fakeEngine = _TimelineEngineService(layers: [layer])
        ..activeFrame = 3;
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [layer],
        ),
        timeline: _timelineWithAnimatedGroups(
          activeLayerId: 12,
          activeFrame: 3,
        ),
      );

      await controller.togglePropertyAnimationForLayer(
        layer: layer,
        propertyId: TimelineTransformPropertyId.position,
      );

      var state = container.read(timelinePanelControllerProvider);
      var groups = state.animatedPropertyGroupsByLayerId[12] ?? const [];
      expect(
        timelinePropertyHasKeyAtFrame(
          groups: groups,
          propertyId: TimelineTransformPropertyId.position.animatedProperty,
          frameIndex: 3,
        ),
        isTrue,
      );
      expect(
        timelineSelectionState(container).primaryProperty,
        TimelineAnimatedPropertySelection(
          layerId: 12,
          propertyId: TimelineTransformPropertyId.position.animatedProperty,
        ),
      );
      expect(timelineSelectionState(container).selectedKeyframes, {
        TimelineKeyframeSelection(
          layerId: 12,
          propertyId: TimelineTransformPropertyId.position.animatedProperty,
          frameIndex: 3,
        ),
      });

      timelineSelectionController(container).selectProperty(
        layerId: 12,
        propertyId: TimelineTransformPropertyId.position.animatedProperty,
      );
      state = container.read(timelinePanelControllerProvider);
      expect(timelineSelectionState(container).selectedKeyframes, isEmpty);

      await controller.togglePropertyKeyAtCurrentFrame(
        layer: layer,
        propertyId: TimelineTransformPropertyId.position.animatedProperty,
      );

      state = container.read(timelinePanelControllerProvider);
      groups = state.animatedPropertyGroupsByLayerId[12] ?? const [];
      expect(
        timelinePropertyHasKeyAtFrame(
          groups: groups,
          propertyId: TimelineTransformPropertyId.position.animatedProperty,
          frameIndex: 3,
        ),
        isFalse,
      );
      expect(timelineSelectionState(container).selectedKeyframes, isEmpty);

      await container.read(editorHistoryControllerProvider.notifier).undo();

      state = container.read(timelinePanelControllerProvider);
      groups = state.animatedPropertyGroupsByLayerId[12] ?? const [];
      expect(
        timelinePropertyHasKeyAtFrame(
          groups: groups,
          propertyId: TimelineTransformPropertyId.position.animatedProperty,
          frameIndex: 3,
        ),
        isTrue,
      );
      expect(
        timelineSelectionState(container).primaryProperty,
        TimelineAnimatedPropertySelection(
          layerId: 12,
          propertyId: TimelineTransformPropertyId.position.animatedProperty,
        ),
      );
      expect(timelineSelectionState(container).selectedKeyframes, {
        TimelineKeyframeSelection(
          layerId: 12,
          propertyId: TimelineTransformPropertyId.position.animatedProperty,
          frameIndex: 3,
        ),
      });
    },
  );

  test(
    'audio properties can enable animation and add a current-frame key',
    () async {
      final layer = _layer(
        id: 12,
        kind: EngineLayerKind.audio,
        audioMuted: true,
      );
      final fakeEngine = _TimelineEngineService(layers: [layer])
        ..activeFrame = 7;
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [layer],
        ),
        timeline: _timelineWithAnimatedGroups(
          activeLayerId: 12,
          activeFrame: 7,
        ),
      );

      await controller.togglePropertyKeyAtCurrentFrame(
        layer: layer,
        propertyId: TimelineAnimatedPropertyId.fromAudio(slotIndex: 2),
      );

      final groups =
          container
              .read(timelinePanelControllerProvider)
              .animatedPropertyGroupsByLayerId[12] ??
          const [];
      expect(
        timelinePropertyIsAnimated(
          groups: groups,
          propertyId: TimelineAnimatedPropertyId.fromAudio(slotIndex: 2),
        ),
        isTrue,
      );
      expect(
        timelinePropertyHasKeyAtFrame(
          groups: groups,
          propertyId: TimelineAnimatedPropertyId.fromAudio(slotIndex: 2),
          frameIndex: 7,
        ),
        isTrue,
      );
      expect(
        timelineSelectionState(container).primaryProperty,
        TimelineAnimatedPropertySelection(
          layerId: 12,
          propertyId: TimelineAnimatedPropertyId.fromAudio(slotIndex: 2),
        ),
      );
    },
  );

  test(
    'effect properties can enable animation and toggle a current-frame key',
    () async {
      final layer = _layer(id: 12, fxCount: 1);
      final effectStack = EngineLayerEffectStackSnapshot(
        compositionId: 1,
        layerId: 12,
        effects: const [
          EngineLayerEffectSnapshot(
            compositionId: 1,
            layerId: 12,
            effectInstanceId: 900,
            orderIndex: 0,
            effectId: 'app.effects.offset',
            effectVersion: '1.0.0',
            enabled: true,
            parameters: {
              'center': [0.25, 0.75],
            },
          ),
        ],
      );
      const effectPackage = EngineEffectPackageInfo(
        id: 'app.effects.offset',
        version: '1.0.0',
        name: 'Offset',
        description: null,
        category: 'Distort',
        tags: ['offset'],
        thumbnailRef: null,
        boundsExpansionPx: 0,
        timeDependent: false,
        parameterGroups: [
          EngineEffectParameterGroup(
            id: 'main',
            label: 'Main',
            parameters: [
              EngineEffectParameter(
                id: 'center',
                type: 'vec2',
                label: 'Center',
                defaultValue: [0.0, 0.0],
                min: 0,
                max: 1,
                step: 0.01,
                choices: [],
                animatable: true,
                enabledWhen: null,
              ),
            ],
          ),
        ],
        parameterGroupCount: 1,
        programCount: 1,
        operationCount: 1,
      );
      final propertyId = buildEffectAnimatedPropertyDescriptors(
        stack: effectStack,
        packagesById: {effectPackage.id: effectPackage},
      ).single.propertyId;
      final fakeEngine = _TimelineEngineService(layers: [layer])
        ..activeFrame = 7;
      fakeEngine.effectStacksByLayerId[12] = effectStack;
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [layer],
        ),
        timeline: _timelineWithAnimatedGroups(
          activeLayerId: 12,
          activeFrame: 7,
        ),
        effectStacksByLayerId: {12: effectStack},
        effectPackagesById: {effectPackage.id: effectPackage},
      );

      await controller.toggleAnimatedPropertyForLayer(
        layer: layer,
        propertyId: propertyId,
      );

      var groups =
          container
              .read(timelinePanelControllerProvider)
              .animatedPropertyGroupsByLayerId[12] ??
          const [];
      expect(
        timelinePropertyIsAnimated(groups: groups, propertyId: propertyId),
        isTrue,
      );
      expect(
        timelinePropertyHasKeyAtFrame(
          groups: groups,
          propertyId: propertyId,
          frameIndex: 7,
        ),
        isTrue,
      );

      await controller.togglePropertyKeyAtCurrentFrame(
        layer: layer,
        propertyId: propertyId,
      );

      groups =
          container
              .read(timelinePanelControllerProvider)
              .animatedPropertyGroupsByLayerId[12] ??
          const [];
      expect(
        timelinePropertyIsAnimated(groups: groups, propertyId: propertyId),
        isFalse,
      );
      expect(
        timelinePropertyHasKeyAtFrame(
          groups: groups,
          propertyId: propertyId,
          frameIndex: 7,
        ),
        isFalse,
      );
    },
  );

  test(
    'shift-range key selection spans the property from anchor to target',
    () async {
      final layer = _layer(id: 12);
      final animatedGroups = [
        _animatedGroup(
          layerId: 12,
          propertyId: TimelineTransformPropertyId.position,
          valuesByFrame: const {
            2: [10, 20],
            4: [15, 25],
            6: [30, 40],
          },
        ),
      ];
      final fakeEngine = _TimelineEngineService(layers: [layer])
        ..activeFrame = 2;
      fakeEngine.animatedPropertyGroupOverrides[12] = animatedGroups;
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [layer],
        ),
        timeline: _timelineWithAnimatedGroups(
          activeLayerId: 12,
          activeFrame: 2,
          animatedPropertyGroups: animatedGroups,
        ),
      );

      await timelineSelectionController(container).selectKeyframe(
        layer: layer,
        propertyId: TimelineTransformPropertyId.position.animatedProperty,
        frameIndex: 2,
      );
      await timelineSelectionController(container).selectKeyframe(
        layer: layer,
        propertyId: TimelineTransformPropertyId.position.animatedProperty,
        frameIndex: 6,
        range: true,
      );
      expect(timelineSelectionState(container).selectedKeyframes, {
        TimelineKeyframeSelection(
          layerId: 12,
          propertyId: TimelineTransformPropertyId.position.animatedProperty,
          frameIndex: 2,
        ),
        TimelineKeyframeSelection(
          layerId: 12,
          propertyId: TimelineTransformPropertyId.position.animatedProperty,
          frameIndex: 4,
        ),
        TimelineKeyframeSelection(
          layerId: 12,
          propertyId: TimelineTransformPropertyId.position.animatedProperty,
          frameIndex: 6,
        ),
      });
    },
  );

  test(
    'selected keyframes can move copy paste and delete as one property selection',
    () async {
      final layer = _layer(id: 12);
      final animatedGroups = [
        _animatedGroup(
          layerId: 12,
          propertyId: TimelineTransformPropertyId.position,
          valuesByFrame: const {
            2: [10, 20],
            6: [30, 40],
          },
        ),
      ];
      final fakeEngine = _TimelineEngineService(layers: [layer])
        ..activeFrame = 2;
      fakeEngine.animatedPropertyGroupOverrides[12] = animatedGroups;
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [layer],
        ),
        timeline: _timelineWithAnimatedGroups(
          activeLayerId: 12,
          activeFrame: 2,
          animatedPropertyGroups: animatedGroups,
        ),
      );

      await timelineSelectionController(container).selectKeyframe(
        layer: layer,
        propertyId: TimelineTransformPropertyId.position.animatedProperty,
        frameIndex: 2,
      );
      await container
          .read(timelineGraphControllerProvider.notifier)
          .applyGraphEdit(
            TimelineGraphEditTransaction(
              selection: timelineSelectionState(container),
              operation: const TimelineGraphMoveOperation(
                timeDeltaUnits: 2 * engineAnimationTimeUnitsPerFrame,
              ),
            ),
          );

      var state = container.read(timelinePanelControllerProvider);
      var groups = state.animatedPropertyGroupsByLayerId[12] ?? const [];
      expect(timelineSelectionState(container).selectedKeyframes, {
        TimelineKeyframeSelection(
          layerId: 12,
          propertyId: TimelineTransformPropertyId.position.animatedProperty,
          frameIndex: 4,
        ),
      });
      expect(
        timelinePropertyHasKeyAtFrame(
          groups: groups,
          propertyId: TimelineTransformPropertyId.position.animatedProperty,
          frameIndex: 4,
        ),
        isTrue,
      );

      await container
          .read(timelineGraphControllerProvider.notifier)
          .copySelectedKeyframesToClipboard();
      state = container.read(timelinePanelControllerProvider);
      expect(timelineSelectionState(container).keyframeClipboard, hasLength(2));
      await controller.setActiveFrame(10);
      await container
          .read(timelineGraphControllerProvider.notifier)
          .applyGraphEdit(
            TimelineGraphEditTransaction(
              selection: timelineSelectionState(container),
              operation: TimelineGraphPasteOperation(
                clipboard: timelineSelectionState(container).keyframeClipboard,
                anchorFrame: 10,
                label: 'Paste Keyframes',
              ),
            ),
          );

      state = container.read(timelinePanelControllerProvider);
      groups = state.animatedPropertyGroupsByLayerId[12] ?? const [];
      expect(timelineSelectionState(container).selectedKeyframes, {
        TimelineKeyframeSelection(
          layerId: 12,
          propertyId: TimelineTransformPropertyId.position.animatedProperty,
          frameIndex: 10,
        ),
      });
      expect(
        timelinePropertyHasKeyAtFrame(
          groups: groups,
          propertyId: TimelineTransformPropertyId.position.animatedProperty,
          frameIndex: 10,
        ),
        isTrue,
      );

      await container
          .read(timelineGraphControllerProvider.notifier)
          .applyGraphEdit(
            TimelineGraphEditTransaction(
              selection: timelineSelectionState(container),
              operation: const TimelineGraphDeleteOperation(),
            ),
          );

      state = container.read(timelinePanelControllerProvider);
      groups = state.animatedPropertyGroupsByLayerId[12] ?? const [];
      expect(timelineSelectionState(container).selectedKeyframes, isEmpty);
      expect(
        timelinePropertyHasKeyAtFrame(
          groups: groups,
          propertyId: TimelineTransformPropertyId.position.animatedProperty,
          frameIndex: 10,
        ),
        isFalse,
      );
      expect(
        timelinePropertyHasKeyAtFrame(
          groups: groups,
          propertyId: TimelineTransformPropertyId.position.animatedProperty,
          frameIndex: 4,
        ),
        isTrue,
      );

      await container.read(editorHistoryControllerProvider.notifier).undo();

      state = container.read(timelinePanelControllerProvider);
      groups = state.animatedPropertyGroupsByLayerId[12] ?? const [];
      expect(timelineSelectionState(container).selectedKeyframes, {
        TimelineKeyframeSelection(
          layerId: 12,
          propertyId: TimelineTransformPropertyId.position.animatedProperty,
          frameIndex: 10,
        ),
      });
      expect(
        timelinePropertyHasKeyAtFrame(
          groups: groups,
          propertyId: TimelineTransformPropertyId.position.animatedProperty,
          frameIndex: 10,
        ),
        isTrue,
      );

      await container.read(editorHistoryControllerProvider.notifier).undo();

      state = container.read(timelinePanelControllerProvider);
      groups = state.animatedPropertyGroupsByLayerId[12] ?? const [];
      expect(timelineSelectionState(container).selectedKeyframes, {
        TimelineKeyframeSelection(
          layerId: 12,
          propertyId: TimelineTransformPropertyId.position.animatedProperty,
          frameIndex: 4,
        ),
      });
      expect(
        timelinePropertyHasKeyAtFrame(
          groups: groups,
          propertyId: TimelineTransformPropertyId.position.animatedProperty,
          frameIndex: 10,
        ),
        isFalse,
      );
      expect(
        timelinePropertyHasKeyAtFrame(
          groups: groups,
          propertyId: TimelineTransformPropertyId.position.animatedProperty,
          frameIndex: 4,
        ),
        isTrue,
      );
    },
  );

  test(
    'graph key transforms update selected channel values and frames together',
    () async {
      final layer = _layer(id: 12);
      final animatedGroups = [
        _animatedGroup(
          layerId: 12,
          propertyId: TimelineTransformPropertyId.position,
          valuesByFrame: const {
            2: [10, 20],
            6: [30, 40],
          },
        ),
      ];
      final fakeEngine = _TimelineEngineService(layers: [layer])
        ..activeFrame = 2;
      fakeEngine.animatedPropertyGroupOverrides[12] = animatedGroups;
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [layer],
        ),
        timeline: _timelineWithAnimatedGroups(
          activeLayerId: 12,
          activeFrame: 2,
          animatedPropertyGroups: animatedGroups,
        ),
      );

      await timelineSelectionController(container).selectKeyframe(
        layer: layer,
        propertyId: TimelineTransformPropertyId.position.animatedProperty,
        frameIndex: 2,
      );
      await container
          .read(timelineGraphControllerProvider.notifier)
          .applyGraphEdit(
            TimelineGraphEditTransaction(
              selection: timelineSelectionState(container),
              operation: TimelineGraphMoveOperation(
                timeDeltaUnits: 2 * engineAnimationTimeUnitsPerFrame,
                valueDeltaByChannel: {
                  TimelineGraphChannelAddress(
                    layerId: 12,
                    propertyId:
                        TimelineTransformPropertyId.position.animatedProperty,
                    componentIndex: 0,
                  ): 5,
                  TimelineGraphChannelAddress(
                    layerId: 12,
                    propertyId:
                        TimelineTransformPropertyId.position.animatedProperty,
                    componentIndex: 1,
                  ): -3,
                },
              ),
            ),
          );

      final state = container.read(timelinePanelControllerProvider);
      expect(timelineSelectionState(container).selectedKeyframes, {
        TimelineKeyframeSelection(
          layerId: 12,
          propertyId: TimelineTransformPropertyId.position.animatedProperty,
          frameIndex: 4,
        ),
      });
      final groups = state.animatedPropertyGroupsByLayerId[12] ?? const [];
      final channels = timelineChannelsForProperty(
        groups: groups,
        propertyId: TimelineTransformPropertyId.position.animatedProperty,
      ).toList();
      expect(channels[0].keyframes.first.frameIndex, 4);
      expect(channels[0].keyframes.first.value, 15);
      expect(channels[1].keyframes.first.frameIndex, 4);
      expect(channels[1].keyframes.first.value, 17);
    },
  );

  test(
    'graph presets and tangent edits update interpolation metadata',
    () async {
      final layer = _layer(id: 12);
      final animatedGroups = [
        _animatedGroup(
          layerId: 12,
          propertyId: TimelineTransformPropertyId.position,
          valuesByFrame: const {
            0: [0, 10],
            2: [10, 20],
            6: [30, 40],
          },
        ),
      ];
      final fakeEngine = _TimelineEngineService(layers: [layer])
        ..activeFrame = 2;
      fakeEngine.animatedPropertyGroupOverrides[12] = animatedGroups;
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [layer],
        ),
        timeline: _timelineWithAnimatedGroups(
          activeLayerId: 12,
          activeFrame: 2,
          animatedPropertyGroups: animatedGroups,
        ),
      );

      controller.setViewMode(TimelineViewMode.graphEditor);
      container
          .read(timelineGraphControllerProvider.notifier)
          .setGraphViewState(view: TimelineGraphView.speed);
      container
          .read(timelineGraphControllerProvider.notifier)
          .setGraphViewState(selectedOnly: false);
      container
          .read(timelineGraphControllerProvider.notifier)
          .setGraphViewState(snapToFrames: false);
      await timelineSelectionController(container).selectKeyframe(
        layer: layer,
        propertyId: TimelineTransformPropertyId.position.animatedProperty,
        frameIndex: 2,
      );
      await container
          .read(timelineGraphControllerProvider.notifier)
          .applyGraphPreset(TimelineGraphPreset.easeInOut);
      await container
          .read(timelineGraphControllerProvider.notifier)
          .applyGraphEdit(
            TimelineGraphEditTransaction(
              selection: timelineSelectionState(container),
              operation: TimelineGraphTangentWriteOperation(
                channelAddress: TimelineGraphChannelAddress(
                  layerId: 12,
                  propertyId:
                      TimelineTransformPropertyId.position.animatedProperty,
                  componentIndex: 0,
                ),
                timeUnits: 2 * engineAnimationTimeUnitsPerFrame,
                inTangentMode: EngineAnimationTangentMode.manual,
                outTangentMode: EngineAnimationTangentMode.manual,
                inTangentSlope: 1.5,
                outTangentSlope: -0.25,
                inTangentFrameDelta: 0.75,
                outTangentFrameDelta: 1.25,
              ),
            ),
          );

      final state = container.read(timelinePanelControllerProvider);
      expect(state.viewMode, TimelineViewMode.graphEditor);
      expect(timelineGraphState(container).view, TimelineGraphView.speed);
      expect(timelineGraphState(container).visibility.selectedOnly, isFalse);
      expect(timelineGraphState(container).snapToFrames, isFalse);
      final groups = state.animatedPropertyGroupsByLayerId[12] ?? const [];
      final keyframe =
          timelineChannelsForProperty(
                groups: groups,
                propertyId:
                    TimelineTransformPropertyId.position.animatedProperty,
              )
              .expand((channel) => channel.keyframes)
              .firstWhere(
                (entry) =>
                    entry.interpolation ==
                        EngineAnimationInterpolationMode.manualBezier &&
                    entry.inTangentMode == EngineAnimationTangentMode.manual &&
                    entry.outTangentMode == EngineAnimationTangentMode.manual,
              );
      expect(
        keyframe.interpolation,
        EngineAnimationInterpolationMode.manualBezier,
      );
      expect(keyframe.inTangentMode, EngineAnimationTangentMode.manual);
      expect(keyframe.outTangentMode, EngineAnimationTangentMode.manual);
      expect(keyframe.inTangentSlope, 1.5);
      expect(keyframe.outTangentSlope, -0.25);
      expect(keyframe.inTangentFrameDelta, 0.75);
      expect(keyframe.outTangentFrameDelta, 1.25);

      await container
          .read(timelineGraphControllerProvider.notifier)
          .applyGraphEdit(
            TimelineGraphEditTransaction(
              selection: timelineSelectionState(container),
              operation: TimelineGraphTangentWriteOperation(
                channelAddress: TimelineGraphChannelAddress(
                  layerId: 12,
                  propertyId:
                      TimelineTransformPropertyId.position.animatedProperty,
                  componentIndex: 0,
                ),
                timeUnits: 2 * engineAnimationTimeUnitsPerFrame,
                inTangentMode: EngineAnimationTangentMode.manual,
                outTangentMode: EngineAnimationTangentMode.manual,
                inTangentSlope: 1.5,
                outTangentSlope: -0.25,
                inTangentFrameDelta: -5,
                outTangentFrameDelta: 10,
              ),
            ),
          );
      final clampedGroups =
          container
              .read(timelinePanelControllerProvider)
              .animatedPropertyGroupsByLayerId[12] ??
          const [];
      final clampedKeyframe =
          timelineChannelsForProperty(
                groups: clampedGroups,
                propertyId:
                    TimelineTransformPropertyId.position.animatedProperty,
              )
              .expand((channel) => channel.keyframes)
              .firstWhere(
                (entry) =>
                    entry.componentIndex == 0 &&
                    entry.timeUnits == 2 * engineAnimationTimeUnitsPerFrame,
              );
      expect(clampedKeyframe.inTangentFrameDelta, 2);
      expect(clampedKeyframe.outTangentFrameDelta, 4);

      await container
          .read(timelineGraphControllerProvider.notifier)
          .applyGraphEdit(
            TimelineGraphEditTransaction(
              selection: timelineSelectionState(container),
              operation: TimelineGraphTangentWriteOperation(
                channelAddress: TimelineGraphChannelAddress(
                  layerId: 12,
                  propertyId:
                      TimelineTransformPropertyId.position.animatedProperty,
                  componentIndex: 0,
                ),
                timeUnits: 2 * engineAnimationTimeUnitsPerFrame,
                inTangentMode: EngineAnimationTangentMode.manual,
                outTangentMode: EngineAnimationTangentMode.vector,
                inTangentSlope: 1.5,
                outTangentSlope: -0.25,
                inTangentFrameDelta: 0.75,
                outTangentFrameDelta: 1.25,
              ),
            ),
          );
      final vectorGroups =
          container
              .read(timelinePanelControllerProvider)
              .animatedPropertyGroupsByLayerId[12] ??
          const [];
      final vectorKeyframe =
          timelineChannelsForProperty(
                groups: vectorGroups,
                propertyId:
                    TimelineTransformPropertyId.position.animatedProperty,
              )
              .expand((channel) => channel.keyframes)
              .firstWhere(
                (entry) =>
                    entry.timeUnits == 2 * engineAnimationTimeUnitsPerFrame &&
                    entry.componentIndex == 0,
              );
      expect(vectorKeyframe.outTangentMode, EngineAnimationTangentMode.vector);
      expect(vectorKeyframe.outTangentSlope, 5);
    },
  );

  test(
    'locked layers reject keyframe and transform edits without mutation',
    () async {
      final layer = _layer(id: 12, positionX: 14, positionY: 18);
      final animatedGroups = [
        _animatedGroup(
          layerId: 12,
          propertyId: TimelineTransformPropertyId.rotation,
          valuesByFrame: const {
            2: [10],
            6: [30],
          },
        ),
      ];
      final fakeEngine = _TimelineEngineService(layers: [layer])
        ..activeFrame = 2;
      fakeEngine.animatedPropertyGroupOverrides[12] = animatedGroups;
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [layer],
        ),
        timeline: _timelineWithAnimatedGroups(
          activeLayerId: 12,
          activeFrame: 2,
          animatedPropertyGroups: animatedGroups,
        ),
      );
      controller.toggleLayerSoftLock(layer);

      await timelineSelectionController(container).selectKeyframe(
        layer: layer,
        propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
        frameIndex: 2,
      );
      await controller.togglePropertyAnimationForLayer(
        layer: layer,
        propertyId: TimelineTransformPropertyId.rotation,
      );
      await controller.togglePropertyKeyAtCurrentFrame(
        layer: layer,
        propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
      );
      await container
          .read(timelineGraphControllerProvider.notifier)
          .applyGraphEdit(
            TimelineGraphEditTransaction(
              selection: timelineSelectionState(container),
              operation: const TimelineGraphMoveOperation(
                timeDeltaUnits: 2 * engineAnimationTimeUnitsPerFrame,
              ),
            ),
          );
      await container
          .read(timelineGraphControllerProvider.notifier)
          .applyGraphEdit(
            TimelineGraphEditTransaction(
              selection: timelineSelectionState(container),
              operation: TimelineGraphMoveOperation(
                timeDeltaUnits: engineAnimationTimeUnitsPerFrame,
                valueDeltaByChannel: {
                  TimelineGraphChannelAddress(
                    layerId: 12,
                    propertyId:
                        TimelineTransformPropertyId.rotation.animatedProperty,
                    componentIndex: 0,
                  ): 5,
                },
              ),
            ),
          );
      await controller.commitExternalLayerTransform(
        compositionId: 1,
        layerId: 12,
        beforeProperties: const TimelineLayerProperties(
          anchorX: 0,
          anchorY: 0,
          positionX: 14,
          positionY: 18,
          scaleX: 1,
          scaleY: 1,
          rotationDegrees: 0,
          opacity: 1,
        ),
      );

      expect(fakeEngine.animatedPropertyGroupOverrides[12], isNotEmpty);
      expect(fakeEngine.layerPropertiesCalls, isEmpty);
    },
  );

  test(
    'soft locked layers reject user edit commands without blocking animation state',
    () async {
      final layer = _layer(id: 12, positionX: 14, positionY: 18);
      final animatedGroups = [
        _animatedGroup(
          layerId: 12,
          propertyId: TimelineTransformPropertyId.rotation,
          valuesByFrame: const {
            2: [10],
            6: [30],
          },
        ),
      ];
      final fakeEngine = _TimelineEngineService(layers: [layer])
        ..activeFrame = 2;
      fakeEngine.animatedPropertyGroupOverrides[12] = animatedGroups;
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [layer],
        ),
        timeline: _timelineWithAnimatedGroups(
          activeLayerId: 12,
          activeFrame: 2,
          animatedPropertyGroups: animatedGroups,
        ),
      );

      controller.toggleLayerSoftLock(layer);

      expect(
        timelineLayerIsEditLocked(
          container.read(timelinePanelControllerProvider),
          layer,
        ),
        isTrue,
      );
      expect(
        container
            .read(timelinePanelControllerProvider)
            .animatedPropertyGroupsByLayerId[12],
        isNotEmpty,
      );

      await timelineSelectionController(container).selectKeyframe(
        layer: layer,
        propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
        frameIndex: 2,
      );
      await controller.togglePropertyAnimationForLayer(
        layer: layer,
        propertyId: TimelineTransformPropertyId.rotation,
      );
      await controller.togglePropertyKeyAtCurrentFrame(
        layer: layer,
        propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
      );
      await container
          .read(timelineGraphControllerProvider.notifier)
          .applyGraphEdit(
            TimelineGraphEditTransaction(
              selection: timelineSelectionState(container),
              operation: const TimelineGraphMoveOperation(
                timeDeltaUnits: 2 * engineAnimationTimeUnitsPerFrame,
              ),
            ),
          );
      await controller.setLayerProperties(
        layer,
        properties: const TimelineLayerProperties(
          anchorX: 0,
          anchorY: 0,
          positionX: 40,
          positionY: 50,
          scaleX: 1,
          scaleY: 1,
          rotationDegrees: 12,
          opacity: 1,
        ),
      );
      await controller.setLayerBlendMode(
        layer,
        blendMode: EngineLayerBlendMode.multiply,
      );
      await controller.setLayerFrameRange(
        layer,
        startFrame: 4,
        endFrameExclusive: 40,
      );

      final keyframes = fakeEngine
          .animatedPropertyGroupOverrides[12]!
          .single
          .channels
          .single
          .keyframes;
      expect(keyframes.map((entry) => entry.frameIndex), [2, 6]);
      expect(fakeEngine.layerPropertiesCalls, isEmpty);
      expect(fakeEngine.blendModeCalls, isEmpty);
      expect(fakeEngine.layerFrameRangeCalls, isEmpty);
    },
  );

  test(
    'refreshActiveCompositionLayers clears rows when project is not ready',
    () async {
      final fakeEngine = _TimelineEngineService(
        initialized: true,
        projectReady: false,
        layers: [_layer(id: 10)],
      );
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 10,
          layers: [_layer(id: 10)],
        ),
      );

      await controller.refreshActiveCompositionLayers();

      final state = container.read(timelinePanelControllerProvider);
      expect(state.layers, isEmpty);
      expect(state.activeLayerId, 0);
      expect(fakeEngine.layerQueries, isEmpty);
      expect(fakeEngine.timelineQueries, isEmpty);
    },
  );

  test(
    'refreshActiveCompositionLayers clears stale rows while switching comp',
    () async {
      final layers = [
        _layer(compositionId: 1, id: 10),
        _layer(compositionId: 2, id: 20),
      ];
      final fakeEngine = _TimelineEngineService(layers: layers);
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 10,
          layers: [layers[0]],
        ),
      );
      container
          .read(viewportPanelControllerProvider.notifier)
          .applyProjectSnapshot(
            _twoCompositionSnapshot(activeCompositionId: 2),
          );

      final refresh = controller.refreshActiveCompositionLayers();
      var state = container.read(timelinePanelControllerProvider);
      expect(state.activeCompositionId, 2);
      expect(state.activeLayerId, 0);
      expect(state.layers, isEmpty);
      expect(state.inlineRenameLayerId, 0);
      expect(state.loading, isTrue);

      await refresh;

      state = container.read(timelinePanelControllerProvider);
      expect(fakeEngine.layerQueries, [2]);
      expect(fakeEngine.timelineQueries, [2]);
      expect(state.loading, isFalse);
      expect(state.layers, [layers[1]]);
    },
  );

  test(
    'applyActiveCompositionLayers clears inline rename across comps',
    () async {
      final fakeEngine = _TimelineEngineService(layers: []);
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );

      await controller.createRasterLayerAndEditName();
      expect(
        container.read(timelinePanelControllerProvider).inlineRenameLayerId,
        100,
      );

      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 2,
          activeLayerId: 100,
          layers: [_layer(compositionId: 2, id: 100)],
        ),
      );

      final state = container.read(timelinePanelControllerProvider);
      expect(state.inlineRenameLayerId, 0);
      expect(state.inlineRenameRequestId, 0);
    },
  );

  test(
    'selectLayer calls native setActiveLayer and updates active id',
    () async {
      final layer = _layer(id: 12);
      final fakeEngine = _TimelineEngineService(layers: [layer]);
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 0,
          layers: [layer],
        ),
      );

      await controller.selectLayer(layer);

      expect(fakeEngine.activeLayerCalls, [const (1, 12)]);
      expect(container.read(timelinePanelControllerProvider).activeLayerId, 12);
    },
  );

  test('setActiveFrame commits native scrub and updates state', () async {
    final fakeEngine = _TimelineEngineService(layers: [_layer(id: 12)]);
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 12,
        layers: [_layer(id: 12)],
      ),
    );

    await controller.setActiveFrame(7);

    expect(fakeEngine.activeFrameCalls, [const (1, 7)]);
    expect(container.read(timelinePanelControllerProvider).activeFrame, 7);
    expect(
      container.read(timelinePanelControllerProvider).errorMessage,
      isNull,
    );
  });

  test('stepActiveFrame moves one frame and clamps to bounds', () async {
    final fakeEngine = _TimelineEngineService(layers: [_layer(id: 12)]);
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 12,
        layers: [_layer(id: 12)],
      ),
      timeline: const EngineCompositionTimelineSnapshot(
        compositionId: 1,
        activeLayerId: 12,
        activeFrame: 0,
        durationFrames: 3,
        fpsNumerator: 60,
        fpsDenominator: 1,
        onionSkin: EngineOnionSkinSettingsSnapshot.defaults,
        rasterLayers: [],
      ),
    );

    await controller.stepActiveFrame(-1);
    await controller.stepActiveFrame(1);
    await controller.stepActiveFrame(20);

    expect(fakeEngine.activeFrameCalls, [const (1, 1), const (1, 2)]);
    expect(container.read(timelinePanelControllerProvider).activeFrame, 2);
  });

  test(
    'setActiveFrame marks commit in flight until native scrub resolves',
    () async {
      final frameCommit = Completer<void>();
      final fakeEngine = _TimelineEngineService(
        layers: [_layer(id: 12)],
        setActiveFrameCompleter: frameCommit,
      );
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [_layer(id: 12)],
        ),
      );

      final commit = controller.setActiveFrame(7);
      await Future<void>.delayed(Duration.zero);

      expect(fakeEngine.activeFrameCalls, [const (1, 7)]);
      expect(
        container
            .read(timelinePanelControllerProvider)
            .activeFrameCommitInFlight,
        isTrue,
      );
      expect(container.read(timelinePanelControllerProvider).activeFrame, 0);

      frameCommit.complete();
      await commit;

      final state = container.read(timelinePanelControllerProvider);
      expect(state.activeFrameCommitInFlight, isFalse);
      expect(state.activeFrame, 7);
    },
  );

  test('setActiveFrame preserves state when native scrub fails', () async {
    final fakeEngine = _TimelineEngineService(
      layers: [_layer(id: 12)],
      failSetActiveFrame: true,
    );
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 12,
        layers: [_layer(id: 12)],
      ),
    );

    await controller.setActiveFrame(8);

    final state = container.read(timelinePanelControllerProvider);
    expect(fakeEngine.activeFrameCalls, [const (1, 8)]);
    expect(state.activeFrame, 0);
    expect(state.activeFrameCommitInFlight, isFalse);
    expect(state.errorMessage, contains('scrub rejected'));
  });

  test('scrub coalesces preview requests to latest pending frame', () async {
    final frameCommit = Completer<void>();
    final fakeEngine = _TimelineEngineService(
      layers: [_layer(id: 12)],
      setActiveFrameCompleter: frameCommit,
    );
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 12,
        layers: [_layer(id: 12)],
      ),
    );

    controller.beginScrub();
    controller.scrubToFrame(7);
    await Future<void>.delayed(Duration.zero);
    controller.scrubToFrame(8);
    controller.scrubToFrame(9);

    expect(fakeEngine.activeFrameCalls, isEmpty);
    expect(fakeEngine.previewFrameCalls.map((call) => call.frameIndex), [7]);
    var state = container.read(timelinePanelControllerProvider);
    expect(state.activeFrame, 9);
    expect(state.activeFrameCommitInFlight, isTrue);

    controller.endScrub();
    frameCommit.complete();
    await Future<void>.delayed(Duration.zero);
    await Future<void>.delayed(Duration.zero);

    expect(fakeEngine.activeFrameCalls, isEmpty);
    expect(fakeEngine.previewFrameCalls.map((call) => call.frameIndex), [7, 9]);
    state = container.read(timelinePanelControllerProvider);
    expect(state.activeFrame, 9);
    expect(state.activeFrameCommitInFlight, isFalse);
    expect(state.playbackActive, isFalse);
    expect(state.errorMessage, isNull);
  });

  test(
    'scrub preview remains latest-wins when frame dropping is disabled',
    () async {
      final fakeEngine = _TimelineEngineService(layers: [_layer(id: 12)]);
      final container = ProviderContainer.test(
        overrides: [
          engineServiceProvider.overrideWith(() => fakeEngine),
          editorPreferencesValueProvider.overrideWithValue(
            EditorPreferences.defaults().copyWith(
              allowPreviewFrameDropping: false,
            ),
          ),
        ],
      );
      addTearDown(container.dispose);
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [_layer(id: 12)],
        ),
      );

      controller.beginScrub();
      controller.scrubToFrame(11);
      controller.endScrub();
      await Future<void>.delayed(Duration.zero);

      expect(fakeEngine.previewFrameCalls, hasLength(1));
      expect(fakeEngine.previewFrameCalls.single.frameIndex, 11);
    },
  );

  test(
    'scrub waits for playback stop before issuing preview frame seeks',
    () async {
      final stopPlayback = Completer<void>();
      final fakeEngine = _TimelineEngineService(layers: [_layer(id: 12)])
        ..setPreviewPlaybackCompleter = stopPlayback;
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      addTearDown(container.dispose);
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [_layer(id: 12)],
        ),
        timeline: const EngineCompositionTimelineSnapshot(
          compositionId: 1,
          activeLayerId: 12,
          activeFrame: 0,
          durationFrames: 60,
          fpsNumerator: 24,
          fpsDenominator: 1,
          rasterLayers: [],
        ),
      );

      controller.setPlaybackActive(true);
      await Future<void>.delayed(Duration.zero);
      expect(fakeEngine.previewPlaybackCalls, [const (1, true)]);

      controller.beginScrub();
      controller.scrubToFrame(11);
      await Future<void>.delayed(Duration.zero);

      expect(fakeEngine.previewPlaybackCalls, [
        const (1, true),
        const (1, false),
      ]);
      expect(fakeEngine.previewFrameCalls, isEmpty);
      expect(
        container
            .read(timelinePanelControllerProvider)
            .activeFrameCommitInFlight,
        isTrue,
      );

      stopPlayback.complete();
      await Future<void>.delayed(Duration.zero);
      await Future<void>.delayed(Duration.zero);

      expect(fakeEngine.previewFrameCalls, [
        (compositionId: 1, frameIndex: 11, generation: 1),
      ]);
      expect(container.read(timelinePanelControllerProvider).activeFrame, 11);
    },
  );

  test('scrub failure restores last committed frame', () async {
    final fakeEngine = _TimelineEngineService(
      layers: [_layer(id: 12)],
      failSetActiveFrame: true,
    );
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 12,
        layers: [_layer(id: 12)],
      ),
    );

    controller.beginScrub();
    controller.scrubToFrame(8);
    controller.endScrub();
    await Future<void>.delayed(Duration.zero);

    final state = container.read(timelinePanelControllerProvider);
    expect(fakeEngine.activeFrameCalls, isEmpty);
    expect(fakeEngine.previewFrameCalls.map((call) => call.frameIndex), [8]);
    expect(state.activeFrame, 0);
    expect(state.activeFrameCommitInFlight, isFalse);
    expect(state.errorMessage, contains('scrub rejected'));
  });

  test('timeline scale controls clamp and fit duration', () async {
    final fakeEngine = _TimelineEngineService(layers: [_layer(id: 12)]);
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 12,
        layers: [_layer(id: 12)],
      ),
    );

    controller.setPixelsPerFrame(100);
    expect(container.read(timelinePanelControllerProvider).pixelsPerFrame, 48);

    controller.zoomTimelineBy(0.01);
    expect(container.read(timelinePanelControllerProvider).pixelsPerFrame, 4);

    controller.fitTimelineToWidth(1200);
    expect(container.read(timelinePanelControllerProvider).pixelsPerFrame, 2);

    controller.fitTimelineToWidth(12000);
    expect(container.read(timelinePanelControllerProvider).pixelsPerFrame, 20);
  });

  test('playback starts native pump and mirrors presentation events', () async {
    final fakeEngine = _TimelineEngineService(layers: [_layer(id: 12)]);
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    final controller = container.read(timelinePanelControllerProvider.notifier);
    addTearDown(container.dispose);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 12,
        layers: [_layer(id: 12)],
      ),
      timeline: const EngineCompositionTimelineSnapshot(
        compositionId: 1,
        activeLayerId: 12,
        activeFrame: 0,
        durationFrames: 600,
        fpsNumerator: 24,
        fpsDenominator: 1,
        rasterLayers: [],
      ),
    );

    controller.setPlaybackActive(true);
    await Future<void>.delayed(Duration.zero);

    var state = container.read(timelinePanelControllerProvider);
    expect(state.playbackActive, isTrue);
    expect(state.activeFrame, 0);
    expect(fakeEngine.previewPlaybackCalls, [const (1, true)]);
    expect(
      state.previewBackPressureReason,
      PreviewBackPressureReason.renderBusy,
    );

    fakeEngine.publishPresentationEvent(
      compositionId: 1,
      frameIndex: 7,
      renderTimeUs: 2100,
      readbackTimeUs: 400,
      publishTimeUs: 30,
      contentRendered: false,
      reason: 'playback-frame',
    );
    await Future<void>.delayed(Duration.zero);
    state = container.read(timelinePanelControllerProvider);
    expect(state.activeFrame, 7);
    expect(state.lastPresentedFrame, 7);
    expect(state.previewRenderTimeUs, 2100);
    expect(state.previewReadbackTimeUs, 400);
    expect(state.previewPublishTimeUs, 30);
    expect(state.activeFrameCommitInFlightForPlayback, isFalse);
    expect(state.previewBackPressureReason, PreviewBackPressureReason.idle);

    controller.setPlaybackActive(false);
    await Future<void>.delayed(Duration.zero);
    expect(fakeEngine.previewPlaybackCalls, [
      const (1, true),
      const (1, false),
    ]);
  });

  test(
    'audio preview failure event stops playback with visible error',
    () async {
      final fakeEngine = _TimelineEngineService(layers: [_layer(id: 12)]);
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      addTearDown(container.dispose);
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [_layer(id: 12)],
        ),
        timeline: const EngineCompositionTimelineSnapshot(
          compositionId: 1,
          activeLayerId: 12,
          activeFrame: 0,
          durationFrames: 600,
          fpsNumerator: 24,
          fpsDenominator: 1,
          rasterLayers: [],
        ),
      );

      controller.setPlaybackActive(true);
      await Future<void>.delayed(Duration.zero);
      fakeEngine.publishPresentationEvent(
        compositionId: 1,
        frameIndex: 0,
        contentRendered: false,
        reason: 'audio-preview-failed',
      );
      await Future<void>.delayed(Duration.zero);

      final state = container.read(timelinePanelControllerProvider);
      expect(state.playbackActive, isFalse);
      expect(state.activeFrameCommitInFlightForPlayback, isFalse);
      expect(state.previewBackPressureReason, PreviewBackPressureReason.idle);
      expect(state.errorMessage, 'Audio preview failed to start.');
    },
  );

  test(
    'presentation events do not drive frames after playback stops',
    () async {
      final fakeEngine = _TimelineEngineService(layers: [_layer(id: 12)]);
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      addTearDown(container.dispose);
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [_layer(id: 12)],
        ),
        timeline: const EngineCompositionTimelineSnapshot(
          compositionId: 1,
          activeLayerId: 12,
          activeFrame: 0,
          durationFrames: 60,
          fpsNumerator: 24,
          fpsDenominator: 1,
          rasterLayers: [],
        ),
      );

      controller.setPlaybackActive(true);
      await Future<void>.delayed(Duration.zero);
      controller.setPlaybackActive(false);
      await Future<void>.delayed(Duration.zero);
      fakeEngine.publishPresentationEvent(compositionId: 1, frameIndex: 9);
      await Future<void>.delayed(Duration.zero);

      final state = container.read(timelinePanelControllerProvider);
      expect(state.activeFrame, 0);
      expect(state.lastPresentedFrame, 9);
    },
  );

  test('presentation events from other compositions are ignored', () async {
    final fakeEngine = _TimelineEngineService(layers: [_layer(id: 12)]);
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    addTearDown(container.dispose);
    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 12,
        layers: [_layer(id: 12)],
      ),
      timeline: const EngineCompositionTimelineSnapshot(
        compositionId: 1,
        activeLayerId: 12,
        activeFrame: 0,
        durationFrames: 60,
        fpsNumerator: 60,
        fpsDenominator: 1,
        rasterLayers: [],
      ),
    );

    controller.setPlaybackActive(true);
    await Future<void>.delayed(Duration.zero);
    fakeEngine.publishPresentationEvent(compositionId: 2, frameIndex: 15);
    await Future<void>.delayed(Duration.zero);

    final state = container.read(timelinePanelControllerProvider);
    expect(state.activeFrame, 0);
    expect(state.lastPresentedFrame, 0);
  });

  test(
    'scrubbing resumes prior playback and ignores stale playback publish',
    () async {
      final scrubCommit = Completer<void>();
      final fakeEngine = _TimelineEngineService(
        layers: [_layer(id: 12)],
        setActiveFrameCompleter: scrubCommit,
      );
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      addTearDown(container.dispose);
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [_layer(id: 12)],
        ),
        timeline: const EngineCompositionTimelineSnapshot(
          compositionId: 1,
          activeLayerId: 12,
          activeFrame: 0,
          durationFrames: 60,
          fpsNumerator: 60,
          fpsDenominator: 1,
          rasterLayers: [],
        ),
      );

      controller.setPlaybackActive(true);
      await Future<void>.delayed(Duration.zero);

      fakeEngine.setPreviewPlaybackCompleter = Completer<void>();
      controller.beginScrub();
      controller.scrubToFrame(20);
      controller.endScrub();
      await Future<void>.delayed(Duration.zero);

      expect(fakeEngine.previewPlaybackCalls, [
        const (1, true),
        const (1, false),
      ]);
      expect(fakeEngine.activeFrameCalls, isEmpty);
      expect(fakeEngine.previewFrameCalls, isEmpty);
      expect(
        container.read(timelinePanelControllerProvider).playbackActive,
        isFalse,
      );
      expect(container.read(timelinePanelControllerProvider).activeFrame, 20);

      fakeEngine.publishPresentationEvent(compositionId: 1, frameIndex: 3);
      await Future<void>.delayed(Duration.zero);
      expect(container.read(timelinePanelControllerProvider).activeFrame, 20);

      fakeEngine.setPreviewPlaybackCompleter!.complete();
      await Future<void>.delayed(Duration.zero);
      await Future<void>.delayed(Duration.zero);
      expect(fakeEngine.previewFrameCalls.map((call) => call.frameIndex), [20]);

      scrubCommit.complete();
      await Future<void>.delayed(Duration.zero);
      await Future<void>.delayed(Duration.zero);

      final state = container.read(timelinePanelControllerProvider);
      expect(state.playbackActive, isTrue);
      expect(state.activeFrame, 20);
      expect(state.activeFrameCommitInFlight, isFalse);
      expect(fakeEngine.previewPlaybackCalls, [
        const (1, true),
        const (1, false),
        const (1, true),
      ]);

      fakeEngine.publishPresentationEvent(
        compositionId: 1,
        frameIndex: 3,
        reason: 'playback-frame',
      );
      await Future<void>.delayed(Duration.zero);
      expect(container.read(timelinePanelControllerProvider).activeFrame, 20);

      fakeEngine.publishPresentationEvent(
        compositionId: 1,
        frameIndex: 20,
        reason: 'preview-frame',
      );
      await Future<void>.delayed(Duration.zero);
      expect(container.read(timelinePanelControllerProvider).activeFrame, 20);

      fakeEngine.publishPresentationEvent(
        compositionId: 1,
        frameIndex: 21,
        reason: 'playback-frame',
      );
      await Future<void>.delayed(Duration.zero);
      expect(container.read(timelinePanelControllerProvider).activeFrame, 21);
      controller.setPlaybackActive(false);
    },
  );

  test('playback stops when native start fails', () async {
    final fakeEngine = _TimelineEngineService(
      layers: [_layer(id: 12)],
      failSetActiveFrame: true,
    );
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    addTearDown(container.dispose);
    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 12,
        layers: [_layer(id: 12)],
      ),
      timeline: const EngineCompositionTimelineSnapshot(
        compositionId: 1,
        activeLayerId: 12,
        activeFrame: 0,
        durationFrames: 60,
        fpsNumerator: 60,
        fpsDenominator: 1,
        rasterLayers: [],
      ),
    );

    controller.setPlaybackActive(true);
    await Future<void>.delayed(Duration.zero);

    final state = container.read(timelinePanelControllerProvider);
    expect(fakeEngine.previewPlaybackCalls, [const (1, true)]);
    expect(state.playbackActive, isFalse);
    expect(state.errorMessage, contains('playback rejected'));
  });

  test('playback reports render back pressure before native publish', () async {
    final fakeEngine = _TimelineEngineService(layers: [_layer(id: 12)]);
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    addTearDown(container.dispose);
    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 12,
        layers: [_layer(id: 12)],
      ),
      timeline: const EngineCompositionTimelineSnapshot(
        compositionId: 1,
        activeLayerId: 12,
        activeFrame: 0,
        durationFrames: 60,
        fpsNumerator: 60,
        fpsDenominator: 1,
        rasterLayers: [],
      ),
    );

    controller.setPlaybackActive(true);
    await Future<void>.delayed(Duration.zero);

    expect(
      container.read(timelinePanelControllerProvider).previewBackPressureReason,
      PreviewBackPressureReason.renderBusy,
    );

    controller.setPlaybackActive(false);
  });

  test('switching composition stops playback and clears stale clock', () async {
    final fakeEngine = _TimelineEngineService(
      layers: [
        _layer(compositionId: 1, id: 12),
        _layer(compositionId: 2, id: 22),
      ],
    );
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    addTearDown(container.dispose);
    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 12,
        layers: [_layer(compositionId: 1, id: 12)],
      ),
      timeline: const EngineCompositionTimelineSnapshot(
        compositionId: 1,
        activeLayerId: 12,
        activeFrame: 0,
        durationFrames: 60,
        fpsNumerator: 60,
        fpsDenominator: 1,
        rasterLayers: [],
      ),
    );

    controller.setPlaybackActive(true);
    await Future<void>.delayed(const Duration(milliseconds: 25));
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 2,
        activeLayerId: 22,
        layers: [_layer(compositionId: 2, id: 22)],
      ),
      timeline: const EngineCompositionTimelineSnapshot(
        compositionId: 2,
        activeLayerId: 22,
        activeFrame: 0,
        durationFrames: 60,
        fpsNumerator: 24,
        fpsDenominator: 1,
        rasterLayers: [],
      ),
    );
    final playbackCallsAfterSwitch = fakeEngine.previewPlaybackCalls.length;
    await Future<void>.delayed(const Duration(milliseconds: 50));

    expect(
      container.read(timelinePanelControllerProvider).playbackActive,
      isFalse,
    );
    expect(fakeEngine.previewPlaybackCalls.length, playbackCallsAfterSwitch);
    expect(fakeEngine.previewPlaybackCalls, [
      const (1, true),
      const (1, false),
    ]);
  });

  test(
    'active frame commands call native command for selected raster layer',
    () async {
      final layer = _layer(id: 12);
      final fakeEngine = _TimelineEngineService(layers: [layer]);
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [layer],
        ),
      );
      await controller.setActiveFrame(7);

      await controller.createBlankFrameAtActiveFrame();
      await controller.duplicateDrawingAtActiveFrame();
      await controller.insertHoldFrameAtActiveFrame();
      await controller.clearExposureAtActiveFrame();

      expect(fakeEngine.frameCommandCalls, [
        const ('createBlankFrame', 1, 12, 7),
        const ('duplicateDrawing', 1, 12, 7),
        const ('insertHoldFrame', 1, 12, 7),
        const ('clearExposure', 1, 12, 7),
      ]);
      expect(fakeEngine.timelineQueries, [1, 1, 1, 1]);
      expect(
        container.read(timelinePanelControllerProvider).errorMessage,
        isNull,
      );
    },
  );

  test('active frame command is disabled outside active layer range', () async {
    final layer = _layer(id: 12, startFrame: 2, endFrameExclusive: 6);
    final fakeEngine = _TimelineEngineService(layers: [layer]);
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 12,
        layers: [layer],
      ),
    );

    await controller.clearExposureAtActiveFrame();

    expect(fakeEngine.frameCommandCalls, isEmpty);
    expect(fakeEngine.timelineQueries, isEmpty);
  });

  test(
    'setActiveLayerFrameRange updates native, refreshes truth, and clamps frame',
    () async {
      final layer = _layer(id: 12, startFrame: 0, endFrameExclusive: 24);
      final fakeEngine = _TimelineEngineService(layers: [layer]);
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [layer],
        ),
      );
      await controller.setActiveFrame(10);

      await controller.setActiveLayerFrameRange(
        startFrame: 2,
        endFrameExclusive: 6,
      );

      final state = container.read(timelinePanelControllerProvider);
      expect(fakeEngine.layerFrameRangeCalls, [const (1, 12, 2, 6)]);
      expect(fakeEngine.activeFrameCalls, [const (1, 10), const (1, 5)]);
      expect(fakeEngine.layerQueries, [1]);
      expect(fakeEngine.timelineQueries, [1]);
      expect(state.layers.single.startFrame, 2);
      expect(state.layers.single.endFrameExclusive, 6);
      expect(state.activeFrame, 5);
      expect(state.errorMessage, isNull);
    },
  );

  test('setLayerFrameRange clamps raster layer to exposure bounds', () async {
    final layer = _layer(id: 12, startFrame: 0, endFrameExclusive: 60);
    final fakeEngine = _TimelineEngineService(layers: [layer]);
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 12,
        layers: [layer],
      ),
      timeline: _timelineWithExposures(
        layerId: 12,
        exposures: [
          _exposure(layerId: 12, start: 8, length: 4, drawingId: 7),
          _exposure(
            layerId: 12,
            start: 20,
            length: 3,
            drawingId: -1,
            isBlank: true,
          ),
        ],
      ),
    );
    fakeEngine.rasterTimelineOverrides[12] = _timelineWithExposures(
      layerId: 12,
      exposures: [
        _exposure(layerId: 12, start: 8, length: 4, drawingId: 7),
        _exposure(
          layerId: 12,
          start: 20,
          length: 3,
          drawingId: -1,
          isBlank: true,
        ),
      ],
    ).rasterLayers.single;

    await controller.setLayerFrameRange(
      layer,
      startFrame: 10,
      endFrameExclusive: 21,
    );

    expect(fakeEngine.layerFrameRangeCalls, [const (1, 12, 8, 23)]);
  });

  test('setLayerFrameRange clamps video media to source duration', () async {
    final layer = _mediaLayer(
      id: 12,
      startFrame: 0,
      endFrameExclusive: 24,
      mediaDurationFrames: 24,
    );
    final fakeEngine = _TimelineEngineService(layers: [layer]);
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    addTearDown(container.dispose);
    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 12,
        layers: [layer],
      ),
      timeline: const EngineCompositionTimelineSnapshot(
        compositionId: 1,
        activeLayerId: 12,
        activeFrame: 0,
        durationFrames: 600,
        fpsNumerator: 60,
        fpsDenominator: 1,
        onionSkin: EngineOnionSkinSettingsSnapshot.defaults,
        rasterLayers: [],
      ),
    );

    await controller.setLayerFrameRange(
      layer,
      startFrame: 5,
      endFrameExclusive: 80,
    );

    expect(fakeEngine.layerFrameRangeCalls, [const (1, 12, 5, 29)]);
  });

  test(
    'setLayerFrameRange clamps image sequences to source duration',
    () async {
      final layer = _mediaLayer(
        id: 12,
        sourceType: EngineMediaSourceType.imageSequence,
        startFrame: 0,
        endFrameExclusive: 12,
        mediaDurationFrames: 12,
      );
      final fakeEngine = _TimelineEngineService(layers: [layer]);
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      addTearDown(container.dispose);
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [layer],
        ),
        timeline: const EngineCompositionTimelineSnapshot(
          compositionId: 1,
          activeLayerId: 12,
          activeFrame: 0,
          durationFrames: 600,
          fpsNumerator: 60,
          fpsDenominator: 1,
          onionSkin: EngineOnionSkinSettingsSnapshot.defaults,
          rasterLayers: [],
        ),
      );

      await controller.setLayerFrameRange(
        layer,
        startFrame: 3,
        endFrameExclusive: 40,
      );

      expect(fakeEngine.layerFrameRangeCalls, [const (1, 12, 3, 15)]);
    },
  );

  test('setLayerFrameRange lets static images extend like stills', () async {
    final layer = _mediaLayer(
      id: 12,
      sourceType: EngineMediaSourceType.staticImage,
      startFrame: 0,
      endFrameExclusive: 1,
      mediaDurationFrames: 1,
    );
    final fakeEngine = _TimelineEngineService(layers: [layer]);
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    addTearDown(container.dispose);
    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 12,
        layers: [layer],
      ),
      timeline: const EngineCompositionTimelineSnapshot(
        compositionId: 1,
        activeLayerId: 12,
        activeFrame: 0,
        durationFrames: 600,
        fpsNumerator: 60,
        fpsDenominator: 1,
        onionSkin: EngineOnionSkinSettingsSnapshot.defaults,
        rasterLayers: [],
      ),
    );

    await controller.setLayerFrameRange(
      layer,
      startFrame: 0,
      endFrameExclusive: 80,
    );

    expect(fakeEngine.layerFrameRangeCalls, [const (1, 12, 0, 80)]);
  });

  test('setLayerFrameRange clamps audio layers to source duration', () async {
    final layer = _layer(
      id: 12,
      kind: EngineLayerKind.audio,
      startFrame: 0,
      endFrameExclusive: 48,
      mediaDurationFrames: 48,
    );
    final fakeEngine = _TimelineEngineService(layers: [layer]);
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    addTearDown(container.dispose);
    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 12,
        layers: [layer],
      ),
      timeline: const EngineCompositionTimelineSnapshot(
        compositionId: 1,
        activeLayerId: 12,
        activeFrame: 0,
        durationFrames: 600,
        fpsNumerator: 60,
        fpsDenominator: 1,
        onionSkin: EngineOnionSkinSettingsSnapshot.defaults,
        rasterLayers: [],
      ),
    );

    await controller.setLayerFrameRange(
      layer,
      startFrame: 8,
      endFrameExclusive: 120,
    );

    expect(fakeEngine.layerFrameRangeCalls, [const (1, 12, 8, 56)]);
  });

  test(
    'setLayerProperties commits native command and refreshes state',
    () async {
      final layer = _layer(id: 12, startFrame: 0, endFrameExclusive: 60);
      final fakeEngine = _TimelineEngineService(layers: [layer]);
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [layer],
        ),
      );

      await controller.setLayerProperties(
        layer,
        properties: const TimelineLayerProperties(
          anchorX: 640,
          anchorY: 360,
          positionX: 120,
          positionY: 80,
          scaleX: 1.2,
          scaleY: 0.8,
          rotationDegrees: 12,
          opacity: 0.5,
        ),
      );

      expect(fakeEngine.layerPropertiesCalls, hasLength(1));
      expect(fakeEngine.layerPropertiesCalls.single.$1, 1);
      expect(fakeEngine.layerPropertiesCalls.single.$2, 12);
      expect(fakeEngine.layerPropertiesCalls.single.$3, closeTo(120, 0.0001));
      expect(fakeEngine.layerPropertiesCalls.single.$4, closeTo(80, 0.0001));
      expect(fakeEngine.layerPropertiesCalls.single.$5, closeTo(1.2, 0.0001));
      expect(fakeEngine.layerPropertiesCalls.single.$6, closeTo(0.8, 0.0001));
      expect(fakeEngine.layerPropertiesCalls.single.$7, closeTo(12, 0.0001));
      expect(fakeEngine.layerPropertiesCalls.single.$8, closeTo(640, 0.0001));
      expect(fakeEngine.layerPropertiesCalls.single.$9, closeTo(360, 0.0001));
      expect(fakeEngine.layerPropertiesCalls.single.$10, closeTo(0.5, 0.0001));
      final state = container.read(timelinePanelControllerProvider);
      expect(state.layers.single.positionX, closeTo(120, 0.0001));
      expect(state.layers.single.positionY, closeTo(80, 0.0001));
      expect(state.layers.single.rotationDegrees, closeTo(12, 0.0001));
      expect(state.layers.single.opacity, closeTo(0.5, 0.0001));
    },
  );

  test('setLayerProperties also works for media layers', () async {
    final layer = _mediaLayer(id: 12, startFrame: 0, endFrameExclusive: 60);
    final fakeEngine = _TimelineEngineService(layers: [layer]);
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    addTearDown(container.dispose);
    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 12,
        layers: [layer],
      ),
    );

    await controller.setLayerProperties(
      layer,
      properties: const TimelineLayerProperties(
        anchorX: 960,
        anchorY: 540,
        positionX: 120,
        positionY: 80,
        scaleX: 1.2,
        scaleY: 0.8,
        rotationDegrees: 12,
        opacity: 0.5,
      ),
    );

    expect(fakeEngine.layerPropertiesCalls, hasLength(1));
    expect(fakeEngine.layerPropertiesCalls.single.$2, 12);
    final state = container.read(timelinePanelControllerProvider);
    expect(state.layers.single.kind, EngineLayerKind.media);
    expect(state.layers.single.positionX, closeTo(120, 0.0001));
    expect(state.layers.single.positionY, closeTo(80, 0.0001));
    expect(state.layers.single.scaleX, closeTo(1.2, 0.0001));
    expect(state.layers.single.scaleY, closeTo(0.8, 0.0001));
    expect(state.layers.single.rotationDegrees, closeTo(12, 0.0001));
    expect(state.layers.single.opacity, closeTo(0.5, 0.0001));
    expect(state.layers.single.mediaWidth, 1920);
    expect(state.layers.single.mediaHeight, 1080);
    expect(state.layers.single.mediaSourceType, EngineMediaSourceType.video);
  });

  test(
    'applyLayerTransform preview sends native command without history',
    () async {
      final layer = _layer(id: 12, startFrame: 0, endFrameExclusive: 60);
      final fakeEngine = _TimelineEngineService(layers: [layer]);
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      addTearDown(container.dispose);
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [layer],
        ),
      );

      await controller.applyLayerTransform(
        layer: layer,
        properties: const TimelineLayerProperties(
          anchorX: 640,
          anchorY: 360,
          positionX: 120,
          positionY: 80,
          scaleX: 1.2,
          scaleY: 0.8,
          rotationDegrees: 12,
          opacity: 0.5,
        ),
        recordHistory: false,
        refreshTimeline: false,
      );

      expect(fakeEngine.layerPropertiesCalls, hasLength(1));
      expect(
        container.read(editorHistoryControllerProvider).undoStack,
        isEmpty,
      );
      expect(
        container.read(timelinePanelControllerProvider).layers.single.positionX,
        closeTo(layer.positionX, 0.0001),
      );
    },
  );

  test(
    'commitExternalLayerTransform records one history entry from native-updated layer state',
    () async {
      final layer = _layer(id: 12, startFrame: 0, endFrameExclusive: 60);
      final fakeEngine = _TimelineEngineService(layers: [layer]);
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      addTearDown(container.dispose);
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [layer],
        ),
      );

      final before = TimelineLayerProperties(
        anchorX: layer.anchorX,
        anchorY: layer.anchorY,
        positionX: layer.positionX,
        positionY: layer.positionY,
        scaleX: layer.scaleX,
        scaleY: layer.scaleY,
        rotationDegrees: layer.rotationDegrees,
        opacity: layer.opacity,
      );
      final updated = _layer(
        id: layer.id,
        startFrame: layer.startFrame,
        endFrameExclusive: layer.endFrameExclusive,
        positionX: layer.positionX + 24,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [updated],
        ),
      );

      await controller.commitExternalLayerTransform(
        compositionId: 1,
        layerId: 12,
        beforeProperties: before,
      );

      expect(
        container.read(editorHistoryControllerProvider).undoStack,
        hasLength(1),
      );
      expect(fakeEngine.layerPropertiesCalls, isEmpty);
    },
  );

  test(
    'commitExternalCelTransform records history from refreshed controller state without extra source query',
    () async {
      final layer = _layer(id: 12, startFrame: 0, endFrameExclusive: 60);
      final exposures = [
        _exposure(layerId: 12, start: 0, length: 24, drawingId: 77),
      ];
      final timeline = _timelineWithExposures(
        layerId: 12,
        exposures: exposures,
      );
      final fakeEngine = _TimelineEngineService(layers: [layer]);
      fakeEngine.rasterTimelineOverrides[12] = timeline.rasterLayers.single;
      fakeEngine.transformOverrides[(
        1,
        12,
        EngineTransformTargetKind.sourceInstance,
        77,
      )] = const EngineTransformOverride(
        compositionId: 1,
        layerId: 12,
        targetKind: EngineTransformTargetKind.sourceInstance,
        sourceInstanceId: 77,
        anchorX: 0,
        anchorY: 0,
        positionX: 8,
        positionY: 0,
        scaleX: 1,
        scaleY: 1,
        rotationRadians: 0,
      );
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      addTearDown(container.dispose);
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [layer],
        ),
        timeline: timeline,
      );

      await controller.setTransformTarget(TimelineTransformTarget.cel);
      final before = container
          .read(timelinePanelControllerProvider)
          .activeCelTransform!;
      expect(fakeEngine.transformQueries, isNotEmpty);
      expect(fakeEngine.transformQueries.last, const (
        1,
        12,
        EngineTransformTargetKind.sourceInstance,
        77,
      ));

      fakeEngine.transformOverrides[(
        1,
        12,
        EngineTransformTargetKind.sourceInstance,
        77,
      )] = const EngineTransformOverride(
        compositionId: 1,
        layerId: 12,
        targetKind: EngineTransformTargetKind.sourceInstance,
        sourceInstanceId: 77,
        anchorX: 0,
        anchorY: 0,
        positionX: 26,
        positionY: -4,
        scaleX: 1.5,
        scaleY: 0.75,
        rotationRadians: 0.5,
      );

      await controller.refreshActiveCompositionLayers();
      final queryCountBeforeCommit = fakeEngine.transformQueries.length;

      await controller.commitExternalCelTransform(
        compositionId: 1,
        layerId: 12,
        drawingId: 77,
        beforeTransform: before,
      );

      expect(
        fakeEngine.transformQueries.length,
        queryCountBeforeCommit,
        reason: 'commitExternalCelTransform must not trigger a source query',
      );
      expect(
        container.read(editorHistoryControllerProvider).undoStack,
        hasLength(1),
      );
    },
  );

  test(
    'syncTransformToolTargetForActiveLayer prefers artwork when drawing exists',
    () async {
      final layer = _layer(id: 12, startFrame: 0, endFrameExclusive: 60);
      final exposures = [
        _exposure(layerId: 12, start: 0, length: 24, drawingId: 77),
      ];
      final timeline = _timelineWithExposures(
        layerId: 12,
        exposures: exposures,
      );
      final fakeEngine = _TimelineEngineService(layers: [layer]);
      fakeEngine.rasterTimelineOverrides[12] = timeline.rasterLayers.single;
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      addTearDown(container.dispose);
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [layer],
        ),
        timeline: timeline,
      );

      await controller.syncTransformToolTargetForActiveLayer();

      final state = container.read(timelinePanelControllerProvider);
      expect(state.transformTarget, TimelineTransformTarget.cel);
      expect(state.activeCelDrawingId, 77);
      expect(state.activeCelTransform, isNotNull);
      expect(
        container.read(viewportPanelControllerProvider).transformTool.target,
        ViewportTransformTarget.cel,
      );
    },
  );

  test(
    'syncTransformToolTargetForActiveLayer falls back to frame when drawing is absent',
    () async {
      final layer = _layer(id: 12, startFrame: 0, endFrameExclusive: 60);
      final timeline = _timelineWithExposures(
        layerId: 12,
        exposures: [
          _exposure(
            layerId: 12,
            start: 0,
            length: 24,
            drawingId: 0,
            isBlank: true,
          ),
        ],
      );
      final fakeEngine = _TimelineEngineService(layers: [layer]);
      fakeEngine.rasterTimelineOverrides[12] = timeline.rasterLayers.single;
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      addTearDown(container.dispose);
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [layer],
        ),
        timeline: timeline,
      );

      await controller.syncTransformToolTargetForActiveLayer();

      final state = container.read(timelinePanelControllerProvider);
      expect(state.transformTarget, TimelineTransformTarget.layer);
      expect(state.activeCelDrawingId, 0);
      expect(state.activeCelTransform, isNull);
      expect(fakeEngine.transformQueries, isEmpty);
      expect(
        container.read(viewportPanelControllerProvider).transformTool.target,
        ViewportTransformTarget.layer,
      );
    },
  );

  test(
    'applyCelTransform sends non-identity scale/rotation with default anchor',
    () async {
      final layer = _layer(id: 12, startFrame: 0, endFrameExclusive: 60);
      final exposures = [
        _exposure(layerId: 12, start: 0, length: 24, drawingId: 77),
      ];
      final timeline = _timelineWithExposures(
        layerId: 12,
        exposures: exposures,
      );
      final fakeEngine = _TimelineEngineService(layers: [layer]);
      fakeEngine.rasterTimelineOverrides[12] = timeline.rasterLayers.single;
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      addTearDown(container.dispose);
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [layer],
        ),
        timeline: timeline,
      );

      await controller.setTransformTarget(TimelineTransformTarget.cel);

      const celTransform = TimelineCelTransform(
        positionX: 42,
        positionY: -16,
        scaleX: 1.5,
        scaleY: 0.5,
        rotationDegrees: 30,
      );
      await controller.applyCelTransform(
        compositionId: 1,
        layerId: 12,
        drawingId: 77,
        transform: celTransform,
      );

      expect(fakeEngine.transformSetCalls, hasLength(1));
      final sent = fakeEngine.transformSetCalls.single;
      expect(sent.compositionId, 1);
      expect(sent.layerId, 12);
      expect(sent.targetKind, EngineTransformTargetKind.sourceInstance);
      expect(sent.sourceInstanceId, 77);
      expect(sent.positionX, closeTo(42, 0.0001));
      expect(sent.positionY, closeTo(-16, 0.0001));
      expect(sent.scaleX, closeTo(1.5, 0.0001));
      expect(sent.scaleY, closeTo(0.5, 0.0001));
      // 30 degrees in radians.
      expect(sent.rotationRadians, closeTo(30 * 0.017453292519943295, 1e-9));
      // No Flutter UI exposes the cel anchor, so the payload always
      // ships with anchor=0. The native side falls back to the
      // geometry pivot at render time.
      expect(sent.anchorX, 0);
      expect(sent.anchorY, 0);
    },
  );

  test('resetLayerProperties can record from preview draft values', () async {
    final layer = _layer(id: 12, startFrame: 0, endFrameExclusive: 60);
    final fakeEngine = _TimelineEngineService(layers: [layer]);
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    addTearDown(container.dispose);
    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 12,
        layers: [layer],
      ),
    );

    await controller.resetLayerProperties(
      layer,
      beforeProperties: const TimelineLayerProperties(
        anchorX: 640,
        anchorY: 360,
        positionX: 438,
        positionY: 0,
        scaleX: 1,
        scaleY: 1,
        rotationDegrees: 0,
        opacity: 1,
      ),
    );

    expect(
      container.read(editorHistoryControllerProvider).undoStack,
      hasLength(1),
    );
    expect(fakeEngine.layerPropertiesCalls, hasLength(1));
    expect(fakeEngine.layerPropertiesCalls.single.$3, closeTo(0, 0.0001));
  });

  test(
    'resizeRasterExposureFrameRange clamps to neighboring exposures',
    () async {
      final layer = _layer(id: 12, startFrame: 0, endFrameExclusive: 30);
      final exposures = [
        _exposure(layerId: 12, start: 0, length: 4, drawingId: 7),
        _exposure(layerId: 12, start: 8, length: 4, drawingId: 9),
        _exposure(layerId: 12, start: 16, length: 4, drawingId: 11),
      ];
      final timeline = _timelineWithExposures(
        layerId: 12,
        exposures: exposures,
      );
      final fakeEngine = _TimelineEngineService(layers: [layer]);
      fakeEngine.rasterTimelineOverrides[12] = timeline.rasterLayers.single;
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [layer],
        ),
        timeline: timeline,
      );

      await controller.resizeRasterExposureFrameRange(
        exposure: exposures[1],
        startFrame: 2,
        endFrameExclusive: 18,
      );

      expect(fakeEngine.exposureFrameRangeCalls, [const (1, 12, 8, 4, 16)]);
    },
  );

  test(
    'selectCel supports single, toggle, and same-layer range selection',
    () async {
      final layer = _layer(id: 12, startFrame: 0, endFrameExclusive: 30);
      final exposures = [
        _exposure(layerId: 12, start: 0, length: 3, drawingId: 7),
        _exposure(layerId: 12, start: 5, length: 3, drawingId: 9),
        _exposure(layerId: 12, start: 10, length: 3, drawingId: 11),
      ];
      final timeline = _timelineWithExposures(
        layerId: 12,
        exposures: exposures,
      );
      final fakeEngine = _TimelineEngineService(layers: [layer]);
      fakeEngine.rasterTimelineOverrides[12] = timeline.rasterLayers.single;
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [layer],
        ),
        timeline: timeline,
      );

      await controller.selectCel(exposures[0]);
      await controller.selectCel(exposures[2], range: true);
      await controller.selectCel(exposures[1], toggle: true);

      final selected = container
          .read(timelinePanelControllerProvider)
          .selectedCels;
      expect(selected.map((cel) => cel.start), unorderedEquals([0, 10]));
      expect(fakeEngine.activeLayerCalls, [
        const (1, 12),
        const (1, 12),
        const (1, 12),
      ]);
    },
  );

  test(
    'copy and paste cels create reference batch anchored at active frame',
    () async {
      final layers = [
        _layer(id: 12, order: 0, startFrame: 0, endFrameExclusive: 60),
        _layer(id: 13, order: 1, startFrame: 0, endFrameExclusive: 60),
      ];
      final exposureA = _exposure(
        layerId: 12,
        start: 2,
        length: 4,
        drawingId: 70,
      );
      final exposureB = _exposure(
        layerId: 13,
        start: 6,
        length: 3,
        drawingId: 90,
      );
      final timeline = _timelineWithRasterLayers(
        activeLayerId: 13,
        rasterLayers: [
          _rasterTimeline(layerId: 12, exposures: [exposureA]),
          _rasterTimeline(layerId: 13, exposures: [exposureB]),
        ],
      );
      final fakeEngine = _TimelineEngineService(layers: layers);
      fakeEngine.rasterTimelineOverrides[12] = timeline.rasterLayers[0];
      fakeEngine.rasterTimelineOverrides[13] = timeline.rasterLayers[1];
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 13,
          layers: layers,
        ),
        timeline: timeline,
      );

      await controller.selectCel(exposureA);
      await controller.selectCel(exposureB, toggle: true);
      await controller.copySelectedCels();
      await controller.setActiveFrame(20);
      await controller.pasteCelsAtActiveFrame();

      expect(fakeEngine.batchEditForUndoCalls, hasLength(1));
      final call = fakeEngine.batchEditForUndoCalls.single;
      expect(call.operation, EngineRasterCelEditOperation.pasteReference);
      expect(call.spans.map((span) => span.drawingId), [70, 90]);
      expect(call.spans.map((span) => span.targetLayerId), [12, 13]);
      expect(call.spans.map((span) => span.targetStartFrame), [20, 24]);
    },
  );

  test(
    'deleteSelection deletes selected cels before falling back to layer delete',
    () async {
      final layer = _layer(id: 12, startFrame: 0, endFrameExclusive: 30);
      final exposure = _exposure(
        layerId: 12,
        start: 4,
        length: 5,
        drawingId: 70,
      );
      final timeline = _timelineWithExposures(
        layerId: 12,
        exposures: [exposure],
      );
      final fakeEngine = _TimelineEngineService(layers: [layer]);
      fakeEngine.rasterTimelineOverrides[12] = timeline.rasterLayers.single;
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [layer],
        ),
        timeline: timeline,
      );

      await controller.selectCel(exposure);
      await controller.deleteSelection();
      await controller.deleteSelection();

      expect(
        fakeEngine.batchEditForUndoCalls.single.operation,
        EngineRasterCelEditOperation.delete,
      );
      expect(
        fakeEngine.batchEditForUndoCalls.single.spans.single.sourceStartFrame,
        4,
      );
      expect(fakeEngine.deleteCalls, [const (1, 12)]);
    },
  );

  test(
    'moveSelectedCelsBy clamps against blocking cels in drag direction',
    () async {
      final layer = _layer(id: 12, startFrame: 0, endFrameExclusive: 30);
      final moving = _exposure(layerId: 12, start: 4, length: 3, drawingId: 70);
      final blocker = _exposure(
        layerId: 12,
        start: 8,
        length: 3,
        drawingId: 90,
      );
      final timeline = _timelineWithExposures(
        layerId: 12,
        exposures: [moving, blocker],
      );
      final fakeEngine = _TimelineEngineService(layers: [layer]);
      fakeEngine.rasterTimelineOverrides[12] = timeline.rasterLayers.single;
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [layer],
        ),
        timeline: timeline,
      );

      await controller.selectCel(moving);
      await controller.moveSelectedCelsBy(
        anchorExposure: moving,
        frameDelta: 4,
        layerDelta: 0,
      );

      final span = fakeEngine.batchEditForUndoCalls.single.spans.single;
      expect(
        fakeEngine.batchEditForUndoCalls.single.operation,
        EngineRasterCelEditOperation.move,
      );
      expect(span.targetStartFrame, 5);
    },
  );

  test(
    'new frame command clears redo stack and releases stale native token',
    () async {
      final layer = _layer(id: 12);
      final fakeEngine = _TimelineEngineService(layers: [layer]);
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [layer],
        ),
      );

      await controller.insertHoldFrameAtActiveFrame();
      await container.read(editorHistoryControllerProvider.notifier).undo();
      await controller.clearExposureAtActiveFrame();
      await Future<void>.delayed(Duration.zero);

      expect(
        fakeEngine.undoFrameCreationTokens.map((token) => token.join(',')),
        contains('7,8,9'),
      );
      expect(
        fakeEngine.releasedNativeUndoTokens.map((token) => token.join(',')),
        contains('7,8,9'),
      );
    },
  );

  test('clearing history releases native token from cel batch edit', () async {
    final layer = _layer(id: 12, startFrame: 0, endFrameExclusive: 30);
    final exposure = _exposure(layerId: 12, start: 4, length: 5, drawingId: 70);
    final timeline = _timelineWithExposures(layerId: 12, exposures: [exposure]);
    final fakeEngine = _TimelineEngineService(layers: [layer]);
    fakeEngine.rasterTimelineOverrides[12] = timeline.rasterLayers.single;
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 12,
        layers: [layer],
      ),
      timeline: timeline,
    );

    await controller.selectCel(exposure);
    await controller.deleteSelectedCels();
    container.read(editorHistoryControllerProvider.notifier).clear();
    await Future<void>.delayed(Duration.zero);

    expect(fakeEngine.batchEditForUndoCalls, hasLength(1));
    expect(
      fakeEngine.releasedNativeUndoTokens.map((token) => token.join(',')),
      contains('16,1,2'),
    );
  });

  test('active frame command reports native failure without refresh', () async {
    final layer = _layer(id: 12);
    final fakeEngine = _TimelineEngineService(
      layers: [layer],
      failFrameCommand: true,
    );
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 12,
        layers: [layer],
      ),
    );

    await controller.clearExposureAtActiveFrame();

    final state = container.read(timelinePanelControllerProvider);
    expect(fakeEngine.frameCommandCalls, [const ('clearExposure', 1, 12, 0)]);
    expect(fakeEngine.timelineQueries, isEmpty);
    expect(state.errorMessage, contains('Frame command failed'));
    expect(state.errorMessage, contains('frame command rejected'));
  });

  test(
    'active frame command reports refresh parse failure separately',
    () async {
      final layer = _layer(id: 12);
      final fakeEngine = _TimelineEngineService(
        layers: [layer],
        failTimelineRefresh: true,
      );
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [layer],
        ),
      );

      await controller.clearExposureAtActiveFrame();

      final state = container.read(timelinePanelControllerProvider);
      expect(fakeEngine.frameCommandCalls, [const ('clearExposure', 1, 12, 0)]);
      expect(fakeEngine.timelineQueries, [1]);
      expect(
        state.errorMessage,
        contains('Timeline refresh failed after frame command'),
      );
      expect(state.errorMessage, contains('timeline parse rejected'));
    },
  );

  test('selectLayer ignores stale layer from previous active comp', () async {
    final layer = _layer(compositionId: 1, id: 12);
    final fakeEngine = _TimelineEngineService(layers: [layer]);
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 12,
        layers: [layer],
      ),
    );
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 2,
        activeLayerId: 0,
        layers: const <EngineLayerSnapshot>[],
      ),
    );

    await controller.selectLayer(layer);

    expect(fakeEngine.activeLayerCalls, isEmpty);
    expect(container.read(timelinePanelControllerProvider).activeLayerId, 0);
  });

  test(
    'toggleLayerVisibility commits native command then refreshes row',
    () async {
      final layer = _layer(id: 12, visible: true);
      final fakeEngine = _TimelineEngineService(layers: [layer]);
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [layer],
        ),
      );

      await controller.toggleLayerVisibility(layer);

      final state = container.read(timelinePanelControllerProvider);
      expect(fakeEngine.visibilityCalls, [const (1, 12, false)]);
      expect(fakeEngine.layerQueries, [1]);
      expect(state.layers.single.visible, isFalse);
    },
  );

  test(
    'toggleLayerVisibility on mask source preserves assignment summary',
    () async {
      final targetLayer = _layer(id: 12);
      final sourceLayer = _layer(
        id: 14,
        order: 1,
        isMaskSource: true,
        maskTargetLayerId: 12,
        visible: true,
      );
      final fakeEngine = _TimelineEngineService(
        layers: [targetLayer, sourceLayer],
      );
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 14,
          layers: [targetLayer, sourceLayer],
        ),
      );

      await controller.toggleLayerVisibility(sourceLayer);

      final state = container.read(timelinePanelControllerProvider);
      final refreshedSource = state.layers.firstWhere(
        (layer) => layer.id == 14,
      );
      expect(fakeEngine.visibilityCalls, [const (1, 14, false)]);
      expect(refreshedSource.visible, isFalse);
      expect(refreshedSource.isMaskSource, isTrue);
      expect(refreshedSource.maskTargetLayerId, 12);
    },
  );

  test(
    'toggleLayerAudioEnabled commits native command then refreshes row',
    () async {
      final layer = _layer(id: 12, audioEnabled: true);
      final fakeEngine = _TimelineEngineService(layers: [layer]);
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [layer],
        ),
      );

      await controller.toggleLayerAudioEnabled(layer);

      final state = container.read(timelinePanelControllerProvider);
      expect(fakeEngine.audioEnabledCalls, [const (1, 12, false)]);
      expect(fakeEngine.layerQueries, [1]);
      expect(state.layers.single.audioEnabled, isFalse);
    },
  );

  test('setLayerBlendMode commits native command then refreshes row', () async {
    final layer = _layer(id: 12, blendMode: EngineLayerBlendMode.normal);
    final fakeEngine = _TimelineEngineService(layers: [layer]);
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 12,
        layers: [layer],
      ),
    );

    await controller.setLayerBlendMode(
      layer,
      blendMode: EngineLayerBlendMode.screen,
    );

    final state = container.read(timelinePanelControllerProvider);
    expect(fakeEngine.blendModeCalls, [
      const (1, 12, EngineLayerBlendMode.screen),
    ]);
    expect(fakeEngine.layerQueries, [1]);
    expect(state.layers.single.blendMode, EngineLayerBlendMode.screen);
  });

  test('assign remove mask undo redo refresh layer summaries', () async {
    final targetLayer = _layer(id: 12);
    final sourceLayer = _layer(id: 14, order: 1);
    final fakeEngine = _TimelineEngineService(
      layers: [targetLayer, sourceLayer],
    );
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 12,
        layers: [targetLayer, sourceLayer],
      ),
    );

    await controller.assignLayerMask(
      targetLayer: targetLayer,
      sourceLayer: sourceLayer,
    );

    var state = container.read(timelinePanelControllerProvider);
    var refreshedTarget = state.layers.firstWhere((layer) => layer.id == 12);
    var refreshedSource = state.layers.firstWhere((layer) => layer.id == 14);
    expect(fakeEngine.assignMaskCalls, [const (1, 12, 14, null)]);
    expect(fakeEngine.layerQueries, [1]);
    expect(fakeEngine.timelineQueries, [1]);
    expect(refreshedTarget.maskCount, 1);
    expect(refreshedSource.isMaskSource, isTrue);
    expect(refreshedSource.maskTargetLayerId, 12);

    await container.read(editorHistoryControllerProvider.notifier).undo();

    state = container.read(timelinePanelControllerProvider);
    refreshedTarget = state.layers.firstWhere((layer) => layer.id == 12);
    refreshedSource = state.layers.firstWhere((layer) => layer.id == 14);
    expect(fakeEngine.removeMaskCalls, [const (1, 12, 1)]);
    expect(refreshedTarget.maskCount, 0);
    expect(refreshedSource.isMaskSource, isFalse);
    expect(refreshedSource.maskTargetLayerId, 0);

    await container.read(editorHistoryControllerProvider.notifier).redo();

    state = container.read(timelinePanelControllerProvider);
    refreshedTarget = state.layers.firstWhere((layer) => layer.id == 12);
    refreshedSource = state.layers.firstWhere((layer) => layer.id == 14);
    expect(fakeEngine.assignMaskCalls, [
      const (1, 12, 14, null),
      const (1, 12, 14, 1),
    ]);
    expect(refreshedTarget.maskCount, 1);
    expect(refreshedSource.isMaskSource, isTrue);
    expect(refreshedSource.maskTargetLayerId, 12);

    await controller.removeLayerMask(refreshedTarget);

    state = container.read(timelinePanelControllerProvider);
    refreshedTarget = state.layers.firstWhere((layer) => layer.id == 12);
    refreshedSource = state.layers.firstWhere((layer) => layer.id == 14);
    expect(fakeEngine.removeMaskCalls, [const (1, 12, 1), const (1, 12, 1)]);
    expect(refreshedTarget.maskCount, 0);
    expect(refreshedSource.isMaskSource, isFalse);
    expect(refreshedSource.maskTargetLayerId, 0);

    await container.read(editorHistoryControllerProvider.notifier).undo();

    state = container.read(timelinePanelControllerProvider);
    refreshedTarget = state.layers.firstWhere((layer) => layer.id == 12);
    refreshedSource = state.layers.firstWhere((layer) => layer.id == 14);
    expect(fakeEngine.assignMaskCalls, [
      const (1, 12, 14, null),
      const (1, 12, 14, 1),
      const (1, 12, 14, 1),
    ]);
    expect(refreshedTarget.maskCount, 1);
    expect(refreshedSource.isMaskSource, isTrue);
    expect(refreshedSource.maskTargetLayerId, 12);
  });

  test('mask toggles opacity and feather participate in undo redo', () async {
    final targetLayer = _layer(id: 12, maskCount: 1);
    final sourceLayer = _layer(
      id: 14,
      order: 1,
      isMaskSource: true,
      maskTargetLayerId: 12,
    );
    final fakeEngine = _TimelineEngineService(
      layers: [targetLayer, sourceLayer],
    );
    fakeEngine.maskStacksByTargetLayerId[12] =
        const EngineLayerMaskStackSnapshot(
          compositionId: 1,
          targetLayerId: 12,
          slots: [
            EngineLayerMaskSlotSnapshot(
              compositionId: 1,
              targetLayerId: 12,
              slotId: 1,
              order: 0,
              sourceLayerId: 14,
              enabled: true,
              inverted: false,
              opacity: 0.5,
              featherRadius: 0.0,
            ),
          ],
        );
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 12,
        layers: [targetLayer, sourceLayer],
      ),
    );

    await controller.toggleLayerMaskEnabled(targetLayer);
    await controller.toggleLayerMaskInverted(targetLayer);
    await controller.setLayerMaskMode(
      targetLayer: targetLayer,
      mode: EngineLayerMaskMode.subtract,
    );
    await controller.setLayerMaskOpacity(
      targetLayer: targetLayer,
      opacity: 0.2,
    );
    await controller.setLayerMaskFeather(
      targetLayer: targetLayer,
      featherRadius: 4.0,
    );

    var stack = await fakeEngine.getLayerMaskStack(1, 12);
    var slot = stack.slots.single;
    expect(fakeEngine.maskEnabledCalls, [const (1, 12, 1, false)]);
    expect(fakeEngine.maskInvertedCalls, [const (1, 12, 1, true)]);
    expect(fakeEngine.maskModeCalls, [
      const (1, 12, 1, EngineLayerMaskMode.subtract),
    ]);
    expect(fakeEngine.maskOpacityCalls, [const (1, 12, 1, 0.2)]);
    expect(fakeEngine.maskFeatherCalls, [const (1, 12, 1, 4.0)]);
    expect(slot.enabled, isTrue);
    expect(slot.inverted, isTrue);
    expect(slot.mode, EngineLayerMaskMode.subtract);
    expect(slot.opacity, closeTo(0.2, 0.0001));
    expect(slot.featherRadius, closeTo(4.0, 0.0001));

    await container.read(editorHistoryControllerProvider.notifier).undo();
    await container.read(editorHistoryControllerProvider.notifier).undo();
    await container.read(editorHistoryControllerProvider.notifier).undo();
    await container.read(editorHistoryControllerProvider.notifier).undo();
    await container.read(editorHistoryControllerProvider.notifier).undo();

    stack = await fakeEngine.getLayerMaskStack(1, 12);
    slot = stack.slots.single;
    expect(slot.enabled, isTrue);
    expect(slot.inverted, isFalse);
    expect(slot.mode, EngineLayerMaskMode.add);
    expect(slot.opacity, closeTo(0.5, 0.0001));
    expect(slot.featherRadius, closeTo(0.0, 0.0001));

    await container.read(editorHistoryControllerProvider.notifier).redo();
    await container.read(editorHistoryControllerProvider.notifier).redo();
    await container.read(editorHistoryControllerProvider.notifier).redo();
    await container.read(editorHistoryControllerProvider.notifier).redo();
    await container.read(editorHistoryControllerProvider.notifier).redo();

    stack = await fakeEngine.getLayerMaskStack(1, 12);
    slot = stack.slots.single;
    expect(slot.enabled, isTrue);
    expect(slot.inverted, isTrue);
    expect(slot.mode, EngineLayerMaskMode.subtract);
    expect(slot.opacity, closeTo(0.2, 0.0001));
    expect(slot.featherRadius, closeTo(4.0, 0.0001));
  });

  test('multi-mask reorder and remove participate in undo redo', () async {
    final targetLayer = _layer(id: 12, maskCount: 2);
    final sourceA = _layer(
      id: 14,
      order: 1,
      isMaskSource: true,
      maskTargetLayerId: 12,
    );
    final sourceB = _layer(
      id: 15,
      order: 2,
      isMaskSource: true,
      maskTargetLayerId: 12,
    );
    final fakeEngine = _TimelineEngineService(
      layers: [targetLayer, sourceA, sourceB],
    );
    fakeEngine.maskStacksByTargetLayerId[12] =
        const EngineLayerMaskStackSnapshot(
          compositionId: 1,
          targetLayerId: 12,
          slots: [
            EngineLayerMaskSlotSnapshot(
              compositionId: 1,
              targetLayerId: 12,
              slotId: 1,
              order: 0,
              sourceLayerId: 14,
              enabled: true,
              inverted: false,
              opacity: 1.0,
              featherRadius: 0.0,
            ),
            EngineLayerMaskSlotSnapshot(
              compositionId: 1,
              targetLayerId: 12,
              slotId: 2,
              order: 1,
              sourceLayerId: 15,
              enabled: true,
              inverted: false,
              opacity: 1.0,
              featherRadius: 0.0,
            ),
          ],
        );
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 12,
        layers: [targetLayer, sourceA, sourceB],
      ),
    );

    await controller.reorderLayerMask(
      targetLayer: targetLayer,
      slotId: 2,
      beforeSlotId: 1,
    );

    var stack = await fakeEngine.getLayerMaskStack(1, 12);
    expect(fakeEngine.maskReorderCalls, [const (1, 12, 2, 1)]);
    expect(stack.slots.map((slot) => slot.slotId).toList(), [2, 1]);

    await container.read(editorHistoryControllerProvider.notifier).undo();

    stack = await fakeEngine.getLayerMaskStack(1, 12);
    expect(stack.slots.map((slot) => slot.slotId).toList(), [1, 2]);

    await container.read(editorHistoryControllerProvider.notifier).redo();

    stack = await fakeEngine.getLayerMaskStack(1, 12);
    expect(stack.slots.map((slot) => slot.slotId).toList(), [2, 1]);

    await controller.removeLayerMask(targetLayer, slotId: 2);

    stack = await fakeEngine.getLayerMaskStack(1, 12);
    expect(fakeEngine.removeMaskCalls, [const (1, 12, 2)]);
    expect(stack.slots.map((slot) => slot.slotId).toList(), [1]);

    await container.read(editorHistoryControllerProvider.notifier).undo();

    stack = await fakeEngine.getLayerMaskStack(1, 12);
    expect(stack.slots.map((slot) => slot.slotId).toList(), [2, 1]);
  });

  test(
    'createRasterLayerAndEditName creates, selects, refreshes, queues inline rename',
    () async {
      final fakeEngine = _TimelineEngineService(layers: []);
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );

      await container
          .read(timelinePanelControllerProvider.notifier)
          .createRasterLayerAndEditName();

      final state = container.read(timelinePanelControllerProvider);
      expect(fakeEngine.createRasterLayerCalls, [1]);
      expect(fakeEngine.activeLayerCalls, [const (1, 100)]);
      expect(fakeEngine.layerQueries, [1]);
      expect(state.activeLayerId, 100);
      expect(state.inlineRenameLayerId, 100);
      expect(state.inlineRenameRequestId, 1);
      expect(state.layers, hasLength(1));
      expect(state.layers.single.labelSlot, 1);
    },
  );

  test(
    'createRasterLayerAndEditName uses the configured paint label default',
    () async {
      final fakeEngine = _TimelineEngineService(layers: []);
      final preferences = EditorPreferences.defaults().copyWith(
        labelDefaults: {
          ...EditorPreferences.defaults().labelDefaults,
          'paint': 8,
        },
      );
      final container = ProviderContainer.test(
        overrides: [
          engineServiceProvider.overrideWith(() => fakeEngine),
          editorPreferencesValueProvider.overrideWith((ref) => preferences),
        ],
      );

      await container
          .read(timelinePanelControllerProvider.notifier)
          .createRasterLayerAndEditName();

      expect(
        container.read(timelinePanelControllerProvider).layers.single.labelSlot,
        8,
      );
    },
  );

  test(
    'createCompositionLayerFromMedia creates, selects, and refreshes composition layer',
    () async {
      final fakeEngine = _TimelineEngineService(layers: []);
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );

      await container
          .read(timelinePanelControllerProvider.notifier)
          .createCompositionLayerFromMedia(2);

      final state = container.read(timelinePanelControllerProvider);
      expect(fakeEngine.createCompositionLayerCalls, [const (1, 2)]);
      expect(fakeEngine.activeLayerCalls, [const (1, 100)]);
      expect(fakeEngine.layerQueries, [1]);
      expect(state.activeLayerId, 100);
      expect(state.layers.single.kind, EngineLayerKind.composition);
      expect(state.layers.single.sourceCompositionId, 2);
      expect(state.errorMessage, isNull);
    },
  );

  test('individual multi-selection toggles layer ids', () async {
    final layers = [_layer(id: 10), _layer(id: 11), _layer(id: 12)];
    final fakeEngine = _TimelineEngineService(layers: layers);
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 0,
        layers: layers,
      ),
    );

    await controller.toggleLayerMultiSelection(layers[0]);
    await controller.toggleLayerMultiSelection(layers[2]);

    var state = container.read(timelinePanelControllerProvider);
    expect(state.selectedLayerIds, {10, 12});
    expect(state.activeLayerId, 12);
    expect(fakeEngine.activeLayerCalls, [const (1, 10), const (1, 12)]);

    await controller.toggleLayerMultiSelection(layers[2]);

    state = container.read(timelinePanelControllerProvider);
    expect(state.selectedLayerIds, {10});
    expect(state.activeLayerId, 10);
    expect(fakeEngine.activeLayerCalls.last, const (1, 10));
  });

  test('range selection selects layers between active and target', () async {
    final layers = [
      _layer(id: 10),
      _layer(id: 11),
      _layer(id: 12),
      _layer(id: 13),
    ];
    final fakeEngine = _TimelineEngineService(layers: layers);
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 10,
        layers: layers,
      ),
    );

    await controller.selectLayerRangeTo(layers[2]);

    final state = container.read(timelinePanelControllerProvider);
    expect(state.selectedLayerIds, {10, 11, 12});
    expect(state.activeLayerId, 12);
    expect(fakeEngine.activeLayerCalls, [const (1, 12)]);
  });

  test(
    'applyActiveCompositionLayers replaces stale selection when native active layer changes',
    () {
      final layers = [_layer(id: 10), _layer(id: 11), _layer(id: 12)];
      final container = ProviderContainer.test();
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 10,
          layers: layers,
        ),
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: layers,
        ),
      );

      final state = container.read(timelinePanelControllerProvider);
      expect(state.activeLayerId, 12);
      expect(state.selectedLayerIds, {12});
    },
  );

  test(
    'precomposeSelectedLayers calls native and selects resulting comp layer',
    () async {
      final layers = [_layer(id: 10), _layer(id: 11), _layer(id: 12)];
      final fakeEngine = _TimelineEngineService(layers: layers);
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 0,
          layers: layers,
        ),
      );
      await controller.toggleLayerMultiSelection(layers[0]);
      await controller.toggleLayerMultiSelection(layers[2]);

      await controller.precomposeSelectedLayers(name: 'Pre-comp 1');

      final state = container.read(timelinePanelControllerProvider);
      expect(fakeEngine.precomposeCalls, hasLength(1));
      expect(fakeEngine.precomposeCalls.single.compositionId, 1);
      expect(fakeEngine.precomposeCalls.single.layerIds, [10, 12]);
      expect(fakeEngine.precomposeCalls.single.name, 'Pre-comp 1');
      expect(state.activeLayerId, 100);
      expect(state.selectedLayerIds, {100});
      expect(state.layers, hasLength(2));
      expect(state.layers.last.kind, EngineLayerKind.composition);
      expect(state.layers.last.sourceCompositionId, 3);
      expect(state.errorMessage, isNull);
    },
  );

  test(
    'createCompositionLayerFromMedia rejects root and self sources',
    () async {
      final fakeEngine = _TimelineEngineService(layers: []);
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );

      await controller.createCompositionLayerFromMedia(1);
      await controller.createCompositionLayerFromMedia(99);

      expect(fakeEngine.createCompositionLayerCalls, isEmpty);
      expect(fakeEngine.activeLayerCalls, isEmpty);
      expect(fakeEngine.layerQueries, isEmpty);
    },
  );

  test(
    'createCompositionLayerFromMedia protects current default after default changes',
    () async {
      const snapshot = EngineProjectSnapshot(
        defaultCompositionId: 2,
        activeCompositionId: 2,
        compositions: [
          EngineCompositionSnapshot(
            id: 1,
            name: 'Original Root',
            width: 1920,
            height: 1080,
            fpsNumerator: 60,
            fpsDenominator: 1,
            durationFrames: 600,
            backgroundR: 1.0,
            backgroundG: 1.0,
            backgroundB: 1.0,
            backgroundA: 1.0,
          ),
          EngineCompositionSnapshot(
            id: 2,
            name: 'Current Default',
            width: 1920,
            height: 1080,
            fpsNumerator: 60,
            fpsDenominator: 1,
            durationFrames: 600,
            backgroundR: 1.0,
            backgroundG: 1.0,
            backgroundB: 1.0,
            backgroundA: 1.0,
          ),
          EngineCompositionSnapshot(
            id: 3,
            name: 'Nested Comp',
            width: 1280,
            height: 720,
            fpsNumerator: 24,
            fpsDenominator: 1,
            durationFrames: 240,
            backgroundR: 0.0,
            backgroundG: 0.0,
            backgroundB: 0.0,
            backgroundA: 1.0,
          ),
        ],
      );
      final fakeEngine = _TimelineEngineService(
        layers: [],
        projectSnapshot: snapshot,
      );
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      container
          .read(viewportPanelControllerProvider.notifier)
          .applyProjectSnapshot(snapshot);
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );

      await controller.createCompositionLayerFromMedia(1);
      await controller.createCompositionLayerFromMedia(2);

      expect(fakeEngine.createCompositionLayerCalls, [const (2, 1)]);
    },
  );

  test(
    'createCompositionLayerFromMedia surfaces native failure without success refresh',
    () async {
      final fakeEngine = _TimelineEngineService(
        layers: [],
        failCreateCompositionLayer: true,
      );
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );

      await container
          .read(timelinePanelControllerProvider.notifier)
          .createCompositionLayerFromMedia(2);

      final state = container.read(timelinePanelControllerProvider);
      expect(fakeEngine.createCompositionLayerCalls, [const (1, 2)]);
      expect(fakeEngine.activeLayerCalls, isEmpty);
      expect(fakeEngine.layerQueries, isEmpty);
      expect(state.errorMessage, contains('cycle rejected'));
      expect(state.loading, isFalse);
    },
  );

  test('renameLayer commits native rename and refreshes rows', () async {
    final layer = _layer(id: 12, visible: true);
    final fakeEngine = _TimelineEngineService(layers: [layer]);
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 12,
        layers: [layer],
      ),
    );

    await controller.renameLayer(
      compositionId: 1,
      layerId: 12,
      name: 'Hero Layer',
    );

    expect(fakeEngine.renameCalls, [const (1, 12, 'Hero Layer')]);
    expect(fakeEngine.layerQueries, [1]);
    expect(
      container.read(timelinePanelControllerProvider).layers.single.name,
      'Hero Layer',
    );
  });

  test('deleteLayer commits native delete and refreshes rows', () async {
    final layer = _layer(id: 12);
    final fakeEngine = _TimelineEngineService(layers: [layer]);
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 12,
        layers: [layer],
      ),
    );

    await controller.deleteLayer(layer);

    expect(fakeEngine.deleteCalls, [const (1, 12)]);
    expect(fakeEngine.layerQueries, [1]);
    final state = container.read(timelinePanelControllerProvider);
    expect(state.layers, isEmpty);
    expect(state.activeLayerId, 0);
  });

  test('deleteLayer removes stale raster timeline entry', () async {
    final layer = _layer(id: 12);
    final fakeEngine = _TimelineEngineService(layers: [layer]);
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    final controller = container.read(timelinePanelControllerProvider.notifier);
    await controller.refreshActiveCompositionLayers();

    expect(
      container
          .read(timelinePanelControllerProvider)
          .rasterLayerTimelinesByLayerId,
      contains(12),
    );

    await controller.deleteLayer(layer);

    final state = container.read(timelinePanelControllerProvider);
    expect(fakeEngine.deleteCalls, [const (1, 12)]);
    expect(state.layers, isEmpty);
    expect(state.rasterLayerTimelinesByLayerId, isEmpty);
  });

  test(
    'createRasterLayerAndEditName after delete starts from native timeline',
    () async {
      final oldLayer = _layer(id: 12);
      final fakeEngine = _TimelineEngineService(layers: [oldLayer]);
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      await controller.refreshActiveCompositionLayers();
      await controller.deleteLayer(oldLayer);

      await controller.createRasterLayerAndEditName();

      final state = container.read(timelinePanelControllerProvider);
      expect(fakeEngine.createRasterLayerCalls, [1]);
      expect(state.layers.map((layer) => layer.id), [100]);
      expect(state.rasterLayerTimelinesByLayerId.keys, [100]);
      expect(
        state.rasterLayerTimelinesByLayerId[100]!.exposures.single.drawingId,
        100,
      );
      expect(state.rasterLayerTimelinesByLayerId, isNot(contains(12)));
    },
  );

  test(
    'deleteLayer reports refresh parse failure separately from command',
    () async {
      final layer = _layer(id: 12);
      final fakeEngine = _TimelineEngineService(
        layers: [layer],
        failTimelineRefresh: true,
      );
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [layer],
        ),
      );

      await controller.deleteLayer(layer);

      final state = container.read(timelinePanelControllerProvider);
      expect(fakeEngine.deleteCalls, [const (1, 12)]);
      expect(state.errorMessage, contains('Timeline refresh failed'));
      expect(state.errorMessage, contains('delete layer'));
      expect(state.errorMessage, isNot(contains('Delete layer failed')));
    },
  );

  test('refresh clamps active frame when native duration shrinks', () async {
    final fakeEngine = _TimelineEngineService(
      layers: [_layer(id: 12)],
      projectSnapshot: _twoCompositionSnapshot(rootDurationFrames: 10),
    )..activeFrame = 42;
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );

    await container
        .read(timelinePanelControllerProvider.notifier)
        .refreshActiveCompositionLayers();

    final state = container.read(timelinePanelControllerProvider);
    expect(state.durationFrames, 10);
    expect(state.activeFrame, 9);
  });

  test(
    'moveLayerToIndex commits one native move using beforeLayerId',
    () async {
      final layers = [
        _layer(id: 10, order: 0),
        _layer(id: 11, order: 1),
        _layer(id: 12, order: 2),
      ];
      final fakeEngine = _TimelineEngineService(layers: layers);
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 10,
          layers: layers,
        ),
      );

      await controller.moveLayerToIndex(layerId: 10, targetIndex: 3);

      expect(fakeEngine.moveCalls, [const (1, 10, 0)]);
      expect(fakeEngine.layerQueries, [1]);
      expect(
        container
            .read(timelinePanelControllerProvider)
            .layers
            .map((layer) => layer.id),
        [11, 12, 10],
      );
    },
  );

  test('moveLayerToIndex ignores same-position drops', () async {
    final layers = [_layer(id: 10, order: 0), _layer(id: 11, order: 1)];
    final fakeEngine = _TimelineEngineService(layers: layers);
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 10,
        layers: layers,
      ),
    );

    await controller.moveLayerToIndex(layerId: 10, targetIndex: 1);

    expect(fakeEngine.moveCalls, isEmpty);
    expect(fakeEngine.layerQueries, isEmpty);
  });

  test('moveActiveLayerVisual moves selected layer in visible order', () async {
    final layers = [
      _layer(id: 10, order: 0),
      _layer(id: 11, order: 1),
      _layer(id: 12, order: 2),
    ];
    final fakeEngine = _TimelineEngineService(layers: layers);
    fakeEngine.activeLayerId = 11;
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 11,
        layers: layers,
      ),
    );

    await controller.moveActiveLayerVisual(-1);
    await controller.moveActiveLayerVisual(1);

    expect(fakeEngine.moveCalls, [const (1, 11, 0), const (1, 11, 12)]);
    expect(
      container
          .read(timelinePanelControllerProvider)
          .layers
          .map((layer) => layer.id),
      [10, 11, 12],
    );
  });

  test('clearActiveLayer clears native active layer with id zero', () async {
    final layer = _layer(id: 12);
    final fakeEngine = _TimelineEngineService(layers: [layer]);
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 12,
        layers: [layer],
      ),
    );

    await controller.clearActiveLayer();

    expect(fakeEngine.activeLayerCalls, [const (1, 0)]);
    expect(container.read(timelinePanelControllerProvider).activeLayerId, 0);
  });

  test('consumeInlineRenameRequest clears matching one-shot request', () async {
    final fakeEngine = _TimelineEngineService(layers: []);
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    final controller = container.read(timelinePanelControllerProvider.notifier);

    await controller.createRasterLayerAndEditName();
    final createdState = container.read(timelinePanelControllerProvider);
    controller.consumeInlineRenameRequest(
      layerId: createdState.inlineRenameLayerId,
      requestId: createdState.inlineRenameRequestId,
    );

    final state = container.read(timelinePanelControllerProvider);
    expect(state.inlineRenameLayerId, 0);
    expect(state.inlineRenameRequestId, 0);
  });

  test('playback trace hook is a no-op when the env override is off', () async {
    // The trace logging is gated on a top-level bool with a test
    // override. With the override off, none of the trace points
    // should run, and playback must continue to work as before.
    TimelinePlaybackDriver.debugSetTraceEnabled(false);
    addTearDown(() => TimelinePlaybackDriver.debugSetTraceEnabled(null));

    final fakeEngine = _TimelineEngineService(layers: [_layer(id: 12)]);
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
    );
    addTearDown(container.dispose);
    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 12,
        layers: [_layer(id: 12)],
      ),
      timeline: const EngineCompositionTimelineSnapshot(
        compositionId: 1,
        activeLayerId: 12,
        activeFrame: 0,
        durationFrames: 60,
        fpsNumerator: 60,
        fpsDenominator: 1,
        rasterLayers: [],
      ),
    );
    controller.setPlaybackActive(true);
    await Future<void>.delayed(const Duration(milliseconds: 50));
    controller.setPlaybackActive(false);

    expect(fakeEngine.previewPlaybackCalls, [
      const (1, true),
      const (1, false),
    ]);
  });

  test(
    'playback trace hook can be enabled from a test without changing behavior',
    () async {
      // When the override is on, the trace code paths run. We don't
      // capture the developer.log output here -- that goes through
      // dart:developer and into the test runner's debug log. The
      // assertion is that the controller still drives playback
      // normally with the hook enabled.
      TimelinePlaybackDriver.debugSetTraceEnabled(true);
      addTearDown(() => TimelinePlaybackDriver.debugSetTraceEnabled(null));

      final fakeEngine = _TimelineEngineService(layers: [_layer(id: 12)]);
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => fakeEngine)],
      );
      addTearDown(container.dispose);
      final controller = container.read(
        timelinePanelControllerProvider.notifier,
      );
      controller.applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: 12,
          layers: [_layer(id: 12)],
        ),
        timeline: const EngineCompositionTimelineSnapshot(
          compositionId: 1,
          activeLayerId: 12,
          activeFrame: 0,
          durationFrames: 60,
          fpsNumerator: 60,
          fpsDenominator: 1,
          rasterLayers: [],
        ),
      );
      controller.setPlaybackActive(true);
      await Future<void>.delayed(const Duration(milliseconds: 50));
      controller.setPlaybackActive(false);

      expect(fakeEngine.previewPlaybackCalls, [
        const (1, true),
        const (1, false),
      ]);
    },
  );
}

EngineLayerSnapshot _layer({
  int compositionId = 1,
  required int id,
  EngineLayerKind kind = EngineLayerKind.raster,
  bool visible = true,
  bool audioEnabled = true,
  int order = 0,
  int startFrame = 0,
  int endFrameExclusive = 600,
  double anchorX = 0,
  double anchorY = 0,
  double positionX = 0,
  double positionY = 0,
  double scaleX = 1,
  double scaleY = 1,
  double rotationDegrees = 0,
  double opacity = 1,
  double audioGain = 1,
  double audioPan = 0,
  bool audioMuted = false,
  bool audioSolo = false,
  EngineLayerBlendMode blendMode = EngineLayerBlendMode.normal,
  int fxCount = 0,
  int maskCount = 0,
  bool isMaskSource = false,
  int maskTargetLayerId = 0,
  int mediaDurationFrames = 0,
}) {
  return EngineLayerSnapshot(
    compositionId: compositionId,
    id: id,
    order: order,
    kind: kind,
    name: 'Paint $id',
    visible: visible,
    audioEnabled: audioEnabled,
    fxCount: fxCount,
    blendMode: blendMode,
    sourceCompositionId: 0,
    maskCount: maskCount,
    isMaskSource: isMaskSource,
    maskTargetLayerId: maskTargetLayerId,
    startFrame: startFrame,
    endFrameExclusive: endFrameExclusive,
    anchorX: anchorX,
    anchorY: anchorY,
    positionX: positionX,
    positionY: positionY,
    scaleX: scaleX,
    scaleY: scaleY,
    rotationDegrees: rotationDegrees,
    opacity: opacity,
    mediaDurationFrames: mediaDurationFrames,
    audioGain: audioGain,
    audioPan: audioPan,
    audioMuted: audioMuted,
    audioSolo: audioSolo,
  );
}

EngineLayerSnapshot _mediaLayer({
  int compositionId = 1,
  required int id,
  bool visible = true,
  int order = 0,
  int startFrame = 0,
  int endFrameExclusive = 600,
  double anchorX = 960,
  double anchorY = 540,
  double positionX = 0,
  double positionY = 0,
  double scaleX = 1,
  double scaleY = 1,
  double rotationDegrees = 0,
  double opacity = 1,
  EngineMediaSourceType sourceType = EngineMediaSourceType.video,
  int? mediaDurationFrames,
}) {
  final resolvedMediaDurationFrames =
      mediaDurationFrames ?? endFrameExclusive - startFrame;
  return EngineLayerSnapshot(
    compositionId: compositionId,
    id: id,
    order: order,
    kind: EngineLayerKind.media,
    name: 'Media $id',
    visible: visible,
    fxCount: 0,
    sourceCompositionId: 0,
    startFrame: startFrame,
    endFrameExclusive: endFrameExclusive,
    anchorX: anchorX,
    anchorY: anchorY,
    positionX: positionX,
    positionY: positionY,
    scaleX: scaleX,
    scaleY: scaleY,
    rotationDegrees: rotationDegrees,
    opacity: opacity,
    mediaSourceType: sourceType,
    mediaWidth: 1920,
    mediaHeight: 1080,
    mediaDurationFrames: resolvedMediaDurationFrames,
    mediaFpsNumerator: 24,
    mediaFpsDenominator: 1,
    mediaResolved: true,
  );
}

EngineExposureSpanSnapshot _exposure({
  int compositionId = 1,
  required int layerId,
  required int start,
  required int length,
  required int drawingId,
  bool isBlank = false,
}) {
  return EngineExposureSpanSnapshot(
    compositionId: compositionId,
    layerId: layerId,
    start: start,
    length: length,
    drawingId: isBlank ? 0 : drawingId,
    isBlank: isBlank,
  );
}

EngineCompositionTimelineSnapshot _timelineWithExposures({
  int compositionId = 1,
  required int layerId,
  required List<EngineExposureSpanSnapshot> exposures,
}) {
  return _timelineWithRasterLayers(
    compositionId: compositionId,
    activeLayerId: layerId,
    rasterLayers: [
      _rasterTimeline(
        compositionId: compositionId,
        layerId: layerId,
        exposures: exposures,
      ),
    ],
  );
}

EngineCompositionTimelineSnapshot _timelineWithAnimatedGroups({
  int compositionId = 1,
  required int activeLayerId,
  int activeFrame = 0,
  int durationFrames = 60,
  List<EngineRasterLayerTimelineSnapshot> rasterLayers = const [],
  List<EngineAnimatedPropertyGroupSnapshot> animatedPropertyGroups = const [],
}) {
  return EngineCompositionTimelineSnapshot(
    compositionId: compositionId,
    activeLayerId: activeLayerId,
    activeFrame: activeFrame,
    durationFrames: durationFrames,
    fpsNumerator: 24,
    fpsDenominator: 1,
    rasterLayers: rasterLayers,
    animatedPropertyGroups: animatedPropertyGroups,
  );
}

EngineAnimatedPropertyGroupSnapshot _animatedGroup({
  int compositionId = 1,
  required int layerId,
  required TimelineTransformPropertyId propertyId,
  required Map<int, List<double>> valuesByFrame,
}) {
  final sortedFrames = valuesByFrame.keys.toList()..sort();
  return EngineAnimatedPropertyGroupSnapshot(
    compositionId: compositionId,
    layerId: layerId,
    domain: propertyId.domain,
    slotIndex: propertyId.slotIndex,
    channels: [
      for (
        var componentIndex = 0;
        componentIndex < propertyId.componentCount;
        componentIndex += 1
      )
        EngineAnimatedPropertyChannelSnapshot(
          compositionId: compositionId,
          layerId: layerId,
          domain: propertyId.domain,
          slotIndex: propertyId.slotIndex,
          componentIndex: componentIndex,
          keyframes: [
            for (final frameIndex in sortedFrames)
              EngineAnimationKeyframeSnapshot(
                compositionId: compositionId,
                layerId: layerId,
                domain: propertyId.domain,
                slotIndex: propertyId.slotIndex,
                componentIndex: componentIndex,
                frameIndex: frameIndex,
                value: valuesByFrame[frameIndex]![componentIndex],
                interpolation: EngineAnimationInterpolationMode.linear,
                inTangentMode: EngineAnimationTangentMode.auto,
                outTangentMode: EngineAnimationTangentMode.auto,
                inTangentSlope: 0,
                outTangentSlope: 0,
              ),
          ],
        ),
    ],
  );
}

EngineCompositionTimelineSnapshot _timelineWithRasterLayers({
  int compositionId = 1,
  required int activeLayerId,
  required List<EngineRasterLayerTimelineSnapshot> rasterLayers,
}) {
  return EngineCompositionTimelineSnapshot(
    compositionId: compositionId,
    activeLayerId: activeLayerId,
    activeFrame: 0,
    durationFrames: 60,
    fpsNumerator: 24,
    fpsDenominator: 1,
    rasterLayers: rasterLayers,
  );
}

EngineRasterLayerTimelineSnapshot _rasterTimeline({
  int compositionId = 1,
  required int layerId,
  required List<EngineExposureSpanSnapshot> exposures,
}) {
  return EngineRasterLayerTimelineSnapshot(
    compositionId: compositionId,
    layerId: layerId,
    creationMode: EngineExposureCreationMode.holdUntilNext,
    fixedExposureLength: 2,
    preBehavior: EnginePrePostBehavior.none,
    postBehavior: EnginePrePostBehavior.none,
    exposures: exposures,
  );
}

EngineLayerSnapshot _copyLayer(
  EngineLayerSnapshot layer, {
  bool? visible,
  bool? audioEnabled,
  EngineLayerBlendMode? blendMode,
  String? name,
  int? order,
  int? startFrame,
  int? endFrameExclusive,
  int? maskCount,
  bool? isMaskSource,
  int? maskTargetLayerId,
  double? anchorX,
  double? anchorY,
  double? positionX,
  double? positionY,
  double? scaleX,
  double? scaleY,
  double? rotationDegrees,
  double? opacity,
}) {
  return EngineLayerSnapshot(
    compositionId: layer.compositionId,
    id: layer.id,
    order: order ?? layer.order,
    kind: layer.kind,
    name: name ?? layer.name,
    visible: visible ?? layer.visible,
    audioEnabled: audioEnabled ?? layer.audioEnabled,
    fxCount: layer.fxCount,
    blendMode: blendMode ?? layer.blendMode,
    sourceCompositionId: layer.sourceCompositionId,
    maskCount: maskCount ?? layer.maskCount,
    isMaskSource: isMaskSource ?? layer.isMaskSource,
    maskTargetLayerId: maskTargetLayerId ?? layer.maskTargetLayerId,
    startFrame: startFrame ?? layer.startFrame,
    endFrameExclusive: endFrameExclusive ?? layer.endFrameExclusive,
    anchorX: anchorX ?? layer.anchorX,
    anchorY: anchorY ?? layer.anchorY,
    positionX: positionX ?? layer.positionX,
    positionY: positionY ?? layer.positionY,
    scaleX: scaleX ?? layer.scaleX,
    scaleY: scaleY ?? layer.scaleY,
    rotationDegrees: rotationDegrees ?? layer.rotationDegrees,
    opacity: opacity ?? layer.opacity,
    mediaSourceType: layer.mediaSourceType,
    mediaWidth: layer.mediaWidth,
    mediaHeight: layer.mediaHeight,
    mediaDurationFrames: layer.mediaDurationFrames,
    mediaFpsNumerator: layer.mediaFpsNumerator,
    mediaFpsDenominator: layer.mediaFpsDenominator,
    mediaResolved: layer.mediaResolved,
    mediaMissing: layer.mediaMissing,
    audioSourceId: layer.audioSourceId,
    audioStreamIndex: layer.audioStreamIndex,
    audioSourceStartSample: layer.audioSourceStartSample,
    audioSourceLengthSamples: layer.audioSourceLengthSamples,
    audioGain: layer.audioGain,
    audioPan: layer.audioPan,
    audioMuted: layer.audioMuted,
    audioSolo: layer.audioSolo,
    solidR: layer.solidR,
    solidG: layer.solidG,
    solidB: layer.solidB,
    solidA: layer.solidA,
  );
}

class _TimelineEngineService extends EngineService {
  _TimelineEngineService({
    this.initialized = true,
    this.projectReady = true,
    this.failCreateCompositionLayer = false,
    this.failSetActiveFrame = false,
    this.setActiveFrameCompleter,
    this.failFrameCommand = false,
    this.failTimelineRefresh = false,
    this.projectSnapshot,
    required List<EngineLayerSnapshot> layers,
  }) : layers = List<EngineLayerSnapshot>.from(layers),
       activeLayerId = layers.isEmpty ? 0 : layers.first.id;

  final bool initialized;
  final bool projectReady;
  final bool failCreateCompositionLayer;
  final bool failSetActiveFrame;
  final Completer<void>? setActiveFrameCompleter;
  Completer<void>? setPreviewPlaybackCompleter;
  final bool failFrameCommand;
  final bool failTimelineRefresh;
  final EngineProjectSnapshot? projectSnapshot;
  List<EngineLayerSnapshot> layers;
  int activeLayerId;
  int activeFrame = 0;
  int nextLayerId = 100;
  final List<int> layerQueries = [];
  final List<int> timelineQueries = [];
  final List<(int compositionId, int layerId)> activeLayerCalls = [];
  final List<(int compositionId, int frameIndex)> activeFrameCalls = [];
  final List<
    (
      int compositionId,
      int layerId,
      EngineTransformTargetKind,
      int sourceInstanceId,
    )
  >
  transformQueries = [];
  final List<EngineTransformOverride> transformSetCalls = [];
  final List<({int compositionId, int frameIndex, int generation})>
  previewFrameCalls = [];
  final List<(int compositionId, bool playing)> previewPlaybackCalls = [];
  final StreamController<EnginePresentationEvent> _presentationEvents =
      StreamController<EnginePresentationEvent>.broadcast();
  final List<(int compositionId, int layerId, bool visible)> visibilityCalls =
      [];
  final List<(int compositionId, int layerId, bool audioEnabled)>
  audioEnabledCalls = [];
  final List<(int compositionId, int layerId, EngineLayerBlendMode blendMode)>
  blendModeCalls = [];
  final List<
    (int compositionId, int targetLayerId, int sourceLayerId, int? slotId)
  >
  assignMaskCalls = [];
  final List<(int compositionId, int targetLayerId, int slotId)>
  removeMaskCalls = [];
  final List<(int compositionId, int targetLayerId, int slotId, bool enabled)>
  maskEnabledCalls = [];
  final List<(int compositionId, int targetLayerId, int slotId, bool inverted)>
  maskInvertedCalls = [];
  final List<
    (int compositionId, int targetLayerId, int slotId, EngineLayerMaskMode mode)
  >
  maskModeCalls = [];
  final List<(int compositionId, int targetLayerId, int slotId, double opacity)>
  maskOpacityCalls = [];
  final List<
    (int compositionId, int targetLayerId, int slotId, double featherRadius)
  >
  maskFeatherCalls = [];
  final List<
    (int compositionId, int targetLayerId, int slotId, int beforeSlotId)
  >
  maskReorderCalls = [];
  final List<
    (
      int compositionId,
      int layerId,
      double positionX,
      double positionY,
      double scaleX,
      double scaleY,
      double rotationDegrees,
      double anchorX,
      double anchorY,
      double opacity,
    )
  >
  layerPropertiesCalls = [];
  final List<
    (int compositionId, int layerId, int startFrame, int endFrameExclusive)
  >
  layerFrameRangeCalls = [];
  final List<
    (
      int compositionId,
      int layerId,
      int originalStartFrame,
      int startFrame,
      int endFrameExclusive,
    )
  >
  exposureFrameRangeCalls = [];
  final Map<int, EngineRasterLayerTimelineSnapshot> rasterTimelineOverrides =
      {};
  final Map<int, EngineLayerMaskStackSnapshot> maskStacksByTargetLayerId = {};
  final Map<int, EngineLayerEffectStackSnapshot> effectStacksByLayerId = {};
  final Map<int, List<EngineAnimatedPropertyGroupSnapshot>>
  animatedPropertyGroupOverrides = {};
  final List<int> createRasterLayerCalls = [];
  final List<(int compositionId, int sourceCompositionId)>
  createCompositionLayerCalls = [];
  final List<({int compositionId, List<int> layerIds, String name})>
  precomposeCalls = [];
  final List<(int compositionId, int layerId, String name)> renameCalls = [];
  final List<(int compositionId, int layerId)> deleteCalls = [];
  final List<(int compositionId, int layerId, int beforeLayerId)> moveCalls =
      [];
  final List<(String command, int compositionId, int layerId, int frameIndex)>
  frameCommandCalls = [];
  final List<Uint8List> releasedNativeUndoTokens = [];
  final List<Uint8List> undoFrameCreationTokens = [];
  final List<Uint8List> redoFrameCreationTokens = [];
  final List<
    ({
      int compositionId,
      EngineRasterCelEditOperation operation,
      List<EngineRasterCelEditSpan> spans,
    })
  >
  batchEditForUndoCalls = [];
  final List<
    (
      int compositionId,
      int layerId,
      EngineExposureCreationMode creationMode,
      int fixedExposureLength,
      EnginePrePostBehavior preBehavior,
      EnginePrePostBehavior postBehavior,
    )
  >
  exposureOptionsCalls = [];
  final Map<
    (
      int compositionId,
      int layerId,
      EngineTransformTargetKind targetKind,
      int sourceInstanceId,
    ),
    EngineTransformOverride
  >
  transformOverrides = {};

  @override
  EngineState build() => EngineState(
    initialized: initialized,
    textureId: initialized ? 1 : -1,
    projectSnapshot: projectReady
        ? projectSnapshot ?? _twoCompositionSnapshot()
        : null,
  );

  @override
  Future<EngineCompositionLayerList> getCompositionLayers(
    int compositionId,
  ) async {
    layerQueries.add(compositionId);
    final compositionLayers = [
      for (final layer in layers)
        if (layer.compositionId == compositionId) layer,
    ];
    final localActiveLayerId =
        compositionLayers.any((layer) => layer.id == activeLayerId)
        ? activeLayerId
        : 0;
    return EngineCompositionLayerList(
      compositionId: compositionId,
      activeLayerId: localActiveLayerId,
      layers: compositionLayers,
    );
  }

  @override
  Future<EngineCompositionTimelineSnapshot> getCompositionTimeline(
    int compositionId,
  ) async {
    timelineQueries.add(compositionId);
    if (failTimelineRefresh) {
      throw const FormatException('timeline parse rejected');
    }
    final snapshot = projectSnapshot ?? _twoCompositionSnapshot();
    final composition = snapshot.compositions.firstWhere(
      (composition) => composition.id == compositionId,
      orElse: () => snapshot.compositions.first,
    );
    return EngineCompositionTimelineSnapshot(
      compositionId: compositionId,
      activeLayerId: activeLayerId,
      activeFrame: activeFrame,
      durationFrames: composition.durationFrames,
      fpsNumerator: composition.fpsNumerator,
      fpsDenominator: composition.fpsDenominator,
      rasterLayers: [
        for (final layer in layers)
          if (layer.compositionId == compositionId &&
              layer.kind == EngineLayerKind.raster)
            rasterTimelineOverrides[layer.id] ??
                EngineRasterLayerTimelineSnapshot(
                  compositionId: compositionId,
                  layerId: layer.id,
                  creationMode: EngineExposureCreationMode.holdUntilNext,
                  fixedExposureLength: 2,
                  preBehavior: EnginePrePostBehavior.none,
                  postBehavior: EnginePrePostBehavior.none,
                  exposures: [
                    EngineExposureSpanSnapshot(
                      compositionId: compositionId,
                      layerId: layer.id,
                      start: 0,
                      length: 24,
                      drawingId: layer.id,
                      isBlank: false,
                    ),
                  ],
                ),
      ],
      animatedPropertyGroups: [
        for (final layer in layers)
          if (layer.compositionId == compositionId)
            ...?animatedPropertyGroupOverrides[layer.id],
      ],
    );
  }

  @override
  Future<void> setActiveLayer({
    required int compositionId,
    required int layerId,
  }) async {
    activeLayerCalls.add((compositionId, layerId));
    activeLayerId = layerId;
  }

  @override
  Future<void> setActiveFrame({
    required int compositionId,
    required int frameIndex,
  }) async {
    activeFrameCalls.add((compositionId, frameIndex));
    await setActiveFrameCompleter?.future;
    if (failSetActiveFrame) {
      throw StateError('scrub rejected');
    }
    activeFrame = frameIndex;
  }

  @override
  Future<void> requestPreviewFrame({
    required int compositionId,
    required int frameIndex,
    required int generation,
  }) async {
    previewFrameCalls.add((
      compositionId: compositionId,
      frameIndex: frameIndex,
      generation: generation,
    ));
    await setActiveFrameCompleter?.future;
    if (failSetActiveFrame) {
      throw StateError('scrub rejected');
    }
    activeFrame = frameIndex;
  }

  @override
  Future<void> setPreviewFrameDropPolicy({
    required bool allowFrameDrop,
  }) async {}

  @override
  Stream<EnginePresentationEvent> get presentationEvents =>
      _presentationEvents.stream;

  @override
  Future<void> setPreviewPlaybackActive({
    required int compositionId,
    required bool playing,
  }) async {
    previewPlaybackCalls.add((compositionId, playing));
    await setPreviewPlaybackCompleter?.future;
    if (failSetActiveFrame) {
      throw StateError('playback rejected');
    }
  }

  void publishPresentationEvent({
    required int compositionId,
    required int frameIndex,
    int renderTimeUs = 1200,
    int readbackTimeUs = 300,
    int publishTimeUs = 40,
    bool contentRendered = true,
    String reason = 'published',
  }) {
    activeFrame = frameIndex;
    _presentationEvents.add(
      EnginePresentationEvent(
        compositionId: compositionId,
        frameIndex: frameIndex,
        renderTimeUs: renderTimeUs,
        readbackTimeUs: readbackTimeUs,
        publishTimeUs: publishTimeUs,
        contentRendered: contentRendered,
        reason: reason,
      ),
    );
  }

  @override
  Future<Uint8List> createBlankFrameForUndo({
    required int compositionId,
    required int layerId,
    required int frameIndex,
  }) async {
    frameCommandCalls.add((
      'createBlankFrame',
      compositionId,
      layerId,
      frameIndex,
    ));
    if (failFrameCommand) {
      throw StateError('frame command rejected');
    }
    return Uint8List.fromList(<int>[1, 2, 3]);
  }

  @override
  Future<Uint8List> duplicateDrawingForUndo({
    required int compositionId,
    required int layerId,
    required int frameIndex,
  }) async {
    frameCommandCalls.add((
      'duplicateDrawing',
      compositionId,
      layerId,
      frameIndex,
    ));
    if (failFrameCommand) {
      throw StateError('frame command rejected');
    }
    return Uint8List.fromList(<int>[4, 5, 6]);
  }

  @override
  Future<void> undoFrameCreation(Uint8List snapshotPair) async {
    undoFrameCreationTokens.add(Uint8List.fromList(snapshotPair));
  }

  @override
  Future<void> redoFrameCreation(Uint8List snapshotPair) async {
    redoFrameCreationTokens.add(Uint8List.fromList(snapshotPair));
  }

  @override
  Future<void> releaseNativeUndoToken(Uint8List token) async {
    releasedNativeUndoTokens.add(Uint8List.fromList(token));
  }

  @override
  Future<Uint8List> insertHoldFrameForUndo({
    required int compositionId,
    required int layerId,
    required int frameIndex,
  }) async {
    frameCommandCalls.add((
      'insertHoldFrame',
      compositionId,
      layerId,
      frameIndex,
    ));
    if (failFrameCommand) {
      throw StateError('frame command rejected');
    }
    return Uint8List.fromList(<int>[7, 8, 9]);
  }

  @override
  Future<Uint8List> clearExposureForUndo({
    required int compositionId,
    required int layerId,
    required int frameIndex,
  }) async {
    frameCommandCalls.add((
      'clearExposure',
      compositionId,
      layerId,
      frameIndex,
    ));
    if (failFrameCommand) {
      throw StateError('frame command rejected');
    }
    return Uint8List.fromList(<int>[10, 11, 12]);
  }

  @override
  Future<void> setPaintLayerExposureOptions({
    required int compositionId,
    required int layerId,
    required EngineExposureCreationMode creationMode,
    required int fixedExposureLength,
    required EnginePrePostBehavior preBehavior,
    required EnginePrePostBehavior postBehavior,
  }) async {
    exposureOptionsCalls.add((
      compositionId,
      layerId,
      creationMode,
      fixedExposureLength,
      preBehavior,
      postBehavior,
    ));
  }

  @override
  Future<void> setLayerVisible({
    required int compositionId,
    required int layerId,
    required bool visible,
  }) async {
    visibilityCalls.add((compositionId, layerId, visible));
    layers = [
      for (final layer in layers)
        if (layer.id == layerId) _copyLayer(layer, visible: visible) else layer,
    ];
  }

  @override
  Future<void> setLayerAudioEnabled({
    required int compositionId,
    required int layerId,
    required bool audioEnabled,
  }) async {
    audioEnabledCalls.add((compositionId, layerId, audioEnabled));
    layers = [
      for (final layer in layers)
        if (layer.id == layerId)
          _copyLayer(layer, audioEnabled: audioEnabled)
        else
          layer,
    ];
  }

  @override
  Future<void> setLayerFrameRange({
    required int compositionId,
    required int layerId,
    required int startFrame,
    required int endFrameExclusive,
  }) async {
    layerFrameRangeCalls.add((
      compositionId,
      layerId,
      startFrame,
      endFrameExclusive,
    ));
    layers = [
      for (final layer in layers)
        if (layer.id == layerId)
          _copyLayer(
            layer,
            startFrame: startFrame,
            endFrameExclusive: endFrameExclusive,
          )
        else
          layer,
    ];
  }

  @override
  Future<void> setLayerBlendMode({
    required int compositionId,
    required int layerId,
    required EngineLayerBlendMode blendMode,
  }) async {
    blendModeCalls.add((compositionId, layerId, blendMode));
    layers = [
      for (final layer in layers)
        if (layer.id == layerId)
          _copyLayer(layer, blendMode: blendMode)
        else
          layer,
    ];
  }

  @override
  Future<EngineLayerMaskStackSnapshot> getLayerMaskStack(
    int compositionId,
    int layerId,
  ) async {
    return maskStacksByTargetLayerId[layerId] ??
        EngineLayerMaskStackSnapshot(
          compositionId: compositionId,
          targetLayerId: layerId,
          slots: const [],
        );
  }

  @override
  Future<EngineLayerEffectStackSnapshot> getLayerEffectStack({
    required int compositionId,
    required int layerId,
  }) async {
    return effectStacksByLayerId[layerId] ??
        EngineLayerEffectStackSnapshot(
          compositionId: compositionId,
          layerId: layerId,
          effects: const [],
        );
  }

  @override
  Future<List<EngineEffectPackageInfo>> getEffectPackageList() async {
    return const <EngineEffectPackageInfo>[];
  }

  @override
  Future<void> assignLayerMask({
    required int compositionId,
    required int targetLayerId,
    required int sourceLayerId,
    int? slotId,
  }) async {
    final resolvedSlotId = slotId ?? _nextMaskSlotId();
    assignMaskCalls.add((compositionId, targetLayerId, sourceLayerId, slotId));
    final current =
        maskStacksByTargetLayerId[targetLayerId] ??
        EngineLayerMaskStackSnapshot(
          compositionId: compositionId,
          targetLayerId: targetLayerId,
          slots: const [],
        );
    maskStacksByTargetLayerId[targetLayerId] = _maskStack(
      compositionId: compositionId,
      targetLayerId: targetLayerId,
      slots: [
        ...current.slots,
        EngineLayerMaskSlotSnapshot(
          compositionId: compositionId,
          targetLayerId: targetLayerId,
          slotId: resolvedSlotId,
          order: current.slots.length,
          sourceLayerId: sourceLayerId,
          enabled: true,
          inverted: false,
          opacity: 1.0,
          featherRadius: 0.0,
        ),
      ],
    );
    _syncMaskSummaryFlags();
  }

  @override
  Future<void> removeLayerMask({
    required int compositionId,
    required int targetLayerId,
    required int slotId,
  }) async {
    removeMaskCalls.add((compositionId, targetLayerId, slotId));
    final current = maskStacksByTargetLayerId[targetLayerId];
    if (current == null) {
      return;
    }
    final nextSlots = [
      for (final slot in current.slots)
        if (slot.slotId != slotId) slot,
    ];
    if (nextSlots.isEmpty) {
      maskStacksByTargetLayerId.remove(targetLayerId);
    } else {
      maskStacksByTargetLayerId[targetLayerId] = _maskStack(
        compositionId: current.compositionId,
        targetLayerId: current.targetLayerId,
        slots: nextSlots,
      );
    }
    _syncMaskSummaryFlags();
  }

  @override
  Future<void> setLayerMaskEnabled({
    required int compositionId,
    required int targetLayerId,
    required int slotId,
    required bool enabled,
  }) async {
    maskEnabledCalls.add((compositionId, targetLayerId, slotId, enabled));
    final current = maskStacksByTargetLayerId[targetLayerId];
    if (current == null) {
      return;
    }
    maskStacksByTargetLayerId[targetLayerId] = _maskStack(
      compositionId: current.compositionId,
      targetLayerId: current.targetLayerId,
      slots: [
        for (final slot in current.slots)
          if (slot.slotId == slotId)
            EngineLayerMaskSlotSnapshot(
              compositionId: slot.compositionId,
              targetLayerId: slot.targetLayerId,
              slotId: slot.slotId,
              order: slot.order,
              sourceLayerId: slot.sourceLayerId,
              enabled: enabled,
              inverted: slot.inverted,
              mode: slot.mode,
              opacity: slot.opacity,
              featherRadius: slot.featherRadius,
            )
          else
            slot,
      ],
    );
    _syncMaskSummaryFlags();
  }

  @override
  Future<void> setLayerMaskInverted({
    required int compositionId,
    required int targetLayerId,
    required int slotId,
    required bool inverted,
  }) async {
    maskInvertedCalls.add((compositionId, targetLayerId, slotId, inverted));
    final current = maskStacksByTargetLayerId[targetLayerId];
    if (current == null) {
      return;
    }
    maskStacksByTargetLayerId[targetLayerId] = _maskStack(
      compositionId: current.compositionId,
      targetLayerId: current.targetLayerId,
      slots: [
        for (final slot in current.slots)
          if (slot.slotId == slotId)
            EngineLayerMaskSlotSnapshot(
              compositionId: slot.compositionId,
              targetLayerId: slot.targetLayerId,
              slotId: slot.slotId,
              order: slot.order,
              sourceLayerId: slot.sourceLayerId,
              enabled: slot.enabled,
              inverted: inverted,
              mode: slot.mode,
              opacity: slot.opacity,
              featherRadius: slot.featherRadius,
            )
          else
            slot,
      ],
    );
    _syncMaskSummaryFlags();
  }

  @override
  Future<void> setLayerMaskMode({
    required int compositionId,
    required int targetLayerId,
    required int slotId,
    required EngineLayerMaskMode mode,
  }) async {
    maskModeCalls.add((compositionId, targetLayerId, slotId, mode));
    final current = maskStacksByTargetLayerId[targetLayerId];
    if (current == null) {
      return;
    }
    maskStacksByTargetLayerId[targetLayerId] = _maskStack(
      compositionId: current.compositionId,
      targetLayerId: current.targetLayerId,
      slots: [
        for (final slot in current.slots)
          if (slot.slotId == slotId)
            EngineLayerMaskSlotSnapshot(
              compositionId: slot.compositionId,
              targetLayerId: slot.targetLayerId,
              slotId: slot.slotId,
              order: slot.order,
              sourceLayerId: slot.sourceLayerId,
              enabled: mode != EngineLayerMaskMode.none,
              inverted: slot.inverted,
              mode: mode,
              opacity: slot.opacity,
              featherRadius: slot.featherRadius,
            )
          else
            slot,
      ],
    );
    _syncMaskSummaryFlags();
  }

  @override
  Future<void> setLayerMaskOpacity({
    required int compositionId,
    required int targetLayerId,
    required int slotId,
    required double opacity,
  }) async {
    maskOpacityCalls.add((compositionId, targetLayerId, slotId, opacity));
    final current = maskStacksByTargetLayerId[targetLayerId];
    if (current == null) {
      return;
    }
    maskStacksByTargetLayerId[targetLayerId] = _maskStack(
      compositionId: current.compositionId,
      targetLayerId: current.targetLayerId,
      slots: [
        for (final slot in current.slots)
          if (slot.slotId == slotId)
            EngineLayerMaskSlotSnapshot(
              compositionId: slot.compositionId,
              targetLayerId: slot.targetLayerId,
              slotId: slot.slotId,
              order: slot.order,
              sourceLayerId: slot.sourceLayerId,
              enabled: slot.enabled,
              inverted: slot.inverted,
              mode: slot.mode,
              opacity: opacity,
              featherRadius: slot.featherRadius,
            )
          else
            slot,
      ],
    );
    _syncMaskSummaryFlags();
  }

  @override
  Future<void> setLayerMaskFeather({
    required int compositionId,
    required int targetLayerId,
    required int slotId,
    required double featherRadius,
  }) async {
    maskFeatherCalls.add((compositionId, targetLayerId, slotId, featherRadius));
    final current = maskStacksByTargetLayerId[targetLayerId];
    if (current == null) {
      return;
    }
    maskStacksByTargetLayerId[targetLayerId] = _maskStack(
      compositionId: current.compositionId,
      targetLayerId: current.targetLayerId,
      slots: [
        for (final slot in current.slots)
          if (slot.slotId == slotId)
            EngineLayerMaskSlotSnapshot(
              compositionId: slot.compositionId,
              targetLayerId: slot.targetLayerId,
              slotId: slot.slotId,
              order: slot.order,
              sourceLayerId: slot.sourceLayerId,
              enabled: slot.enabled,
              inverted: slot.inverted,
              mode: slot.mode,
              opacity: slot.opacity,
              featherRadius: featherRadius < 0 ? 0 : featherRadius,
            )
          else
            slot,
      ],
    );
    _syncMaskSummaryFlags();
  }

  @override
  Future<void> reorderLayerMask({
    required int compositionId,
    required int targetLayerId,
    required int slotId,
    required int beforeSlotId,
  }) async {
    maskReorderCalls.add((compositionId, targetLayerId, slotId, beforeSlotId));
    final current = maskStacksByTargetLayerId[targetLayerId];
    if (current == null) {
      return;
    }
    final slots = [...current.slots];
    final fromIndex = slots.indexWhere((slot) => slot.slotId == slotId);
    if (fromIndex < 0) {
      return;
    }
    final moved = slots.removeAt(fromIndex);
    final insertIndex = beforeSlotId == 0
        ? slots.length
        : slots.indexWhere((slot) => slot.slotId == beforeSlotId);
    slots.insert(insertIndex < 0 ? slots.length : insertIndex, moved);
    maskStacksByTargetLayerId[targetLayerId] = _maskStack(
      compositionId: current.compositionId,
      targetLayerId: current.targetLayerId,
      slots: slots,
    );
    _syncMaskSummaryFlags();
  }

  @override
  Future<void> setLayerProperties({
    required int compositionId,
    required int layerId,
    required double positionX,
    required double positionY,
    required double scaleX,
    required double scaleY,
    required double rotationDegrees,
    required double anchorX,
    required double anchorY,
    required double opacity,
  }) async {
    layerPropertiesCalls.add((
      compositionId,
      layerId,
      positionX,
      positionY,
      scaleX,
      scaleY,
      rotationDegrees,
      anchorX,
      anchorY,
      opacity,
    ));
    layers = [
      for (final layer in layers)
        if (layer.id == layerId)
          _copyLayer(
            layer,
            positionX: positionX,
            positionY: positionY,
            scaleX: scaleX,
            scaleY: scaleY,
            rotationDegrees: rotationDegrees,
            anchorX: anchorX,
            anchorY: anchorY,
            opacity: opacity,
          )
        else
          layer,
    ];
  }

  @override
  Future<EngineTransformOverride> getTransform({
    required int compositionId,
    required int layerId,
    required EngineTransformTargetKind targetKind,
    required int sourceInstanceId,
  }) async {
    transformQueries.add((
      compositionId,
      layerId,
      targetKind,
      sourceInstanceId,
    ));
    return transformOverrides[(
          compositionId,
          layerId,
          targetKind,
          sourceInstanceId,
        )] ??
        EngineTransformOverride(
          compositionId: compositionId,
          layerId: layerId,
          targetKind: targetKind,
          sourceInstanceId: sourceInstanceId,
          anchorX: 0,
          anchorY: 0,
          positionX: 0,
          positionY: 0,
          scaleX: 1,
          scaleY: 1,
          rotationRadians: 0,
        );
  }

  @override
  Future<void> setTransform(EngineTransformOverride transform) async {
    transformSetCalls.add(transform);
    transformOverrides[(
          transform.compositionId,
          transform.layerId,
          transform.targetKind,
          transform.sourceInstanceId,
        )] =
        transform;
  }

  @override
  Future<void> resetTransform({
    required int compositionId,
    required int layerId,
    required EngineTransformTargetKind targetKind,
    required int sourceInstanceId,
  }) async {
    transformOverrides.remove((
      compositionId,
      layerId,
      targetKind,
      sourceInstanceId,
    ));
  }

  @override
  Future<void> togglePropertyAnimation({
    required int compositionId,
    required int layerId,
    required EngineAnimatedPropertyDomain domain,
    required int slotIndex,
    required int componentIndex,
    int? effectInstanceId,
    String effectParameterId = '',
  }) async {
    final groups = List<EngineAnimatedPropertyGroupSnapshot>.from(
      animatedPropertyGroupOverrides[layerId] ?? const [],
    );
    final groupIndex = groups.indexWhere(
      (group) =>
          group.domain == domain &&
          group.slotIndex == slotIndex &&
          group.effectInstanceId == effectInstanceId,
    );
    final existingChannels = groupIndex >= 0
        ? List<EngineAnimatedPropertyChannelSnapshot>.from(
            groups[groupIndex].channels,
          )
        : <EngineAnimatedPropertyChannelSnapshot>[];
    final channelIndex = existingChannels.indexWhere(
      (channel) => channel.componentIndex == componentIndex,
    );
    if (channelIndex >= 0 &&
        existingChannels[channelIndex].keyframes.isNotEmpty) {
      existingChannels.removeAt(channelIndex);
    } else {
      final layer = layers.firstWhere((entry) => entry.id == layerId);
      existingChannels.removeWhere(
        (channel) => channel.componentIndex == componentIndex,
      );
      existingChannels.add(
        EngineAnimatedPropertyChannelSnapshot(
          compositionId: compositionId,
          layerId: layerId,
          domain: domain,
          slotIndex: slotIndex,
          componentIndex: componentIndex,
          effectInstanceId: effectInstanceId,
          keyframes: [
            EngineAnimationKeyframeSnapshot(
              compositionId: compositionId,
              layerId: layerId,
              domain: domain,
              slotIndex: slotIndex,
              componentIndex: componentIndex,
              effectInstanceId: effectInstanceId,
              frameIndex: activeFrame,
              value: _propertyValueFor(
                layer,
                domain: domain,
                slotIndex: slotIndex,
                componentIndex: componentIndex,
              ),
              interpolation: EngineAnimationInterpolationMode.linear,
              inTangentMode: EngineAnimationTangentMode.auto,
              outTangentMode: EngineAnimationTangentMode.auto,
              inTangentSlope: 0,
              outTangentSlope: 0,
            ),
          ],
        ),
      );
    }
    _writeAnimatedChannels(
      layerId: layerId,
      compositionId: compositionId,
      domain: domain,
      slotIndex: slotIndex,
      effectInstanceId: effectInstanceId,
      channels: existingChannels,
    );
  }

  @override
  Future<void> setPropertyKeyframe({
    required int compositionId,
    required int layerId,
    required EngineAnimatedPropertyDomain domain,
    required int slotIndex,
    required int componentIndex,
    int? effectInstanceId,
    String effectParameterId = '',
    int? frameIndex,
    int? timeUnits,
    required double value,
  }) async {
    final resolvedTimeUnits = _resolveTimeUnits(
      frames: frameIndex == null ? null : [frameIndex],
      timeUnits: timeUnits == null ? null : [timeUnits],
    ).single;
    final channels = _channelsFor(
      layerId: layerId,
      domain: domain,
      slotIndex: slotIndex,
      effectInstanceId: effectInstanceId,
    );
    final channelIndex = channels.indexWhere(
      (channel) => channel.componentIndex == componentIndex,
    );
    final keyframes = channelIndex >= 0
        ? List<EngineAnimationKeyframeSnapshot>.from(
            channels[channelIndex].keyframes,
          )
        : <EngineAnimationKeyframeSnapshot>[];
    keyframes.removeWhere(
      (keyframe) => keyframe.timeUnits == resolvedTimeUnits,
    );
    keyframes.add(
      EngineAnimationKeyframeSnapshot(
        compositionId: compositionId,
        layerId: layerId,
        domain: domain,
        slotIndex: slotIndex,
        componentIndex: componentIndex,
        effectInstanceId: effectInstanceId,
        timeUnits: resolvedTimeUnits,
        value: value,
        interpolation: EngineAnimationInterpolationMode.linear,
        inTangentMode: EngineAnimationTangentMode.auto,
        outTangentMode: EngineAnimationTangentMode.auto,
        inTangentSlope: 0,
        outTangentSlope: 0,
      ),
    );
    keyframes.sort((left, right) => left.timeUnits.compareTo(right.timeUnits));
    if (channelIndex >= 0) {
      channels[channelIndex] = EngineAnimatedPropertyChannelSnapshot(
        compositionId: compositionId,
        layerId: layerId,
        domain: domain,
        slotIndex: slotIndex,
        componentIndex: componentIndex,
        effectInstanceId: effectInstanceId,
        keyframes: keyframes,
      );
    } else {
      channels.add(
        EngineAnimatedPropertyChannelSnapshot(
          compositionId: compositionId,
          layerId: layerId,
          domain: domain,
          slotIndex: slotIndex,
          componentIndex: componentIndex,
          effectInstanceId: effectInstanceId,
          keyframes: keyframes,
        ),
      );
    }
    _writeAnimatedChannels(
      layerId: layerId,
      compositionId: compositionId,
      domain: domain,
      slotIndex: slotIndex,
      effectInstanceId: effectInstanceId,
      channels: channels,
    );
  }

  @override
  Future<void> deletePropertyKeyframes({
    required int compositionId,
    required int layerId,
    required EngineAnimatedPropertyDomain domain,
    required int slotIndex,
    required int componentIndex,
    int? effectInstanceId,
    String effectParameterId = '',
    List<int>? frames,
    List<int>? timeUnits,
  }) async {
    final resolvedTimeUnits = _resolveTimeUnits(
      frames: frames,
      timeUnits: timeUnits,
    );
    final channels = _channelsFor(
      layerId: layerId,
      domain: domain,
      slotIndex: slotIndex,
      effectInstanceId: effectInstanceId,
    );
    final channelIndex = channels.indexWhere(
      (channel) => channel.componentIndex == componentIndex,
    );
    if (channelIndex < 0) {
      return;
    }
    final keyframes = channels[channelIndex].keyframes
        .where((keyframe) => !resolvedTimeUnits.contains(keyframe.timeUnits))
        .toList(growable: false);
    if (keyframes.isEmpty) {
      channels.removeAt(channelIndex);
    } else {
      channels[channelIndex] = EngineAnimatedPropertyChannelSnapshot(
        compositionId: compositionId,
        layerId: layerId,
        domain: domain,
        slotIndex: slotIndex,
        componentIndex: componentIndex,
        effectInstanceId: effectInstanceId,
        keyframes: keyframes,
      );
    }
    _writeAnimatedChannels(
      layerId: layerId,
      compositionId: compositionId,
      domain: domain,
      slotIndex: slotIndex,
      effectInstanceId: effectInstanceId,
      channels: channels,
    );
  }

  @override
  Future<void> movePropertyKeyframes({
    required int compositionId,
    required int layerId,
    required EngineAnimatedPropertyDomain domain,
    required int slotIndex,
    required int componentIndex,
    int? effectInstanceId,
    String effectParameterId = '',
    List<int>? frames,
    List<int>? timeUnits,
    int? frameDelta,
    int? timeDeltaUnits,
  }) async {
    final resolvedTimeUnits = _resolveTimeUnits(
      frames: frames,
      timeUnits: timeUnits,
    );
    final resolvedTimeDeltaUnits =
        timeDeltaUnits ??
        ((frameDelta ?? 0) * engineAnimationTimeUnitsPerFrame);
    final channels = _channelsFor(
      layerId: layerId,
      domain: domain,
      slotIndex: slotIndex,
      effectInstanceId: effectInstanceId,
    );
    final channelIndex = channels.indexWhere(
      (channel) => channel.componentIndex == componentIndex,
    );
    if (channelIndex < 0) {
      return;
    }
    final keyframes = [
      for (final keyframe in channels[channelIndex].keyframes)
        if (resolvedTimeUnits.contains(keyframe.timeUnits))
          EngineAnimationKeyframeSnapshot(
            compositionId: keyframe.compositionId,
            layerId: keyframe.layerId,
            domain: keyframe.domain,
            slotIndex: keyframe.slotIndex,
            componentIndex: keyframe.componentIndex,
            effectInstanceId: keyframe.effectInstanceId,
            timeUnits: keyframe.timeUnits + resolvedTimeDeltaUnits,
            value: keyframe.value,
            interpolation: keyframe.interpolation,
            inTangentMode: keyframe.inTangentMode,
            outTangentMode: keyframe.outTangentMode,
            inTangentSlope: keyframe.inTangentSlope,
            outTangentSlope: keyframe.outTangentSlope,
          )
        else
          keyframe,
    ]..sort((left, right) => left.timeUnits.compareTo(right.timeUnits));
    channels[channelIndex] = EngineAnimatedPropertyChannelSnapshot(
      compositionId: compositionId,
      layerId: layerId,
      domain: domain,
      slotIndex: slotIndex,
      componentIndex: componentIndex,
      effectInstanceId: effectInstanceId,
      keyframes: keyframes,
    );
    _writeAnimatedChannels(
      layerId: layerId,
      compositionId: compositionId,
      domain: domain,
      slotIndex: slotIndex,
      effectInstanceId: effectInstanceId,
      channels: channels,
    );
  }

  @override
  Future<void> setKeyframeInterpolation({
    required int compositionId,
    required int layerId,
    required EngineAnimatedPropertyDomain domain,
    required int slotIndex,
    required int componentIndex,
    int? effectInstanceId,
    String effectParameterId = '',
    List<int>? frames,
    List<int>? timeUnits,
    required EngineAnimationInterpolationMode interpolation,
  }) async {
    final resolvedTimeUnits = _resolveTimeUnits(
      frames: frames,
      timeUnits: timeUnits,
    );
    final channels = _channelsFor(
      layerId: layerId,
      domain: domain,
      slotIndex: slotIndex,
      effectInstanceId: effectInstanceId,
    );
    final channelIndex = channels.indexWhere(
      (channel) => channel.componentIndex == componentIndex,
    );
    if (channelIndex < 0) {
      return;
    }
    final keyframes = [
      for (final keyframe in channels[channelIndex].keyframes)
        resolvedTimeUnits.contains(keyframe.timeUnits)
            ? EngineAnimationKeyframeSnapshot(
                compositionId: keyframe.compositionId,
                layerId: keyframe.layerId,
                domain: keyframe.domain,
                slotIndex: keyframe.slotIndex,
                componentIndex: keyframe.componentIndex,
                effectInstanceId: keyframe.effectInstanceId,
                timeUnits: keyframe.timeUnits,
                value: keyframe.value,
                interpolation: interpolation,
                inTangentMode: keyframe.inTangentMode,
                outTangentMode: keyframe.outTangentMode,
                inTangentSlope: keyframe.inTangentSlope,
                outTangentSlope: keyframe.outTangentSlope,
              )
            : keyframe,
    ];
    channels[channelIndex] = EngineAnimatedPropertyChannelSnapshot(
      compositionId: compositionId,
      layerId: layerId,
      domain: domain,
      slotIndex: slotIndex,
      componentIndex: componentIndex,
      effectInstanceId: effectInstanceId,
      keyframes: keyframes,
    );
    _writeAnimatedChannels(
      layerId: layerId,
      compositionId: compositionId,
      domain: domain,
      slotIndex: slotIndex,
      effectInstanceId: effectInstanceId,
      channels: channels,
    );
  }

  @override
  Future<void> setKeyframeTangents({
    required int compositionId,
    required int layerId,
    required EngineAnimatedPropertyDomain domain,
    required int slotIndex,
    required int componentIndex,
    int? effectInstanceId,
    String effectParameterId = '',
    List<int>? frames,
    List<int>? timeUnits,
    required EngineAnimationTangentMode inTangentMode,
    required EngineAnimationTangentMode outTangentMode,
    required double inTangentSlope,
    required double outTangentSlope,
    required double inTangentFrameDelta,
    required double outTangentFrameDelta,
  }) async {
    final resolvedTimeUnits = _resolveTimeUnits(
      frames: frames,
      timeUnits: timeUnits,
    );
    final channels = _channelsFor(
      layerId: layerId,
      domain: domain,
      slotIndex: slotIndex,
      effectInstanceId: effectInstanceId,
    );
    final channelIndex = channels.indexWhere(
      (channel) => channel.componentIndex == componentIndex,
    );
    if (channelIndex < 0) {
      return;
    }
    final keyframes = [
      for (final keyframe in channels[channelIndex].keyframes)
        resolvedTimeUnits.contains(keyframe.timeUnits)
            ? EngineAnimationKeyframeSnapshot(
                compositionId: keyframe.compositionId,
                layerId: keyframe.layerId,
                domain: keyframe.domain,
                slotIndex: keyframe.slotIndex,
                componentIndex: keyframe.componentIndex,
                effectInstanceId: keyframe.effectInstanceId,
                timeUnits: keyframe.timeUnits,
                value: keyframe.value,
                interpolation: keyframe.interpolation,
                inTangentMode: inTangentMode,
                outTangentMode: outTangentMode,
                inTangentSlope: inTangentSlope,
                outTangentSlope: outTangentSlope,
                inTangentFrameDelta: inTangentFrameDelta,
                outTangentFrameDelta: outTangentFrameDelta,
              )
            : keyframe,
    ];
    channels[channelIndex] = EngineAnimatedPropertyChannelSnapshot(
      compositionId: compositionId,
      layerId: layerId,
      domain: domain,
      slotIndex: slotIndex,
      componentIndex: componentIndex,
      effectInstanceId: effectInstanceId,
      keyframes: keyframes,
    );
    _writeAnimatedChannels(
      layerId: layerId,
      compositionId: compositionId,
      domain: domain,
      slotIndex: slotIndex,
      effectInstanceId: effectInstanceId,
      channels: channels,
    );
  }

  @override
  Future<Uint8List> setRasterExposureFrameRangeForUndo({
    required int compositionId,
    required int layerId,
    required int originalStartFrame,
    required int startFrame,
    required int endFrameExclusive,
  }) async {
    exposureFrameRangeCalls.add((
      compositionId,
      layerId,
      originalStartFrame,
      startFrame,
      endFrameExclusive,
    ));
    return Uint8List.fromList(<int>[13, 14, 15]);
  }

  @override
  Future<Uint8List> batchEditRasterExposuresForUndo({
    required int compositionId,
    required EngineRasterCelEditOperation operation,
    required List<EngineRasterCelEditSpan> spans,
  }) async {
    batchEditForUndoCalls.add((
      compositionId: compositionId,
      operation: operation,
      spans: List<EngineRasterCelEditSpan>.of(spans),
    ));
    return Uint8List.fromList(<int>[
      16,
      batchEditForUndoCalls.length & 0xff,
      operation.value & 0xff,
    ]);
  }

  @override
  Future<int> createRasterLayer({
    required int compositionId,
    EngineExposureCreationMode creationMode =
        EngineExposureCreationMode.holdUntilNext,
    int labelSlot = 0,
  }) async {
    createRasterLayerCalls.add(compositionId);
    final layerId = nextLayerId++;
    layers = [
      ...layers,
      EngineLayerSnapshot(
        compositionId: compositionId,
        id: layerId,
        order: layers.length,
        kind: EngineLayerKind.raster,
        name: 'Layer $layerId',
        visible: true,
        fxCount: 0,
        sourceCompositionId: 0,
        labelSlot: labelSlot,
        startFrame: 0,
        endFrameExclusive: (projectSnapshot ?? _twoCompositionSnapshot())
            .compositions
            .firstWhere((composition) => composition.id == compositionId)
            .durationFrames,
      ),
    ];
    activeLayerId = layerId;
    return layerId;
  }

  @override
  Future<int> createCompositionLayer({
    required int compositionId,
    required int sourceCompositionId,
    int labelSlot = 0,
  }) async {
    createCompositionLayerCalls.add((compositionId, sourceCompositionId));
    if (failCreateCompositionLayer) {
      throw StateError('cycle rejected');
    }
    final layerId = nextLayerId++;
    layers = [
      ...layers,
      EngineLayerSnapshot(
        compositionId: compositionId,
        id: layerId,
        order: layers.length,
        kind: EngineLayerKind.composition,
        name: 'Comp Layer $layerId',
        visible: true,
        fxCount: 0,
        sourceCompositionId: sourceCompositionId,
        labelSlot: labelSlot,
        startFrame: 0,
        endFrameExclusive: (projectSnapshot ?? _twoCompositionSnapshot())
            .compositions
            .firstWhere((composition) => composition.id == compositionId)
            .durationFrames,
      ),
    ];
    activeLayerId = layerId;
    return layerId;
  }

  @override
  Future<(int compositionId, int layerId)> precomposeLayers({
    required int compositionId,
    required List<int> layerIds,
    required String name,
    int labelSlot = 0,
  }) async {
    precomposeCalls.add((
      compositionId: compositionId,
      layerIds: layerIds,
      name: name,
    ));
    final newCompositionId = 3;
    final layerId = nextLayerId++;
    layers = _normalizeOrders([
      for (final layer in layers)
        if (!layerIds.contains(layer.id)) layer,
      EngineLayerSnapshot(
        compositionId: compositionId,
        id: layerId,
        order: layers.length,
        kind: EngineLayerKind.composition,
        name: name,
        visible: true,
        fxCount: 0,
        sourceCompositionId: newCompositionId,
        startFrame: 0,
        endFrameExclusive: (projectSnapshot ?? _twoCompositionSnapshot())
            .compositions
            .firstWhere((composition) => composition.id == compositionId)
            .durationFrames,
        labelSlot: labelSlot,
      ),
    ]);
    activeLayerId = layerId;
    return (newCompositionId, layerId);
  }

  @override
  Future<void> renameLayer({
    required int compositionId,
    required int layerId,
    required String name,
  }) async {
    renameCalls.add((compositionId, layerId, name));
    layers = [
      for (final layer in layers)
        if (layer.id == layerId) _copyLayer(layer, name: name) else layer,
    ];
  }

  @override
  Future<void> deleteLayer({
    required int compositionId,
    required int layerId,
  }) async {
    deleteCalls.add((compositionId, layerId));
    layers = _normalizeOrders([
      for (final layer in layers)
        if (layer.id != layerId) layer,
    ]);
    if (activeLayerId == layerId) {
      activeLayerId = layers.isEmpty ? 0 : layers.first.id;
    }
  }

  @override
  Future<Uint8List> deleteLayerForUndo({
    required int compositionId,
    required int layerId,
  }) async {
    await deleteLayer(compositionId: compositionId, layerId: layerId);
    return Uint8List.fromList(<int>[7, 8, 9]);
  }

  @override
  Future<void> restoreLayerFromUndoSnapshot(Uint8List snapshot) async {}

  @override
  Future<void> moveLayer({
    required int compositionId,
    required int layerId,
    required int beforeLayerId,
  }) async {
    moveCalls.add((compositionId, layerId, beforeLayerId));
    final movingIndex = layers.indexWhere((layer) => layer.id == layerId);
    if (movingIndex < 0) {
      return;
    }
    final moving = layers[movingIndex];
    final reordered = [
      for (final layer in layers)
        if (layer.id != layerId) layer,
    ];
    final insertionIndex = beforeLayerId == 0
        ? reordered.length
        : reordered.indexWhere((layer) => layer.id == beforeLayerId);
    reordered.insert(
      insertionIndex < 0 ? reordered.length : insertionIndex,
      moving,
    );
    layers = _normalizeOrders(reordered);
  }

  List<EngineAnimatedPropertyChannelSnapshot> _channelsFor({
    required int layerId,
    required EngineAnimatedPropertyDomain domain,
    required int slotIndex,
    int? effectInstanceId,
  }) {
    final groups = animatedPropertyGroupOverrides[layerId] ?? const [];
    for (final group in groups) {
      if (group.domain == domain &&
          group.slotIndex == slotIndex &&
          group.effectInstanceId == effectInstanceId) {
        return List<EngineAnimatedPropertyChannelSnapshot>.from(group.channels);
      }
    }
    return <EngineAnimatedPropertyChannelSnapshot>[];
  }

  void _writeAnimatedChannels({
    required int layerId,
    required int compositionId,
    required EngineAnimatedPropertyDomain domain,
    required int slotIndex,
    int? effectInstanceId,
    required List<EngineAnimatedPropertyChannelSnapshot> channels,
  }) {
    final groups =
        List<EngineAnimatedPropertyGroupSnapshot>.from(
          animatedPropertyGroupOverrides[layerId] ?? const [],
        )..removeWhere(
          (group) =>
              group.domain == domain &&
              group.slotIndex == slotIndex &&
              group.effectInstanceId == effectInstanceId,
        );
    if (channels.isNotEmpty) {
      groups.add(
        EngineAnimatedPropertyGroupSnapshot(
          compositionId: compositionId,
          layerId: layerId,
          domain: domain,
          slotIndex: slotIndex,
          effectInstanceId: effectInstanceId,
          channels: channels,
        ),
      );
    }
    if (groups.isEmpty) {
      animatedPropertyGroupOverrides.remove(layerId);
    } else {
      animatedPropertyGroupOverrides[layerId] = groups;
    }
  }

  double _propertyValueFor(
    EngineLayerSnapshot layer, {
    required EngineAnimatedPropertyDomain domain,
    required int slotIndex,
    required int componentIndex,
  }) {
    return switch ((domain, slotIndex, componentIndex)) {
      (EngineAnimatedPropertyDomain.layerTransform, 0, 0) => layer.anchorX,
      (EngineAnimatedPropertyDomain.layerTransform, 0, 1) => layer.anchorY,
      (EngineAnimatedPropertyDomain.layerTransform, 1, 0) => layer.positionX,
      (EngineAnimatedPropertyDomain.layerTransform, 1, 1) => layer.positionY,
      (EngineAnimatedPropertyDomain.layerTransform, 2, 0) => layer.scaleX,
      (EngineAnimatedPropertyDomain.layerTransform, 2, 1) => layer.scaleY,
      (EngineAnimatedPropertyDomain.layerTransform, 3, _) =>
        layer.rotationDegrees,
      (EngineAnimatedPropertyDomain.layerOpacity, 0, _) => layer.opacity,
      (EngineAnimatedPropertyDomain.layerAudio, 0, _) => layer.audioGain,
      (EngineAnimatedPropertyDomain.layerAudio, 1, _) => layer.audioPan,
      (EngineAnimatedPropertyDomain.layerAudio, 2, _) =>
        layer.audioMuted ? 1 : 0,
      (EngineAnimatedPropertyDomain.layerAudio, 3, _) =>
        layer.audioSolo ? 1 : 0,
      _ => 0,
    };
  }

  List<int> _resolveTimeUnits({List<int>? frames, List<int>? timeUnits}) {
    if (timeUnits != null) {
      return List<int>.from(timeUnits);
    }
    if (frames != null) {
      return [
        for (final frame in frames) frame * engineAnimationTimeUnitsPerFrame,
      ];
    }
    throw ArgumentError('frames or timeUnits required');
  }

  void _syncMaskSummaryFlags() {
    final targetBySource = <int, int>{};
    for (final entry in maskStacksByTargetLayerId.entries) {
      for (final slot in entry.value.slots) {
        targetBySource[slot.sourceLayerId] = entry.key;
      }
    }
    layers = [
      for (final layer in layers)
        _copyLayer(
          layer,
          maskCount: maskStacksByTargetLayerId[layer.id]?.slots.length ?? 0,
          isMaskSource: targetBySource.containsKey(layer.id),
          maskTargetLayerId: targetBySource[layer.id] ?? 0,
        ),
    ];
  }

  int _nextMaskSlotId() {
    var maxSlotId = 0;
    for (final stack in maskStacksByTargetLayerId.values) {
      for (final slot in stack.slots) {
        if (slot.slotId > maxSlotId) {
          maxSlotId = slot.slotId;
        }
      }
    }
    return maxSlotId + 1;
  }

  EngineLayerMaskStackSnapshot _maskStack({
    required int compositionId,
    required int targetLayerId,
    required List<EngineLayerMaskSlotSnapshot> slots,
  }) {
    return EngineLayerMaskStackSnapshot(
      compositionId: compositionId,
      targetLayerId: targetLayerId,
      slots: [
        for (var index = 0; index < slots.length; index += 1)
          EngineLayerMaskSlotSnapshot(
            compositionId: compositionId,
            targetLayerId: targetLayerId,
            slotId: slots[index].slotId,
            order: index,
            sourceLayerId: slots[index].sourceLayerId,
            enabled: slots[index].enabled,
            inverted: slots[index].inverted,
            mode: slots[index].mode,
            opacity: slots[index].opacity,
            featherRadius: slots[index].featherRadius,
          ),
      ],
    );
  }
}

List<EngineLayerSnapshot> _normalizeOrders(List<EngineLayerSnapshot> layers) {
  return [
    for (var index = 0; index < layers.length; index += 1)
      _copyLayer(layers[index], order: index),
  ];
}

EngineProjectSnapshot _twoCompositionSnapshot({
  int activeCompositionId = 1,
  int rootDurationFrames = 600,
}) {
  return EngineProjectSnapshot(
    defaultCompositionId: 1,
    activeCompositionId: activeCompositionId,
    compositions: [
      EngineCompositionSnapshot(
        id: 1,
        name: 'Root Comp',
        width: 1920,
        height: 1080,
        fpsNumerator: 60,
        fpsDenominator: 1,
        durationFrames: rootDurationFrames,
        backgroundR: 1.0,
        backgroundG: 1.0,
        backgroundB: 1.0,
        backgroundA: 1.0,
      ),
      const EngineCompositionSnapshot(
        id: 2,
        name: 'Nested Comp',
        width: 1280,
        height: 720,
        fpsNumerator: 24,
        fpsDenominator: 1,
        durationFrames: 240,
        backgroundR: 0.0,
        backgroundG: 0.0,
        backgroundB: 0.0,
        backgroundA: 1.0,
      ),
    ],
  );
}
