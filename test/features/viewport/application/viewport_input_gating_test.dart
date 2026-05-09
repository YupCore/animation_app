import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:animation_app/features/viewport/presentation/viewport_panel.dart';
import 'package:animation_app/shared/engine/engine_input.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('canForwardViewportPointer enforces brush-only down', () {
    expect(
      canForwardViewportPointer(
        type: EnginePointerEventType.down,
        selectedTool: ToolId.cursor,
        forwardedStrokeActive: false,
      ),
      isFalse,
    );
    expect(
      canForwardViewportPointer(
        type: EnginePointerEventType.down,
        selectedTool: ToolId.brush,
        forwardedStrokeActive: false,
      ),
      isTrue,
    );
  });

  test('move/up/cancel depend on active forwarded stroke', () {
    expect(
      canForwardViewportPointer(
        type: EnginePointerEventType.move,
        selectedTool: ToolId.brush,
        forwardedStrokeActive: false,
      ),
      isFalse,
    );
    expect(
      canForwardViewportPointer(
        type: EnginePointerEventType.move,
        selectedTool: ToolId.brush,
        forwardedStrokeActive: true,
      ),
      isTrue,
    );
    expect(
      canForwardViewportPointer(
        type: EnginePointerEventType.up,
        selectedTool: ToolId.cursor,
        forwardedStrokeActive: true,
      ),
      isTrue,
    );
    expect(
      canForwardViewportPointer(
        type: EnginePointerEventType.cancel,
        selectedTool: ToolId.cursor,
        forwardedStrokeActive: false,
      ),
      isFalse,
    );
  });

  test('switching away from brush cancels only active stroke', () {
    expect(
      shouldCancelStrokeOnToolSwitch(
        previous: ToolId.brush,
        next: ToolId.cursor,
        forwardedStrokeActive: true,
      ),
      isTrue,
    );
    expect(
      shouldCancelStrokeOnToolSwitch(
        previous: ToolId.cursor,
        next: ToolId.brush,
        forwardedStrokeActive: true,
      ),
      isFalse,
    );
    expect(
      shouldCancelStrokeOnToolSwitch(
        previous: ToolId.brush,
        next: ToolId.eraser,
        forwardedStrokeActive: false,
      ),
      isFalse,
    );
  });
}
