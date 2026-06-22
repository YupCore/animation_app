import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:animation_app/features/viewport/application/viewport_input_session.dart';
import 'package:animation_app/features/viewport/domain/viewport_output_size.dart';
import 'package:animation_app/shared/engine/engine_input.dart';
import 'package:flutter/gestures.dart';
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  ViewportInputContext context({
    required ToolId tool,
    required bool engineInitialized,
    Size viewportLogicalSize = const Size(100, 100),
    ViewportOutputSize outputPixelSize = const ViewportOutputSize(
      width: 100,
      height: 100,
    ),
    bool activeLayerAcceptsInput = true,
    int activeCompositionId = 1,
  }) {
    return ViewportInputContext(
      selectedTool: tool,
      engineInitialized: engineInitialized,
      activeLayerAcceptsInput: activeLayerAcceptsInput,
      transformGestureEnabled: tool == ToolId.transform,
      activeCompositionId: activeCompositionId,
      viewportLogicalSize: viewportLogicalSize,
      outputPixelSize: outputPixelSize,
    );
  }

  test('logicalViewportToOutputPixel scales logical viewport coordinates', () {
    final mapped = logicalViewportToOutputPixel(
      viewportLogicalPoint: const Offset(640, 360),
      viewportLogicalSize: const Size(1280, 720),
      outputPixelSize: const ViewportOutputSize(width: 2560, height: 1440),
      requireInsideViewport: true,
      clampToOutputBounds: false,
    );

    expect(mapped, isNotNull);
    expect(mapped!.dx, closeTo(1280, 0.0001));
    expect(mapped.dy, closeTo(720, 0.0001));
  });

  test('logicalViewportToOutputPixel rejects outside point when required', () {
    final mapped = logicalViewportToOutputPixel(
      viewportLogicalPoint: const Offset(-1, 10),
      viewportLogicalSize: const Size(100, 100),
      outputPixelSize: const ViewportOutputSize(width: 200, height: 200),
      requireInsideViewport: true,
      clampToOutputBounds: false,
    );

    expect(mapped, isNull);
  });

  test('logicalViewportToOutputPixel clamps when requested', () {
    final mapped = logicalViewportToOutputPixel(
      viewportLogicalPoint: const Offset(200, 120),
      viewportLogicalSize: const Size(100, 100),
      outputPixelSize: const ViewportOutputSize(width: 300, height: 200),
      requireInsideViewport: false,
      clampToOutputBounds: true,
    );

    expect(mapped, isNotNull);
    expect(mapped!.dx, closeTo(299, 0.0001));
    expect(mapped.dy, closeTo(199, 0.0001));
  });

  test('pan pointer move does not post brush event', () {
    final session = ViewportInputSession();
    final posted = <EnginePointerEvent>[];
    final pans = <Offset>[];
    final frame = context(tool: ToolId.brush, engineInitialized: true);

    session.handlePointerDown(
      const PointerDownEvent(
        pointer: 1,
        position: Offset(10, 10),
        buttons: kMiddleMouseButton,
      ),
      context: frame,
      postPointer: posted.add,
    );
    session.handlePointerMove(
      const PointerMoveEvent(
        pointer: 1,
        position: Offset(30, 25),
        buttons: kMiddleMouseButton,
      ),
      context: frame,
      panBy: pans.add,
      postPointer: posted.add,
    );

    expect(posted, isEmpty);
    expect(pans, equals(const [Offset(20, 15)]));
  });

  test('scroll zoom is blocked while mouse-button pan is active', () async {
    final session = ViewportInputSession();
    final frame = context(tool: ToolId.brush, engineInitialized: true);

    expect(
      session.shouldHandleScrollZoom(
        const PointerScrollEvent(
          position: Offset(10, 10),
          scrollDelta: Offset(0, -8),
        ),
      ),
      isTrue,
    );
    session.handlePointerDown(
      const PointerDownEvent(
        pointer: 1,
        position: Offset(10, 10),
        buttons: kMiddleMouseButton,
      ),
      context: frame,
      postPointer: (_) {},
    );

    expect(
      session.shouldHandleScrollZoom(
        const PointerScrollEvent(
          position: Offset(12, 12),
          scrollDelta: Offset(0, -8),
        ),
      ),
      isFalse,
    );

    await session.handlePointerUp(
      const PointerUpEvent(
        pointer: 1,
        position: Offset(12, 12),
        buttons: kMiddleMouseButton,
      ),
      context: frame,
      postPointer: (_) {},
    );

    expect(
      session.shouldHandleScrollZoom(
        const PointerScrollEvent(
          position: Offset(12, 12),
          scrollDelta: Offset(0, -8),
        ),
      ),
      isTrue,
    );
  });

  test('brush move ignored without prior down', () {
    final session = ViewportInputSession();
    final posted = <EnginePointerEvent>[];
    final frame = context(tool: ToolId.brush, engineInitialized: true);

    session.handlePointerMove(
      const PointerMoveEvent(
        pointer: 9,
        position: Offset(40, 40),
        buttons: kPrimaryButton,
      ),
      context: frame,
      panBy: (_) {},
      postPointer: posted.add,
    );

    expect(posted, isEmpty);
  });

  test('hidden active layer rejects down move up and hover', () {
    final session = ViewportInputSession();
    final posted = <EnginePointerEvent>[];
    final hidden = context(
      tool: ToolId.brush,
      engineInitialized: true,
      activeLayerAcceptsInput: false,
    );

    session.handlePointerDown(
      const PointerDownEvent(
        pointer: 9,
        position: Offset(40, 40),
        buttons: kPrimaryButton,
      ),
      context: hidden,
      postPointer: posted.add,
    );
    session.handlePointerMove(
      const PointerMoveEvent(
        pointer: 9,
        position: Offset(45, 45),
        buttons: kPrimaryButton,
      ),
      context: hidden,
      panBy: (_) {},
      postPointer: posted.add,
    );
    session.handlePointerUp(
      const PointerUpEvent(
        pointer: 9,
        position: Offset(45, 45),
        buttons: kPrimaryButton,
      ),
      context: hidden,
      postPointer: posted.add,
    );
    session.handlePointerHover(
      const PointerHoverEvent(pointer: 10, position: Offset(40, 40)),
      context: hidden,
      postPointer: posted.add,
    );

    expect(posted, isEmpty);
  });

  test('brush hover forwards hover without starting stroke', () {
    final session = ViewportInputSession();
    final posted = <EnginePointerEvent>[];
    final frame = context(tool: ToolId.brush, engineInitialized: true);

    session.handlePointerHover(
      const PointerHoverEvent(pointer: 9, position: Offset(40, 40)),
      context: frame,
      postPointer: posted.add,
    );
    session.handlePointerUp(
      const PointerUpEvent(
        pointer: 9,
        position: Offset(40, 40),
        buttons: kPrimaryButton,
      ),
      context: frame,
      postPointer: posted.add,
    );

    expect(posted.map((event) => event.type), [EnginePointerEventType.hover]);
    expect(posted.single.x, 40);
    expect(posted.single.y, 40);
  });

  test('space key repeat stays handled while panning', () {
    final session = ViewportInputSession();

    expect(
      session.handleKeyEvent(
        const KeyDownEvent(
          physicalKey: PhysicalKeyboardKey.space,
          logicalKey: LogicalKeyboardKey.space,
          timeStamp: Duration.zero,
        ),
      ),
      isTrue,
    );
    expect(
      session.handleKeyEvent(
        const KeyRepeatEvent(
          physicalKey: PhysicalKeyboardKey.space,
          logicalKey: LogicalKeyboardKey.space,
          timeStamp: Duration.zero,
        ),
      ),
      isTrue,
    );
  });

  test('cancel transient input clears held space pan mode', () {
    final session = ViewportInputSession();
    final posted = <EnginePointerEvent>[];
    final frame = context(tool: ToolId.brush, engineInitialized: true);

    session.handleKeyEvent(
      const KeyDownEvent(
        physicalKey: PhysicalKeyboardKey.space,
        logicalKey: LogicalKeyboardKey.space,
        timeStamp: Duration.zero,
      ),
    );
    session.cancelTransientInput(
      engineInitialized: false,
      postPointer: posted.add,
    );
    session.handlePointerDown(
      const PointerDownEvent(
        pointer: 1,
        position: Offset(10, 10),
        buttons: kPrimaryButton,
      ),
      context: frame,
      postPointer: posted.add,
    );

    expect(posted.map((event) => event.type), [EnginePointerEventType.down]);
  });

  test('cancel transient input cancels active stroke once', () {
    final session = ViewportInputSession();
    final posted = <EnginePointerEvent>[];
    final frame = context(tool: ToolId.brush, engineInitialized: true);

    session.handlePointerDown(
      const PointerDownEvent(
        pointer: 3,
        position: Offset(50, 50),
        buttons: kPrimaryButton,
      ),
      context: frame,
      postPointer: posted.add,
    );
    session.cancelTransientInput(
      engineInitialized: true,
      postPointer: posted.add,
    );
    session.cancelTransientInput(
      engineInitialized: true,
      postPointer: posted.add,
    );
    session.handlePointerMove(
      const PointerMoveEvent(
        pointer: 3,
        position: Offset(60, 60),
        buttons: kPrimaryButton,
      ),
      context: frame,
      panBy: (_) {},
      postPointer: posted.add,
    );

    expect(posted.map((event) => event.type), [
      EnginePointerEventType.down,
      EnginePointerEventType.cancel,
    ]);
  });

  test('tool switch sends cancel once when leaving engine brush tools', () {
    final session = ViewportInputSession();
    final posted = <EnginePointerEvent>[];
    final frame = context(tool: ToolId.brush, engineInitialized: true);

    session.handlePointerDown(
      const PointerDownEvent(
        pointer: 3,
        position: Offset(50, 50),
        buttons: kPrimaryButton,
      ),
      context: frame,
      postPointer: posted.add,
    );

    session.handleToolSelectionChange(
      previous: ToolId.brush,
      next: ToolId.cursor,
      engineInitialized: true,
      postPointer: posted.add,
    );
    session.handleToolSelectionChange(
      previous: ToolId.brush,
      next: ToolId.cursor,
      engineInitialized: true,
      postPointer: posted.add,
    );

    final cancelEvents = posted
        .where((event) => event.type == EnginePointerEventType.cancel)
        .toList();
    expect(cancelEvents, hasLength(1));
  });

  test('tool switch clears brush hover preview without active stroke', () {
    final session = ViewportInputSession();
    final posted = <EnginePointerEvent>[];

    session.handleToolSelectionChange(
      previous: ToolId.brush,
      next: ToolId.transform,
      engineInitialized: true,
      postPointer: posted.add,
    );

    expect(posted, hasLength(1));
    expect(posted.single.type, EnginePointerEventType.cancel);
  });

  test('paint bucket forwards pointer down so the engine can flood fill', () {
    final session = ViewportInputSession();
    final posted = <EnginePointerEvent>[];
    final frame = context(tool: ToolId.paintBucket, engineInitialized: true);

    session.handlePointerDown(
      const PointerDownEvent(
        pointer: 7,
        position: Offset(20, 20),
        buttons: kPrimaryButton,
      ),
      context: frame,
      postPointer: posted.add,
    );
    session.handlePointerUp(
      const PointerUpEvent(
        pointer: 7,
        position: Offset(20, 20),
        buttons: kPrimaryButton,
      ),
      context: frame,
      postPointer: posted.add,
    );

    expect(posted.map((event) => event.type), [
      EnginePointerEventType.down,
      EnginePointerEventType.up,
    ]);
  });

  test('eraser forwards pointer stroke like brush', () {
    final session = ViewportInputSession();
    final posted = <EnginePointerEvent>[];
    final frame = context(tool: ToolId.eraser, engineInitialized: true);

    session.handlePointerDown(
      const PointerDownEvent(
        pointer: 3,
        position: Offset(20, 20),
        buttons: kPrimaryButton,
      ),
      context: frame,
      postPointer: posted.add,
    );
    session.handlePointerMove(
      const PointerMoveEvent(
        pointer: 3,
        position: Offset(24, 24),
        buttons: kPrimaryButton,
      ),
      context: frame,
      panBy: (_) {},
      postPointer: posted.add,
    );
    session.handlePointerUp(
      const PointerUpEvent(
        pointer: 3,
        position: Offset(28, 28),
        buttons: kPrimaryButton,
      ),
      context: frame,
      postPointer: posted.add,
    );

    expect(posted.map((event) => event.type), [
      EnginePointerEventType.down,
      EnginePointerEventType.move,
      EnginePointerEventType.up,
    ]);
  });

  test(
    'transform forwards pointer stroke without active layer paint routing',
    () {
      final session = ViewportInputSession();
      final posted = <EnginePointerEvent>[];
      final frame = context(
        tool: ToolId.transform,
        engineInitialized: true,
        activeLayerAcceptsInput: false,
      );

      session.handlePointerDown(
        const PointerDownEvent(
          pointer: 5,
          position: Offset(20, 20),
          buttons: kPrimaryButton,
        ),
        context: frame,
        postPointer: posted.add,
      );
      session.handlePointerMove(
        const PointerMoveEvent(
          pointer: 5,
          position: Offset(24, 24),
          buttons: kPrimaryButton,
        ),
        context: frame,
        panBy: (_) {},
        postPointer: posted.add,
      );
      session.handlePointerUp(
        const PointerUpEvent(
          pointer: 5,
          position: Offset(28, 28),
          buttons: kPrimaryButton,
        ),
        context: frame,
        postPointer: posted.add,
      );

      expect(posted.map((event) => event.type), [
        EnginePointerEventType.down,
        EnginePointerEventType.move,
        EnginePointerEventType.up,
      ]);
    },
  );

  test('transform move and up can leave output bounds', () {
    final session = ViewportInputSession();
    final posted = <EnginePointerEvent>[];
    final frame = context(
      tool: ToolId.transform,
      engineInitialized: true,
      viewportLogicalSize: const Size(100, 100),
      outputPixelSize: const ViewportOutputSize(width: 100, height: 100),
      activeLayerAcceptsInput: false,
    );

    session.handlePointerDown(
      const PointerDownEvent(
        pointer: 5,
        position: Offset(20, 20),
        buttons: kPrimaryButton,
      ),
      context: frame,
      postPointer: posted.add,
    );
    session.handlePointerMove(
      const PointerMoveEvent(
        pointer: 5,
        position: Offset(140, -20),
        buttons: kPrimaryButton,
      ),
      context: frame,
      panBy: (_) {},
      postPointer: posted.add,
    );
    session.handlePointerUp(
      const PointerUpEvent(
        pointer: 5,
        position: Offset(150, -25),
        buttons: kPrimaryButton,
      ),
      context: frame,
      postPointer: posted.add,
    );

    expect(posted.map((event) => event.type), [
      EnginePointerEventType.down,
      EnginePointerEventType.move,
      EnginePointerEventType.up,
    ]);
    expect(posted[1].x, 140);
    expect(posted[1].y, -20);
    expect(posted[2].x, 150);
    expect(posted[2].y, -25);
  });

  test('brush move and up stay clamped to output bounds', () {
    final session = ViewportInputSession();
    final posted = <EnginePointerEvent>[];
    final frame = context(
      tool: ToolId.brush,
      engineInitialized: true,
      viewportLogicalSize: const Size(100, 100),
      outputPixelSize: const ViewportOutputSize(width: 100, height: 100),
    );

    session.handlePointerDown(
      const PointerDownEvent(
        pointer: 5,
        position: Offset(20, 20),
        buttons: kPrimaryButton,
      ),
      context: frame,
      postPointer: posted.add,
    );
    session.handlePointerMove(
      const PointerMoveEvent(
        pointer: 5,
        position: Offset(140, -20),
        buttons: kPrimaryButton,
      ),
      context: frame,
      panBy: (_) {},
      postPointer: posted.add,
    );
    session.handlePointerUp(
      const PointerUpEvent(
        pointer: 5,
        position: Offset(150, -25),
        buttons: kPrimaryButton,
      ),
      context: frame,
      postPointer: posted.add,
    );

    expect(posted[1].x, 99);
    expect(posted[1].y, 0);
    expect(posted[2].x, 99);
    expect(posted[2].y, 0);
  });

  test('transform hover forwards without active brush layer', () {
    final session = ViewportInputSession();
    final posted = <EnginePointerEvent>[];
    final frame = context(
      tool: ToolId.transform,
      engineInitialized: true,
      activeLayerAcceptsInput: false,
    );

    session.handlePointerHover(
      const PointerHoverEvent(pointer: 11, position: Offset(32, 32)),
      context: frame,
      postPointer: posted.add,
    );

    expect(posted.map((event) => event.type), [EnginePointerEventType.hover]);
  });

  test(
    'active layer becoming hidden cancels once and blocks later move up',
    () {
      final session = ViewportInputSession();
      final posted = <EnginePointerEvent>[];
      final visible = context(tool: ToolId.brush, engineInitialized: true);
      final hidden = context(
        tool: ToolId.brush,
        engineInitialized: true,
        activeLayerAcceptsInput: false,
      );

      session.handlePointerDown(
        const PointerDownEvent(
          pointer: 3,
          position: Offset(50, 50),
          buttons: kPrimaryButton,
        ),
        context: visible,
        postPointer: posted.add,
      );
      session.handleInputTargetChange(
        activeCompositionId: 1,
        activeLayerAcceptsInput: false,
        engineInitialized: true,
        postPointer: posted.add,
      );
      session.handleInputTargetChange(
        activeCompositionId: 1,
        activeLayerAcceptsInput: false,
        engineInitialized: true,
        postPointer: posted.add,
      );
      session.handlePointerMove(
        const PointerMoveEvent(
          pointer: 3,
          position: Offset(60, 60),
          buttons: kPrimaryButton,
        ),
        context: hidden,
        panBy: (_) {},
        postPointer: posted.add,
      );
      session.handlePointerUp(
        const PointerUpEvent(
          pointer: 3,
          position: Offset(60, 60),
          buttons: kPrimaryButton,
        ),
        context: hidden,
        postPointer: posted.add,
      );

      expect(posted.map((event) => event.type), [
        EnginePointerEventType.down,
        EnginePointerEventType.cancel,
      ]);
    },
  );

  test('composition switch cancels active forwarded stroke', () {
    final session = ViewportInputSession();
    final posted = <EnginePointerEvent>[];
    final firstComp = context(
      tool: ToolId.brush,
      engineInitialized: true,
      activeCompositionId: 1,
    );

    session.handlePointerDown(
      const PointerDownEvent(
        pointer: 4,
        position: Offset(50, 50),
        buttons: kPrimaryButton,
      ),
      context: firstComp,
      postPointer: posted.add,
    );
    session.handleInputTargetChange(
      activeCompositionId: 2,
      activeLayerAcceptsInput: true,
      engineInitialized: true,
      postPointer: posted.add,
    );
    session.handlePointerMove(
      const PointerMoveEvent(
        pointer: 4,
        position: Offset(60, 60),
        buttons: kPrimaryButton,
      ),
      context: context(
        tool: ToolId.brush,
        engineInitialized: true,
        activeCompositionId: 2,
      ),
      panBy: (_) {},
      postPointer: posted.add,
    );

    expect(posted.map((event) => event.type), [
      EnginePointerEventType.down,
      EnginePointerEventType.cancel,
    ]);
  });

  test('no engine pointer before engine init', () {
    final session = ViewportInputSession();
    final posted = <EnginePointerEvent>[];
    final downBeforeInit = context(
      tool: ToolId.brush,
      engineInitialized: false,
    );
    final moveAfterInit = context(tool: ToolId.brush, engineInitialized: true);

    session.handlePointerDown(
      const PointerDownEvent(
        pointer: 7,
        position: Offset(20, 20),
        buttons: kPrimaryButton,
      ),
      context: downBeforeInit,
      postPointer: posted.add,
    );
    session.handlePointerMove(
      const PointerMoveEvent(
        pointer: 7,
        position: Offset(25, 25),
        buttons: kPrimaryButton,
      ),
      context: moveAfterInit,
      panBy: (_) {},
      postPointer: posted.add,
    );

    expect(posted, isEmpty);
  });

  test('up clears local stroke state even when engine is uninitialized', () {
    final session = ViewportInputSession();
    final posted = <EnginePointerEvent>[];
    final active = context(tool: ToolId.brush, engineInitialized: true);
    final uninitialized = context(tool: ToolId.brush, engineInitialized: false);

    session.handlePointerDown(
      const PointerDownEvent(
        pointer: 12,
        position: Offset(20, 20),
        buttons: kPrimaryButton,
      ),
      context: active,
      postPointer: posted.add,
    );
    session.handlePointerUp(
      const PointerUpEvent(
        pointer: 12,
        position: Offset(24, 24),
        buttons: kPrimaryButton,
      ),
      context: uninitialized,
      postPointer: posted.add,
    );
    session.handlePointerMove(
      const PointerMoveEvent(
        pointer: 12,
        position: Offset(30, 30),
        buttons: kPrimaryButton,
      ),
      context: active,
      panBy: (_) {},
      postPointer: posted.add,
    );

    expect(posted.map((event) => event.type), [EnginePointerEventType.down]);
  });

  test(
    'cancel clears local stroke state even when engine is uninitialized',
    () {
      final session = ViewportInputSession();
      final posted = <EnginePointerEvent>[];
      final active = context(tool: ToolId.brush, engineInitialized: true);
      final uninitialized = context(
        tool: ToolId.brush,
        engineInitialized: false,
      );

      session.handlePointerDown(
        const PointerDownEvent(
          pointer: 13,
          position: Offset(20, 20),
          buttons: kPrimaryButton,
        ),
        context: active,
        postPointer: posted.add,
      );
      session.handlePointerCancel(
        const PointerCancelEvent(
          pointer: 13,
          position: Offset(24, 24),
          buttons: kPrimaryButton,
        ),
        context: uninitialized,
        postPointer: posted.add,
      );
      session.handlePointerMove(
        const PointerMoveEvent(
          pointer: 13,
          position: Offset(30, 30),
          buttons: kPrimaryButton,
        ),
        context: active,
        panBy: (_) {},
        postPointer: posted.add,
      );

      expect(posted.map((event) => event.type), [EnginePointerEventType.down]);
    },
  );

  test(
    'rejects second down while stroke active and still closes first stroke',
    () {
      final session = ViewportInputSession();
      final posted = <EnginePointerEvent>[];
      final frame = context(tool: ToolId.brush, engineInitialized: true);

      session.handlePointerDown(
        const PointerDownEvent(
          pointer: 1,
          position: Offset(10, 10),
          buttons: kPrimaryButton,
        ),
        context: frame,
        postPointer: posted.add,
      );
      session.handlePointerDown(
        const PointerDownEvent(
          pointer: 2,
          position: Offset(12, 12),
          buttons: kPrimaryButton,
        ),
        context: frame,
        postPointer: posted.add,
      );
      session.handlePointerUp(
        const PointerUpEvent(
          pointer: 1,
          position: Offset(14, 14),
          buttons: kPrimaryButton,
        ),
        context: frame,
        postPointer: posted.add,
      );

      expect(posted.map((event) => event.type), [
        EnginePointerEventType.down,
        EnginePointerEventType.up,
      ]);
    },
  );

  test('forwards output-space coordinates with explicit coordinate space', () {
    final session = ViewportInputSession();
    final posted = <EnginePointerEvent>[];
    final frame = context(
      tool: ToolId.brush,
      engineInitialized: true,
      viewportLogicalSize: const Size(1280, 720),
      outputPixelSize: const ViewportOutputSize(width: 2560, height: 1440),
    );

    session.handlePointerDown(
      const PointerDownEvent(
        pointer: 1,
        position: Offset(640, 360),
        buttons: kPrimaryButton,
      ),
      context: frame,
      postPointer: posted.add,
    );

    expect(posted, hasLength(1));
    expect(
      posted.first.coordinateSpace,
      EnginePointerCoordinateSpace.engineOutputPixels,
    );
    expect(posted.first.x, closeTo(1280, 0.0001));
    expect(posted.first.y, closeTo(720, 0.0001));
  });
}
