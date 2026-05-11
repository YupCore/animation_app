import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:animation_app/features/viewport/application/viewport_input_session.dart';
import 'package:animation_app/features/viewport/domain/viewport_transform.dart';
import 'package:animation_app/shared/engine/engine_input.dart';
import 'package:flutter/gestures.dart';
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  ViewportInputContext context({
    required ToolId tool,
    required bool engineInitialized,
  }) {
    return ViewportInputContext(
      selectedTool: tool,
      engineInitialized: engineInitialized,
      compositionSize: const Size(100, 100),
      metrics: const ViewportDisplayMetrics(
        fitScale: 1,
        displayScale: 1,
        canvasRect: Rect.fromLTWH(0, 0, 100, 100),
      ),
    );
  }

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

  test('tool switch sends cancel once for active stroke', () {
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
      next: ToolId.eraser,
      engineInitialized: true,
      postPointer: posted.add,
    );
    session.handleToolSelectionChange(
      previous: ToolId.brush,
      next: ToolId.eraser,
      engineInitialized: true,
      postPointer: posted.add,
    );

    final cancelEvents = posted
        .where((event) => event.type == EnginePointerEventType.cancel)
        .toList();
    expect(cancelEvents, hasLength(1));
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
}
