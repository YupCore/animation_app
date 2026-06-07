import 'dart:ui';

import 'package:animation_app/features/right_panel/presentation/right_fx_panel.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/shared/engine/engine_layer_effect_snapshot.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/theme/editor_component_themes.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' as shadcn;

import '../../../test_helpers/rebuild_log.dart';

void main() {
  testWidgets('FX panel adds updates and removes fast blur effects', (
    tester,
  ) async {
    final engine = _FakeFxEngineService();
    await _pumpFxPanel(tester, engine: engine);

    expect(find.text('No effects on the selected layer.'), findsOneWidget);

    await tester.tap(find.byKey(const ValueKey('fx-add-fast-blur')));
    await tester.pumpAndSettle();

    expect(engine.addEffectCalls, hasLength(1));
    expect(find.text('Fast Blur'), findsOneWidget);

    final slider = find.byKey(const ValueKey('fx-effect-0-parameter-0-slider'));
    final gesture = await tester.startGesture(tester.getCenter(slider));
    await gesture.moveBy(const Offset(40, 0));
    await gesture.up();
    await tester.pumpAndSettle();

    expect(engine.updateEffectCalls, hasLength(1));
    expect(engine.updateEffectCalls.single.effectIndex, 0);

    await tester.tap(find.byKey(const ValueKey('fx-effect-0-remove')));
    await tester.pumpAndSettle();

    expect(engine.removeEffectCalls, hasLength(1));
    expect(find.text('No effects on the selected layer.'), findsOneWidget);
  });

  testWidgets('FX panel keyframes blur parameters through effect channels', (
    tester,
  ) async {
    final engine = _FakeFxEngineService(
      effectStacksByLayerId: {
        12: [_fastBlurEffect(effectIndex: 0, radiusX: 6.0, radiusY: 3.0)],
      },
      animatedGroupsByLayerId: {
        12: [
          _emptyAnimatedGroup(
            compositionId: 1,
            layerId: 12,
            domain: EngineAnimatedPropertyDomain.layerEffectParameter,
            slotIndex: 0,
            componentIndex: 0,
          ),
        ],
      },
      activeFrame: 6,
    );
    await _pumpFxPanel(tester, engine: engine);

    final radiusRow = find.byKey(const ValueKey('fx-effect-0-parameter-0'));
    final keyButton = find.descendant(
      of: radiusRow,
      matching: find.byIcon(shadcn.LucideIcons.diamond),
    );
    await tester.tap(keyButton);
    await tester.pumpAndSettle();

    expect(engine.keyframeCalls, hasLength(1));
    expect(engine.keyframeCalls.single.slotIndex, 0);
    expect(engine.keyframeCalls.single.componentIndex, 0);
    expect(engine.keyframeCalls.single.value, 6.0);

    final slider = find.byKey(const ValueKey('fx-effect-0-parameter-0-slider'));
    final gesture = await tester.startGesture(tester.getCenter(slider));
    await gesture.moveBy(const Offset(28, 0));
    await gesture.up();
    await tester.pumpAndSettle();

    expect(engine.keyframeCalls.length, 2);
    expect(engine.updateEffectCalls, isEmpty);
  });

  testWidgets('effect row hover does not rebuild FX panel root', (
    tester,
  ) async {
    final engine = _FakeFxEngineService(
      effectStacksByLayerId: {
        12: [_fastBlurEffect(effectIndex: 0)],
      },
    );
    await _pumpFxPanel(tester, engine: engine);

    final header = find.byKey(const ValueKey('fx-effect-0-header'));
    final gesture = await tester.createGesture(kind: PointerDeviceKind.mouse);

    final logs = await captureRebuildLogs(tester, () async {
      await gesture.addPointer(location: tester.getCenter(header));
      await tester.pump();
      await gesture.moveTo(tester.getCenter(header) + const Offset(8, 0));
    });
    await gesture.removePointer();

    expectNoRebuilds(logs, ['RightFxPanel']);
  });

  testWidgets('slider draft does not rebuild FX panel root', (tester) async {
    final engine = _FakeFxEngineService(
      effectStacksByLayerId: {
        12: [_fastBlurEffect(effectIndex: 0)],
      },
    );
    await _pumpFxPanel(tester, engine: engine);

    final slider = find.byKey(const ValueKey('fx-effect-0-parameter-0-slider'));
    final gesture = await tester.startGesture(tester.getCenter(slider));
    await tester.pump();

    final logs = await captureRebuildLogs(tester, () async {
      await gesture.moveBy(const Offset(36, 0));
    });

    await gesture.up();
    await tester.pumpAndSettle();

    expectNoRebuilds(logs, ['RightFxPanel']);
  });
}

Future<ProviderContainer> _pumpFxPanel(
  WidgetTester tester, {
  required _FakeFxEngineService engine,
}) async {
  final container = ProviderContainer.test(
    overrides: [engineServiceProvider.overrideWith(() => engine)],
  );
  addTearDown(container.dispose);

  container
      .read(viewportPanelControllerProvider.notifier)
      .applyProjectSnapshot(engine.snapshot);
  container
      .read(timelinePanelControllerProvider.notifier)
      .applyActiveCompositionLayers(
        await engine.getCompositionLayers(1),
        timeline: await engine.getCompositionTimeline(1),
      );

  await tester.pumpWidget(
    UncontrolledProviderScope(
      container: container,
      child: shadcn.ShadcnApp(
        theme: shadcn.ThemeData.dark(
          colorScheme: shadcn.ColorSchemes.darkSlate,
          platform: TargetPlatform.windows,
        ),
        home: const EditorComponentThemes(
          child: SizedBox(width: 520, height: 420, child: RightFxPanel()),
        ),
      ),
    ),
  );
  await tester.pumpAndSettle();
  return container;
}

class _FakeFxEngineService extends EngineService {
  _FakeFxEngineService({
    Map<int, List<EngineLayerEffectSnapshot>>? effectStacksByLayerId,
    Map<int, List<EngineAnimatedPropertyGroupSnapshot>>?
    animatedGroupsByLayerId,
    this.activeFrame = 0,
  }) : effectStacksByLayerId = {
         for (final entry in (effectStacksByLayerId ?? const {}).entries)
           entry.key: List<EngineLayerEffectSnapshot>.from(entry.value),
       },
       animatedGroupsByLayerId = {
         for (final entry in (animatedGroupsByLayerId ?? const {}).entries)
           entry.key: List<EngineAnimatedPropertyGroupSnapshot>.from(
             entry.value,
           ),
       };

  final EngineProjectSnapshot snapshot = const EngineProjectSnapshot(
    defaultCompositionId: 1,
    activeCompositionId: 1,
    compositions: [
      EngineCompositionSnapshot(
        id: 1,
        name: 'Comp 1',
        width: 1920,
        height: 1080,
        fpsNumerator: 24,
        fpsDenominator: 1,
        durationFrames: 120,
        backgroundR: 0.0,
        backgroundG: 0.0,
        backgroundB: 0.0,
        backgroundA: 0.0,
      ),
    ],
  );

  final List<({int compositionId, int layerId, EngineEffectType effectType})>
  addEffectCalls = [];
  final List<
    ({
      int compositionId,
      int layerId,
      int effectIndex,
      bool enabled,
      double param0,
      double param1,
      double param2,
      double param3,
    })
  >
  updateEffectCalls = [];
  final List<({int compositionId, int layerId, int effectIndex})>
  removeEffectCalls = [];
  final List<({int compositionId, int layerId, int effectIndex, bool enabled})>
  setEnabledCalls = [];
  final List<
    ({
      int compositionId,
      int layerId,
      EngineAnimatedPropertyDomain domain,
      int slotIndex,
      int componentIndex,
      int timeUnits,
      double value,
    })
  >
  keyframeCalls = [];

  final Map<int, List<EngineLayerEffectSnapshot>> effectStacksByLayerId;
  final Map<int, List<EngineAnimatedPropertyGroupSnapshot>>
  animatedGroupsByLayerId;
  int activeLayerId = 12;
  int activeFrame;

  @override
  EngineState build() =>
      EngineState(initialized: true, textureId: 1, projectSnapshot: snapshot);

  @override
  Future<EngineCompositionLayerList> getCompositionLayers(
    int compositionId,
  ) async {
    final layer = _baseLayer(fxCount: _effectsForLayer(12).length);
    return EngineCompositionLayerList(
      compositionId: compositionId,
      activeLayerId: activeLayerId,
      layers: [layer],
    );
  }

  @override
  Future<EngineCompositionTimelineSnapshot> getCompositionTimeline(
    int compositionId,
  ) async {
    return EngineCompositionTimelineSnapshot(
      compositionId: compositionId,
      activeLayerId: activeLayerId,
      activeFrame: activeFrame,
      durationFrames: snapshot.compositions.single.durationFrames,
      fpsNumerator: snapshot.compositions.single.fpsNumerator,
      fpsDenominator: snapshot.compositions.single.fpsDenominator,
      rasterLayers: const [],
      animatedPropertyGroups: [...?animatedGroupsByLayerId[activeLayerId]],
    );
  }

  @override
  Future<EngineLayerEffectStackSnapshot> getLayerEffectStack(
    int compositionId,
    int layerId,
  ) async {
    final effects = [
      for (final effect in _effectsForLayer(layerId))
        EngineLayerEffectSnapshot(
          compositionId: compositionId,
          layerId: layerId,
          effectIndex: effect.effectIndex,
          effectType: effect.effectType,
          enabled: effect.enabled,
          param0: effect.param0,
          param1: effect.param1,
          param2: effect.param2,
          param3: effect.param3,
        ),
    ];
    return EngineLayerEffectStackSnapshot(
      compositionId: compositionId,
      layerId: layerId,
      effects: effects,
    );
  }

  @override
  Future<int> addLayerEffect({
    required int compositionId,
    required int layerId,
    required EngineEffectType effectType,
    bool enabled = true,
    double param0 = 1.0,
    double param1 = 1.0,
    double param2 = 1.0,
    double param3 = 1.0,
  }) async {
    addEffectCalls.add((
      compositionId: compositionId,
      layerId: layerId,
      effectType: effectType,
    ));
    final effects = _effectsForLayer(layerId);
    final effectIndex = effects.length;
    effects.add(
      EngineLayerEffectSnapshot(
        compositionId: compositionId,
        layerId: layerId,
        effectIndex: effectIndex,
        effectType: effectType.value,
        enabled: enabled,
        param0: param0,
        param1: param1,
        param2: param2,
        param3: param3,
      ),
    );
    return effectIndex;
  }

  @override
  Future<void> updateLayerEffect({
    required int compositionId,
    required int layerId,
    required int effectIndex,
    required EngineEffectType effectType,
    bool enabled = true,
    double param0 = 1.0,
    double param1 = 1.0,
    double param2 = 1.0,
    double param3 = 1.0,
  }) async {
    updateEffectCalls.add((
      compositionId: compositionId,
      layerId: layerId,
      effectIndex: effectIndex,
      enabled: enabled,
      param0: param0,
      param1: param1,
      param2: param2,
      param3: param3,
    ));
    final effects = _effectsForLayer(layerId);
    effects[effectIndex] = EngineLayerEffectSnapshot(
      compositionId: compositionId,
      layerId: layerId,
      effectIndex: effectIndex,
      effectType: effectType.value,
      enabled: enabled,
      param0: param0,
      param1: param1,
      param2: param2,
      param3: param3,
    );
  }

  @override
  Future<void> removeLayerEffect({
    required int compositionId,
    required int layerId,
    required int effectIndex,
  }) async {
    removeEffectCalls.add((
      compositionId: compositionId,
      layerId: layerId,
      effectIndex: effectIndex,
    ));
    final effects = _effectsForLayer(layerId);
    effects.removeAt(effectIndex);
    for (var index = 0; index < effects.length; index += 1) {
      final effect = effects[index];
      effects[index] = EngineLayerEffectSnapshot(
        compositionId: effect.compositionId,
        layerId: effect.layerId,
        effectIndex: index,
        effectType: effect.effectType,
        enabled: effect.enabled,
        param0: effect.param0,
        param1: effect.param1,
        param2: effect.param2,
        param3: effect.param3,
      );
    }
  }

  @override
  Future<void> setLayerEffectEnabled({
    required int compositionId,
    required int layerId,
    required int effectIndex,
    required bool enabled,
  }) async {
    setEnabledCalls.add((
      compositionId: compositionId,
      layerId: layerId,
      effectIndex: effectIndex,
      enabled: enabled,
    ));
    final effects = _effectsForLayer(layerId);
    final current = effects[effectIndex];
    effects[effectIndex] = EngineLayerEffectSnapshot(
      compositionId: current.compositionId,
      layerId: current.layerId,
      effectIndex: current.effectIndex,
      effectType: current.effectType,
      enabled: enabled,
      param0: current.param0,
      param1: current.param1,
      param2: current.param2,
      param3: current.param3,
    );
  }

  @override
  Future<void> setPropertyKeyframe({
    required int compositionId,
    required int layerId,
    required EngineAnimatedPropertyDomain domain,
    required int slotIndex,
    required int componentIndex,
    int? frameIndex,
    int? timeUnits,
    required double value,
  }) async {
    final resolvedTimeUnits =
        timeUnits ??
        (frameIndex ?? activeFrame) * engineAnimationTimeUnitsPerFrame;
    keyframeCalls.add((
      compositionId: compositionId,
      layerId: layerId,
      domain: domain,
      slotIndex: slotIndex,
      componentIndex: componentIndex,
      timeUnits: resolvedTimeUnits,
      value: value,
    ));

    final groups = List<EngineAnimatedPropertyGroupSnapshot>.from(
      animatedGroupsByLayerId[layerId] ?? const [],
    );
    final groupIndex = groups.indexWhere(
      (group) => group.domain == domain && group.slotIndex == slotIndex,
    );
    final channels = groupIndex >= 0
        ? List<EngineAnimatedPropertyChannelSnapshot>.from(
            groups[groupIndex].channels,
          )
        : <EngineAnimatedPropertyChannelSnapshot>[];
    final channelIndex = channels.indexWhere(
      (channel) => channel.componentIndex == componentIndex,
    );
    final nextKeyframes = channelIndex >= 0
        ? List<EngineAnimationKeyframeSnapshot>.from(
            channels[channelIndex].keyframes,
          )
        : <EngineAnimationKeyframeSnapshot>[];
    nextKeyframes.removeWhere(
      (keyframe) => keyframe.timeUnits == resolvedTimeUnits,
    );
    nextKeyframes.add(
      EngineAnimationKeyframeSnapshot(
        compositionId: compositionId,
        layerId: layerId,
        domain: domain,
        slotIndex: slotIndex,
        componentIndex: componentIndex,
        timeUnits: resolvedTimeUnits,
        value: value,
        interpolation: EngineAnimationInterpolationMode.linear,
        inTangentMode: EngineAnimationTangentMode.auto,
        outTangentMode: EngineAnimationTangentMode.auto,
        inTangentSlope: 0,
        outTangentSlope: 0,
      ),
    );
    nextKeyframes.sort(
      (left, right) => left.timeUnits.compareTo(right.timeUnits),
    );

    final nextChannel = EngineAnimatedPropertyChannelSnapshot(
      compositionId: compositionId,
      layerId: layerId,
      domain: domain,
      slotIndex: slotIndex,
      componentIndex: componentIndex,
      keyframes: nextKeyframes,
    );
    if (channelIndex >= 0) {
      channels[channelIndex] = nextChannel;
    } else {
      channels.add(nextChannel);
    }
    channels.sort(
      (left, right) => left.componentIndex.compareTo(right.componentIndex),
    );
    final nextGroup = EngineAnimatedPropertyGroupSnapshot(
      compositionId: compositionId,
      layerId: layerId,
      domain: domain,
      slotIndex: slotIndex,
      channels: channels,
    );
    if (groupIndex >= 0) {
      groups[groupIndex] = nextGroup;
    } else {
      groups.add(nextGroup);
    }
    animatedGroupsByLayerId[layerId] = groups;
  }

  List<EngineLayerEffectSnapshot> _effectsForLayer(int layerId) {
    return effectStacksByLayerId.putIfAbsent(
      layerId,
      () => <EngineLayerEffectSnapshot>[],
    );
  }
}

EngineLayerEffectSnapshot _fastBlurEffect({
  required int effectIndex,
  double radiusX = 1.0,
  double radiusY = 1.0,
  double repeatEdge = 1.0,
  double blendOpacity = 1.0,
}) {
  return EngineLayerEffectSnapshot(
    compositionId: 1,
    layerId: 12,
    effectIndex: effectIndex,
    effectType: EngineEffectType.fastBlur.value,
    enabled: true,
    param0: radiusX,
    param1: radiusY,
    param2: repeatEdge,
    param3: blendOpacity,
  );
}

EngineLayerSnapshot _baseLayer({required int fxCount}) {
  return EngineLayerSnapshot(
    compositionId: 1,
    id: 12,
    order: 0,
    kind: EngineLayerKind.media,
    name: 'Media Layer',
    visible: true,
    locked: false,
    fxCount: fxCount,
    sourceCompositionId: 0,
    startFrame: 0,
    endFrameExclusive: 120,
    anchorX: 0,
    anchorY: 0,
    positionX: 0,
    positionY: 0,
    scaleX: 1,
    scaleY: 1,
    rotationDegrees: 0,
    opacity: 1,
    mediaSourceType: EngineMediaSourceType.staticImage,
    mediaWidth: 1920,
    mediaHeight: 1080,
    mediaDurationFrames: 120,
    mediaFpsNumerator: 24,
    mediaFpsDenominator: 1,
    mediaResolved: true,
    mediaMissing: false,
  );
}

EngineAnimatedPropertyGroupSnapshot _emptyAnimatedGroup({
  required int compositionId,
  required int layerId,
  required EngineAnimatedPropertyDomain domain,
  required int slotIndex,
  required int componentIndex,
  double seedValue = 6.0,
  int seedFrame = 0,
}) {
  return EngineAnimatedPropertyGroupSnapshot(
    compositionId: compositionId,
    layerId: layerId,
    domain: domain,
    slotIndex: slotIndex,
    channels: [
      EngineAnimatedPropertyChannelSnapshot(
        compositionId: compositionId,
        layerId: layerId,
        domain: domain,
        slotIndex: slotIndex,
        componentIndex: componentIndex,
        keyframes: [
          EngineAnimationKeyframeSnapshot(
            compositionId: compositionId,
            layerId: layerId,
            domain: domain,
            slotIndex: slotIndex,
            componentIndex: componentIndex,
            timeUnits: seedFrame * engineAnimationTimeUnitsPerFrame,
            value: seedValue,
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
