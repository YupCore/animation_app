import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_zoom_geometry.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_graph_editor.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_graph_viewport_controller.dart';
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
import 'package:shadcn_flutter/shadcn_flutter.dart' as shadcn;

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
  testWidgets(
    'Y axis ruler is absent in dope sheet mode and present in graph mode',
    (WidgetTester tester) async {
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
    },
  );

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

  testWidgets(
    'Ctrl+wheel zooms the Y range without changing X pixelsPerFrame',
    (WidgetTester tester) async {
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
    },
  );

  testWidgets('Shift+wheel scrolls graph mode horizontally', (
    WidgetTester tester,
  ) async {
    tester.view.physicalSize = const Size(1400, 900);
    tester.view.devicePixelRatio = 1;
    addTearDown(tester.view.resetPhysicalSize);
    addTearDown(tester.view.resetDevicePixelRatio);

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
    container
        .read(timelinePanelControllerProvider.notifier)
        .setPixelsPerFrame(TimelinePanelState.maxPixelsPerFrame);
    await tester.pumpAndSettle();

    final scrollable = tester.state<ScrollableState>(
      find.descendant(
        of: find.byKey(const ValueKey('timeline-horizontal-scroll')),
        matching: find.byType(Scrollable),
      ),
    );
    expect(scrollable.position.pixels, 0);

    final pixelsPerFrameBefore = container
        .read(timelinePanelControllerProvider)
        .pixelsPerFrame;
    final yAxisRect = tester.getRect(find.byType(TimelineGraphYAxisRuler));

    await tester.sendKeyDownEvent(LogicalKeyboardKey.shiftLeft);
    await tester.sendEventToBinding(
      PointerScrollEvent(
        position: Offset(yAxisRect.right + 8, yAxisRect.center.dy),
        scrollDelta: const Offset(120, 0),
      ),
    );
    await tester.sendKeyUpEvent(LogicalKeyboardKey.shiftLeft);
    await tester.pumpAndSettle();

    expect(scrollable.position.pixels, greaterThan(0));
    expect(
      container.read(timelinePanelControllerProvider).pixelsPerFrame,
      pixelsPerFrameBefore,
    );
  });

  testWidgets('graph mode offsets frame zero after the Y axis ruler', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer()],
    );
    final container = ProviderScope.containerOf(
      tester.element(find.byType(TimelinePanel)),
    );
    container
        .read(timelinePanelControllerProvider.notifier)
        .setViewMode(TimelineViewMode.graphEditor);
    await tester.pumpAndSettle();

    final yAxisRect = tester.getRect(find.byType(TimelineGraphYAxisRuler));
    final graphRect = tester.getRect(
      find.byKey(const ValueKey('timeline-graph-canvas')),
    );
    final playheadLineRect = tester.getRect(
      find.byKey(const ValueKey('timeline-playhead-line')),
    );

    expect(graphRect.left, yAxisRect.right);
    expect(playheadLineRect.left, graphRect.left);
  });

  // -------------------------------------------------------------------
  // Direct-viewport tests for wheel speed + direction.
  //
  // The panel-level tests above are good for "no X zoom changes when
  // the graph eats the wheel" but cannot read the Y range. To assert
  // the wheel actually moved the Y range by the expected amount and
  // in the expected direction, mount the viewport directly with a
  // known notifier and a known size.
  // -------------------------------------------------------------------

  testWidgets(
    'plain wheel up shifts the Y range to higher values with the configured factor',
    (WidgetTester tester) async {
      final notifier = ValueNotifier<TimelineGraphValueRange>(
        const TimelineGraphValueRange(min: -100, max: 100),
      );
      addTearDown(notifier.dispose);
      final controller = TimelineGraphViewportController();
      addTearDown(controller.dispose);

      await tester.pumpWidget(
        ProviderScope(
          overrides: [
            readyEngineServiceOverride(
              initialized: true,
              timelineLayers: [_layer()],
            ),
          ],
          child: shadcn.ShadcnApp(
            home: shadcn.Scaffold(
              child: Center(
                child: SizedBox(
                  width: 400,
                  height: 200,
                  child: TimelineGraphViewport(
                    contentWidth: 400,
                    controller: controller,
                    yRangeNotifier: notifier,
                  ),
                ),
              ),
            ),
          ),
        ),
      );
      await tester.pumpAndSettle();

      // The viewport's resolved range comes from the auto-range when
      // no manual override is set, regardless of the notifier's
      // initial value. Read whatever the viewport actually settled on
      // and use that as the baseline for the expected delta.
      final baseline = notifier.value;
      expect(baseline.span, greaterThan(0));

      final canvas = find.byKey(const ValueKey('timeline-graph-canvas'));
      final center = tester.getCenter(canvas);
      // Derive the plot height from the real canvas size: the
      // surrounding `ShadcnApp` + `Scaffold` + `Center` may impose a
      // height different from the SizedBox's 200.
      final canvasSize = tester.getSize(canvas);
      final expectedDelta = graphYScrollDeltaValue(
        scrollDeltaY: -120,
        plotHeight: canvasSize.height,
        range: baseline,
        scrollFactor: AppDims.graphYScrollFactor,
      );

      await tester.sendEventToBinding(
        PointerScrollEvent(
          position: center,
          scrollDelta: const Offset(0, -120),
        ),
      );
      await tester.pumpAndSettle();

      final after = notifier.value;
      // Wheel up: range moves to higher values, NOT lower. The previous
      // bug inverted this. A positive delta means the user sees
      // higher numbers.
      expect(expectedDelta, greaterThan(0));
      expect(after.min, closeTo(baseline.min + expectedDelta, 0.0001));
      expect(after.max, closeTo(baseline.max + expectedDelta, 0.0001));
      // Both bounds shift by the same amount, so the span is preserved.
      expect(after.span, closeTo(baseline.span, 0.0001));
    },
  );

  testWidgets('plain wheel down shifts the Y range to lower values', (
    WidgetTester tester,
  ) async {
    final notifier = ValueNotifier<TimelineGraphValueRange>(
      const TimelineGraphValueRange(min: -100, max: 100),
    );
    addTearDown(notifier.dispose);
    final controller = TimelineGraphViewportController();
    addTearDown(controller.dispose);

    await tester.pumpWidget(
      ProviderScope(
        overrides: [
          readyEngineServiceOverride(
            initialized: true,
            timelineLayers: [_layer()],
          ),
        ],
        child: shadcn.ShadcnApp(
          home: shadcn.Scaffold(
            child: Center(
              child: SizedBox(
                width: 400,
                height: 200,
                child: TimelineGraphViewport(
                  contentWidth: 400,
                  controller: controller,
                  yRangeNotifier: notifier,
                ),
              ),
            ),
          ),
        ),
      ),
    );
    await tester.pumpAndSettle();

    final baseline = notifier.value;
    final canvas = find.byKey(const ValueKey('timeline-graph-canvas'));
    final center = tester.getCenter(canvas);
    final canvasSize = tester.getSize(canvas);
    final expectedDelta = graphYScrollDeltaValue(
      scrollDeltaY: 80,
      plotHeight: canvasSize.height,
      range: baseline,
      scrollFactor: AppDims.graphYScrollFactor,
    );

    await tester.sendEventToBinding(
      PointerScrollEvent(position: center, scrollDelta: const Offset(0, 80)),
    );
    await tester.pumpAndSettle();

    expect(expectedDelta, lessThan(0));
    expect(notifier.value.min, closeTo(baseline.min + expectedDelta, 0.0001));
    expect(notifier.value.max, closeTo(baseline.max + expectedDelta, 0.0001));
  });
}
