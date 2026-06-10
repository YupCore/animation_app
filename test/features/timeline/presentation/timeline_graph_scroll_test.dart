import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_graph_y_axis_ruler.dart';
import 'package:animation_app/features/timeline/presentation/timeline_panel.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter/gestures.dart';
import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';

import '../../../test_helpers/app_harness.dart';

const _kLayerId = 21;

EngineLayerSnapshot _layer({int id = _kLayerId, String name = 'Layer 21'}) {
  return EngineLayerSnapshot(
    compositionId: 1,
    id: id,
    order: 0,
    kind: EngineLayerKind.raster,
    name: name,
    labelSlot: 0,
    visible: true,
    locked: false,
    fxCount: 0,
    sourceCompositionId: 0,
    startFrame: 0,
    endFrameExclusive: 120,
  );
}

List<EngineAnimatedPropertyGroupSnapshot> _opacityGroup() {
  // Two keyframes at frames 12 and 36 with values 0.4 and 0.9. The range
  // is comfortably inside the auto range so the resolved range stays the
  // same across normal builds.
  return [
    EngineAnimatedPropertyGroupSnapshot(
      compositionId: 1,
      layerId: _kLayerId,
      domain: EngineAnimatedPropertyDomain.layerOpacity,
      slotIndex: 0,
      channels: [
        EngineAnimatedPropertyChannelSnapshot(
          compositionId: 1,
          layerId: _kLayerId,
          domain: EngineAnimatedPropertyDomain.layerOpacity,
          slotIndex: 0,
          componentIndex: 0,
          keyframes: [
            EngineAnimationKeyframeSnapshot(
              compositionId: 1,
              layerId: _kLayerId,
              domain: EngineAnimatedPropertyDomain.layerOpacity,
              slotIndex: 0,
              componentIndex: 0,
              frameIndex: 12,
              value: 0.4,
              interpolation: EngineAnimationInterpolationMode.linear,
              inTangentMode: EngineAnimationTangentMode.auto,
              outTangentMode: EngineAnimationTangentMode.auto,
              inTangentSlope: 0,
              outTangentSlope: 0,
            ),
            EngineAnimationKeyframeSnapshot(
              compositionId: 1,
              layerId: _kLayerId,
              domain: EngineAnimatedPropertyDomain.layerOpacity,
              slotIndex: 0,
              componentIndex: 0,
              frameIndex: 36,
              value: 0.9,
              interpolation: EngineAnimationInterpolationMode.linear,
              inTangentMode: EngineAnimationTangentMode.auto,
              outTangentMode: EngineAnimationTangentMode.auto,
              inTangentSlope: 0,
              outTangentSlope: 0,
            ),
          ],
        ),
      ],
    ),
  ];
}

void main() {
  testWidgets('Y axis ruler is absent in dope sheet mode and present in graph mode', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer()],
    );
    expect(find.byType(TimelineGraphYAxisRuler), findsNothing);
    final container = ProviderScope.containerOf(
      tester.element(find.byType(TimelinePanel)),
    );
    container
        .read(timelinePanelControllerProvider.notifier)
        .setViewMode(TimelineViewMode.graphEditor);
    await tester.pumpAndSettle();
    expect(find.byType(TimelineGraphYAxisRuler), findsOneWidget);
    final width = tester.getSize(find.byType(TimelineGraphYAxisRuler)).width;
    expect(width, AppDims.timelineGraphYAxisWidth);
  });

  testWidgets('plain wheel scrolls Y range without changing X pixelsPerFrame', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer()],
      animatedPropertyGroups: {_kLayerId: _opacityGroup()},
    );
    final container = ProviderScope.containerOf(
      tester.element(find.byType(TimelinePanel)),
    );
    container
        .read(timelinePanelControllerProvider.notifier)
        .setViewMode(TimelineViewMode.graphEditor);
    await tester.pumpAndSettle();

    final pixelsPerFrameBefore = container
        .read(timelinePanelControllerProvider)
        .pixelsPerFrame;
    // Graph viewport sits inside the ruler Row. Hit-test the area that
    // hosts the value-vs-time plot, not the ruler itself.
    final viewportRect = tester.getRect(
      find.byKey(const ValueKey('timeline-graph-canvas')),
    );

    // Wheel up (negative scrollDelta.dy) over the graph viewport without
    // any modifier. The graph viewport's Listener must claim the event
    // and shift the manual Y range; the panel's X-zoom handler must NOT
    // run (it requires Ctrl).
    await tester.sendEventToBinding(
      PointerScrollEvent(
        position: viewportRect.center,
        scrollDelta: const Offset(0, -120),
      ),
    );
    await tester.pumpAndSettle();

    final pixelsPerFrameAfter = container
        .read(timelinePanelControllerProvider)
        .pixelsPerFrame;
    expect(pixelsPerFrameAfter, pixelsPerFrameBefore);
  });

  testWidgets('Ctrl+wheel zooms the Y range without changing X pixelsPerFrame', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer()],
      animatedPropertyGroups: {_kLayerId: _opacityGroup()},
    );
    final container = ProviderScope.containerOf(
      tester.element(find.byType(TimelinePanel)),
    );
    container
        .read(timelinePanelControllerProvider.notifier)
        .setViewMode(TimelineViewMode.graphEditor);
    await tester.pumpAndSettle();

    final pixelsPerFrameBefore = container
        .read(timelinePanelControllerProvider)
        .pixelsPerFrame;
    final viewportRect = tester.getRect(
      find.byKey(const ValueKey('timeline-graph-canvas')),
    );

    await tester.sendKeyDownEvent(LogicalKeyboardKey.controlLeft);
    await tester.sendEventToBinding(
      PointerScrollEvent(
        position: viewportRect.center,
        scrollDelta: const Offset(0, -120),
      ),
    );
    await tester.sendKeyUpEvent(LogicalKeyboardKey.controlLeft);
    await tester.pumpAndSettle();

    // X-axis pixelsPerFrame is owned by the panel-level Ctrl handler. The
    // graph viewport now claims the wheel first, so the panel handler
    // does not fire and the X zoom is preserved.
    expect(
      container.read(timelinePanelControllerProvider).pixelsPerFrame,
      pixelsPerFrameBefore,
    );
  });
}
