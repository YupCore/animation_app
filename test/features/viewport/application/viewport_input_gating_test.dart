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
          activeLayerAcceptsInput: true,
          transformGestureEnabled: false,
          forwardedEngineStrokeActive: false,
        ),
        isFalse,
      );
      expect(
        canForwardEngineViewportPointer(
          type: EnginePointerEventType.down,
          selectedTool: ToolId.brush,
          activeLayerAcceptsInput: true,
          transformGestureEnabled: false,
          forwardedEngineStrokeActive: false,
        ),
        isTrue,
      );
      expect(
        canForwardEngineViewportPointer(
          type: EnginePointerEventType.down,
          selectedTool: ToolId.handMovingRight,
          activeLayerAcceptsInput: true,
          transformGestureEnabled: false,
          forwardedEngineStrokeActive: false,
        ),
        isTrue,
      );
      expect(
        canForwardEngineViewportPointer(
          type: EnginePointerEventType.down,
          selectedTool: ToolId.droplet,
          activeLayerAcceptsInput: true,
          transformGestureEnabled: false,
          forwardedEngineStrokeActive: false,
        ),
        isTrue,
      );
      expect(
        canForwardEngineViewportPointer(
          type: EnginePointerEventType.down,
          selectedTool: ToolId.liquify,
          activeLayerAcceptsInput: true,
          transformGestureEnabled: false,
          forwardedEngineStrokeActive: false,
        ),
        isTrue,
      );
      expect(
        canForwardEngineViewportPointer(
          type: EnginePointerEventType.down,
          selectedTool: ToolId.eraser,
          activeLayerAcceptsInput: true,
          transformGestureEnabled: false,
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
        activeLayerAcceptsInput: true,
        transformGestureEnabled: false,
        forwardedEngineStrokeActive: false,
      ),
      isFalse,
    );
    expect(
      canForwardEngineViewportPointer(
        type: EnginePointerEventType.move,
        selectedTool: ToolId.handMovingRight,
        activeLayerAcceptsInput: true,
        transformGestureEnabled: false,
        forwardedEngineStrokeActive: true,
      ),
      isTrue,
    );
    expect(
      canForwardEngineViewportPointer(
        type: EnginePointerEventType.up,
        selectedTool: ToolId.cursor,
        activeLayerAcceptsInput: false,
        transformGestureEnabled: true,
        forwardedEngineStrokeActive: true,
      ),
      isTrue,
    );
    expect(
      canForwardEngineViewportPointer(
        type: EnginePointerEventType.cancel,
        selectedTool: ToolId.cursor,
        activeLayerAcceptsInput: false,
        transformGestureEnabled: false,
        forwardedEngineStrokeActive: false,
      ),
      isFalse,
    );
  });

  test('down and hover-style move require editable active layer', () {
    expect(
      canForwardEngineViewportPointer(
        type: EnginePointerEventType.down,
        selectedTool: ToolId.brush,
        activeLayerAcceptsInput: false,
        transformGestureEnabled: false,
        forwardedEngineStrokeActive: false,
      ),
      isFalse,
    );
    expect(
      canForwardEngineViewportPointer(
        type: EnginePointerEventType.move,
        selectedTool: ToolId.brush,
        activeLayerAcceptsInput: false,
        transformGestureEnabled: false,
        forwardedEngineStrokeActive: true,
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
        forwardedEngineStrokeActive: true,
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
    expect(
      shouldCancelForwardedEngineStrokeOnToolSwitch(
        previous: ToolId.brush,
        next: ToolId.liquify,
        forwardedEngineStrokeActive: true,
      ),
      isFalse,
    );
  });

  test(
    'switching away from brush clears hover preview without active stroke',
    () {
      expect(
        shouldClearEngineBrushPreviewOnToolSwitch(
          previous: ToolId.brush,
          next: ToolId.transform,
        ),
        isTrue,
      );
      expect(
        shouldClearEngineBrushPreviewOnToolSwitch(
          previous: ToolId.eraser,
          next: ToolId.cursor,
        ),
        isTrue,
      );
      expect(
        shouldClearEngineBrushPreviewOnToolSwitch(
          previous: ToolId.brush,
          next: ToolId.droplet,
        ),
        isFalse,
      );
      expect(
        shouldClearEngineBrushPreviewOnToolSwitch(
          previous: ToolId.transform,
          next: ToolId.cursor,
        ),
        isFalse,
      );
    },
  );
}
