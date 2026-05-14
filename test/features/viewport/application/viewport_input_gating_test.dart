import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:animation_app/features/viewport/application/viewport_input_session.dart';
import 'package:animation_app/shared/engine/engine_input.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test(
    'canForwardEngineViewportPointer enforces engine brush tools on down',
    () {
      expect(
        canForwardEngineViewportPointer(
          type: EnginePointerEventType.down,
          selectedTool: ToolId.cursor,
          forwardedEngineStrokeActive: false,
        ),
        isFalse,
      );
      expect(
        canForwardEngineViewportPointer(
          type: EnginePointerEventType.down,
          selectedTool: ToolId.brush,
          forwardedEngineStrokeActive: false,
        ),
        isTrue,
      );
      expect(
        canForwardEngineViewportPointer(
          type: EnginePointerEventType.down,
          selectedTool: ToolId.handMovingRight,
          forwardedEngineStrokeActive: false,
        ),
        isTrue,
      );
      expect(
        canForwardEngineViewportPointer(
          type: EnginePointerEventType.down,
          selectedTool: ToolId.droplet,
          forwardedEngineStrokeActive: false,
        ),
        isTrue,
      );
    },
  );

  test('move/up/cancel depend on active forwarded stroke', () {
    expect(
      canForwardEngineViewportPointer(
        type: EnginePointerEventType.move,
        selectedTool: ToolId.brush,
        forwardedEngineStrokeActive: false,
      ),
      isFalse,
    );
    expect(
      canForwardEngineViewportPointer(
        type: EnginePointerEventType.move,
        selectedTool: ToolId.handMovingRight,
        forwardedEngineStrokeActive: true,
      ),
      isTrue,
    );
    expect(
      canForwardEngineViewportPointer(
        type: EnginePointerEventType.up,
        selectedTool: ToolId.cursor,
        forwardedEngineStrokeActive: true,
      ),
      isTrue,
    );
    expect(
      canForwardEngineViewportPointer(
        type: EnginePointerEventType.cancel,
        selectedTool: ToolId.cursor,
        forwardedEngineStrokeActive: false,
      ),
      isFalse,
    );
  });

  test('switching away from brush cancels only active stroke', () {
    expect(
      shouldCancelForwardedEngineStrokeOnToolSwitch(
        previous: ToolId.brush,
        next: ToolId.cursor,
        forwardedEngineStrokeActive: true,
      ),
      isTrue,
    );
    expect(
      shouldCancelForwardedEngineStrokeOnToolSwitch(
        previous: ToolId.cursor,
        next: ToolId.brush,
        forwardedEngineStrokeActive: true,
      ),
      isFalse,
    );
    expect(
      shouldCancelForwardedEngineStrokeOnToolSwitch(
        previous: ToolId.handMovingRight,
        next: ToolId.eraser,
        forwardedEngineStrokeActive: false,
      ),
      isFalse,
    );
    expect(
      shouldCancelForwardedEngineStrokeOnToolSwitch(
        previous: ToolId.brush,
        next: ToolId.droplet,
        forwardedEngineStrokeActive: true,
      ),
      isFalse,
    );
  });
}
