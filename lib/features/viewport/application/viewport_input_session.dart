import 'dart:async';
import 'dart:math' as math;
import 'dart:ui';

import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:animation_app/features/viewport/domain/viewport_output_size.dart';
import 'package:animation_app/shared/engine/engine_input.dart';
import 'package:flutter/gestures.dart';
import 'package:flutter/services.dart';

typedef ViewportPanCallback = void Function(Offset delta);
typedef ViewportPointerPost = FutureOr<void> Function(EnginePointerEvent event);

class ViewportInputContext {
  const ViewportInputContext({
    required this.selectedTool,
    required this.engineInitialized,
    required this.activeLayerAcceptsInput,
    required this.transformGestureEnabled,
    required this.activeCompositionId,
    required this.viewportLogicalSize,
    required this.outputPixelSize,
  });

  final ToolId selectedTool;
  final bool engineInitialized;
  final bool activeLayerAcceptsInput;
  final bool transformGestureEnabled;
  final int activeCompositionId;
  final Size viewportLogicalSize;
  final ViewportOutputSize outputPixelSize;
}

Offset? logicalViewportToOutputPixel({
  required Offset viewportLogicalPoint,
  required Size viewportLogicalSize,
  required ViewportOutputSize outputPixelSize,
  required bool requireInsideViewport,
  required bool clampToOutputBounds,
}) {
  final viewportLogicalWidth = viewportLogicalSize.width;
  final viewportLogicalHeight = viewportLogicalSize.height;
  if (viewportLogicalWidth <= 0 || viewportLogicalHeight <= 0) {
    return null;
  }

  final maxOutputPixelX = outputPixelSize.width - 1.0;
  final maxOutputPixelY = outputPixelSize.height - 1.0;
  if (maxOutputPixelX < 0 || maxOutputPixelY < 0) {
    return null;
  }

  final logicalToOutputScaleX = outputPixelSize.width / viewportLogicalWidth;
  final logicalToOutputScaleY = outputPixelSize.height / viewportLogicalHeight;
  var outputPixelX = viewportLogicalPoint.dx * logicalToOutputScaleX;
  var outputPixelY = viewportLogicalPoint.dy * logicalToOutputScaleY;
  final insideViewportBounds =
      outputPixelX >= 0 &&
      outputPixelY >= 0 &&
      outputPixelX <= maxOutputPixelX &&
      outputPixelY <= maxOutputPixelY;
  if (requireInsideViewport && !insideViewportBounds) {
    return null;
  }
  if (clampToOutputBounds) {
    outputPixelX = outputPixelX.clamp(0.0, maxOutputPixelX);
    outputPixelY = outputPixelY.clamp(0.0, maxOutputPixelY);
  }
  return Offset(outputPixelX, outputPixelY);
}

bool isEngineBrushTool(ToolId tool) =>
    tool == ToolId.brush ||
    tool == ToolId.handMovingRight ||
    tool == ToolId.droplet ||
    tool == ToolId.liquify ||
    tool == ToolId.eraser;

bool isEngineTransformTool(ToolId tool) =>
    tool == ToolId.transform || tool == ToolId.cursor;

bool isEngineForwardedPointerTool(ToolId tool) =>
    isEngineBrushTool(tool) || isEngineTransformTool(tool);

enum _EngineForwardedPointerFamily { none, brush, transform }

_EngineForwardedPointerFamily _engineForwardedPointerFamily(ToolId? tool) {
  if (tool == null) {
    return _EngineForwardedPointerFamily.none;
  }
  if (isEngineBrushTool(tool)) {
    return _EngineForwardedPointerFamily.brush;
  }
  if (isEngineTransformTool(tool)) {
    return _EngineForwardedPointerFamily.transform;
  }
  return _EngineForwardedPointerFamily.none;
}

bool canForwardEngineViewportPointer({
  required EnginePointerEventType type,
  required ToolId selectedTool,
  required bool activeLayerAcceptsInput,
  required bool transformGestureEnabled,
  required bool forwardedEngineStrokeActive,
}) {
  final isBrushTool = isEngineBrushTool(selectedTool);
  final isTransformTool =
      isEngineTransformTool(selectedTool) && transformGestureEnabled;
  switch (type) {
    case EnginePointerEventType.down:
      return (isBrushTool && activeLayerAcceptsInput) || isTransformTool;
    case EnginePointerEventType.move:
      return ((isBrushTool && activeLayerAcceptsInput) || isTransformTool) &&
          forwardedEngineStrokeActive;
    case EnginePointerEventType.hover:
      return ((isBrushTool && activeLayerAcceptsInput) || isTransformTool) &&
          !forwardedEngineStrokeActive;
    case EnginePointerEventType.up:
    case EnginePointerEventType.cancel:
      return forwardedEngineStrokeActive;
  }
}

bool shouldCancelForwardedEngineStrokeOnToolSwitch({
  required ToolId? previous,
  required ToolId next,
  required bool forwardedEngineStrokeActive,
}) {
  if (!forwardedEngineStrokeActive) {
    return false;
  }
  final previousFamily = _engineForwardedPointerFamily(previous);
  if (previousFamily == _EngineForwardedPointerFamily.none) {
    return false;
  }
  final nextFamily = _engineForwardedPointerFamily(next);
  return previousFamily != nextFamily;
}

bool shouldClearEngineBrushPreviewOnToolSwitch({
  required ToolId? previous,
  required ToolId next,
}) {
  return previous != null &&
      isEngineBrushTool(previous) &&
      !isEngineBrushTool(next);
}

class ViewportInputSession {
  bool _forwardedEngineStrokeActive = false;
  ToolId? _selectedTool;
  int? _strokePointer;
  int? _strokeCompositionId;
  int? _panPointer;
  Offset _lastPanPosition = Offset.zero;
  bool _spaceHeld = false;

  bool shouldHandleScrollZoom(PointerScrollEvent event) {
    if (_panPointer != null) {
      return false;
    }
    return true;
  }

  bool shouldStartPan(PointerDownEvent event) {
    return _shouldStartPan(event);
  }

  bool handleKeyEvent(KeyEvent event) {
    if (event.logicalKey != LogicalKeyboardKey.space) {
      return false;
    }
    if (event is KeyDownEvent || event is KeyRepeatEvent) {
      _spaceHeld = true;
      return true;
    }
    if (event is KeyUpEvent) {
      _spaceHeld = false;
      return true;
    }
    return false;
  }

  void cancelTransientInput({
    required bool engineInitialized,
    required ViewportPointerPost postPointer,
  }) {
    if (_forwardedEngineStrokeActive && engineInitialized) {
      postPointer(
        const EnginePointerEvent(
          type: EnginePointerEventType.cancel,
          kind: EnginePointerKind.mouse,
          coordinateSpace: EnginePointerCoordinateSpace.engineOutputPixels,
          x: 0,
          y: 0,
        ),
      );
    }
    _forwardedEngineStrokeActive = false;
    _strokePointer = null;
    _strokeCompositionId = null;
    _panPointer = null;
    _lastPanPosition = Offset.zero;
    _spaceHeld = false;
  }

  void handleToolSelectionChange({
    required ToolId? previous,
    required ToolId next,
    required bool engineInitialized,
    required ViewportPointerPost postPointer,
  }) {
    final effectivePrevious = _selectedTool ?? previous;
    if (_selectedTool == next) {
      return;
    }
    final shouldCancelStroke = shouldCancelForwardedEngineStrokeOnToolSwitch(
      previous: effectivePrevious,
      next: next,
      forwardedEngineStrokeActive: _forwardedEngineStrokeActive,
    );
    final shouldClearBrushPreview = shouldClearEngineBrushPreviewOnToolSwitch(
      previous: effectivePrevious,
      next: next,
    );
    _selectedTool = next;
    if (!shouldCancelStroke && !shouldClearBrushPreview) {
      return;
    }

    if (engineInitialized) {
      postPointer(
        const EnginePointerEvent(
          type: EnginePointerEventType.cancel,
          kind: EnginePointerKind.mouse,
          coordinateSpace: EnginePointerCoordinateSpace.engineOutputPixels,
          x: 0,
          y: 0,
        ),
      );
    }
    _forwardedEngineStrokeActive = false;
    _strokePointer = null;
    _strokeCompositionId = null;
  }

  void handleInputTargetChange({
    required int activeCompositionId,
    required bool activeLayerAcceptsInput,
    required bool engineInitialized,
    required ViewportPointerPost postPointer,
  }) {
    if (!_forwardedEngineStrokeActive) {
      return;
    }
    final targetChanged =
        _strokeCompositionId != null &&
        _strokeCompositionId != activeCompositionId;
    if (activeLayerAcceptsInput && !targetChanged) {
      return;
    }

    if (engineInitialized) {
      postPointer(
        const EnginePointerEvent(
          type: EnginePointerEventType.cancel,
          kind: EnginePointerKind.mouse,
          coordinateSpace: EnginePointerCoordinateSpace.engineOutputPixels,
          x: 0,
          y: 0,
        ),
      );
    }
    _forwardedEngineStrokeActive = false;
    _strokePointer = null;
    _strokeCompositionId = null;
  }

  void handlePointerDown(
    PointerDownEvent event, {
    required ViewportInputContext context,
    required ViewportPointerPost postPointer,
  }) {
    if (_shouldStartPan(event)) {
      _panPointer = event.pointer;
      _lastPanPosition = event.localPosition;
      return;
    }

    if (!context.engineInitialized ||
        !canForwardEngineViewportPointer(
          type: EnginePointerEventType.down,
          selectedTool: context.selectedTool,
          activeLayerAcceptsInput: context.activeLayerAcceptsInput,
          transformGestureEnabled: context.transformGestureEnabled,
          forwardedEngineStrokeActive: _forwardedEngineStrokeActive,
        )) {
      return;
    }
    if (_forwardedEngineStrokeActive) {
      return;
    }

    final outputPoint = logicalViewportToOutputPixel(
      viewportLogicalPoint: event.localPosition,
      viewportLogicalSize: context.viewportLogicalSize,
      outputPixelSize: context.outputPixelSize,
      requireInsideViewport: true,
      clampToOutputBounds: false,
    );
    if (outputPoint == null) {
      return;
    }

    postPointer(
      _toEnginePointerEvent(
        type: EnginePointerEventType.down,
        event: event,
        outputPoint: outputPoint,
      ),
    );
    _forwardedEngineStrokeActive = true;
    _strokePointer = event.pointer;
    _strokeCompositionId = context.activeCompositionId;
  }

  void handlePointerMove(
    PointerMoveEvent event, {
    required ViewportInputContext context,
    required ViewportPanCallback panBy,
    required ViewportPointerPost postPointer,
  }) {
    if (_panPointer == event.pointer) {
      final delta = event.localPosition - _lastPanPosition;
      _lastPanPosition = event.localPosition;
      panBy(delta);
      return;
    }

    if (!context.engineInitialized ||
        !canForwardEngineViewportPointer(
          type: EnginePointerEventType.move,
          selectedTool: context.selectedTool,
          activeLayerAcceptsInput: context.activeLayerAcceptsInput,
          transformGestureEnabled: context.transformGestureEnabled,
          forwardedEngineStrokeActive: _forwardedEngineStrokeActive,
        )) {
      return;
    }
    if (_strokePointer != event.pointer) {
      return;
    }

    final outputPoint = logicalViewportToOutputPixel(
      viewportLogicalPoint: event.localPosition,
      viewportLogicalSize: context.viewportLogicalSize,
      outputPixelSize: context.outputPixelSize,
      requireInsideViewport: false,
      clampToOutputBounds: !isEngineTransformTool(context.selectedTool),
    );
    if (outputPoint == null) {
      return;
    }

    postPointer(
      _toEnginePointerEvent(
        type: EnginePointerEventType.move,
        event: event,
        outputPoint: outputPoint,
      ),
    );
  }

  void handlePointerHover(
    PointerHoverEvent event, {
    required ViewportInputContext context,
    required ViewportPointerPost postPointer,
  }) {
    if (_forwardedEngineStrokeActive ||
        _panPointer != null ||
        !context.engineInitialized ||
        !isEngineForwardedPointerTool(context.selectedTool)) {
      return;
    }
    if (isEngineBrushTool(context.selectedTool) &&
        !context.activeLayerAcceptsInput) {
      return;
    }

    final outputPoint = logicalViewportToOutputPixel(
      viewportLogicalPoint: event.localPosition,
      viewportLogicalSize: context.viewportLogicalSize,
      outputPixelSize: context.outputPixelSize,
      requireInsideViewport: true,
      clampToOutputBounds: false,
    );
    if (outputPoint == null) {
      return;
    }

    postPointer(
      _toEnginePointerEvent(
        type: EnginePointerEventType.hover,
        event: event,
        outputPoint: outputPoint,
      ),
    );
  }

  Future<bool> handlePointerUp(
    PointerUpEvent event, {
    required ViewportInputContext context,
    required ViewportPointerPost postPointer,
  }) async {
    if (_panPointer == event.pointer) {
      _panPointer = null;
      return false;
    }

    if (_strokePointer != event.pointer) {
      return false;
    }
    try {
      if (!context.engineInitialized ||
          !canForwardEngineViewportPointer(
            type: EnginePointerEventType.up,
            selectedTool: context.selectedTool,
            activeLayerAcceptsInput: context.activeLayerAcceptsInput,
            transformGestureEnabled: context.transformGestureEnabled,
            forwardedEngineStrokeActive: _forwardedEngineStrokeActive,
          )) {
        return false;
      }

      final outputPoint = logicalViewportToOutputPixel(
        viewportLogicalPoint: event.localPosition,
        viewportLogicalSize: context.viewportLogicalSize,
        outputPixelSize: context.outputPixelSize,
        requireInsideViewport: false,
        clampToOutputBounds: !isEngineTransformTool(context.selectedTool),
      );
      if (outputPoint == null) {
        return false;
      }

      final posted = postPointer(
        _toEnginePointerEvent(
          type: EnginePointerEventType.up,
          event: event,
          outputPoint: outputPoint,
        ),
      );
      if (posted is Future<void>) {
        await posted;
      }
      return true;
    } finally {
      _forwardedEngineStrokeActive = false;
      _strokePointer = null;
      _strokeCompositionId = null;
    }
  }

  Future<bool> handlePointerCancel(
    PointerCancelEvent event, {
    required ViewportInputContext context,
    required ViewportPointerPost postPointer,
  }) async {
    if (_panPointer == event.pointer) {
      _panPointer = null;
      return false;
    }

    if (_strokePointer != event.pointer) {
      return false;
    }
    try {
      if (!context.engineInitialized ||
          !canForwardEngineViewportPointer(
            type: EnginePointerEventType.cancel,
            selectedTool: context.selectedTool,
            activeLayerAcceptsInput: context.activeLayerAcceptsInput,
            transformGestureEnabled: context.transformGestureEnabled,
            forwardedEngineStrokeActive: _forwardedEngineStrokeActive,
          )) {
        return false;
      }

      final outputPoint = logicalViewportToOutputPixel(
        viewportLogicalPoint: event.localPosition,
        viewportLogicalSize: context.viewportLogicalSize,
        outputPixelSize: context.outputPixelSize,
        requireInsideViewport: false,
        clampToOutputBounds: !isEngineTransformTool(context.selectedTool),
      );
      if (outputPoint == null) {
        return false;
      }

      final posted = postPointer(
        _toEnginePointerEvent(
          type: EnginePointerEventType.cancel,
          event: event,
          outputPoint: outputPoint,
        ),
      );
      if (posted is Future<void>) {
        await posted;
      }
      return true;
    } finally {
      _forwardedEngineStrokeActive = false;
      _strokePointer = null;
      _strokeCompositionId = null;
    }
  }

  bool _shouldStartPan(PointerDownEvent event) {
    final isMiddleDown = event.buttons & kMiddleMouseButton != 0;
    final isSpacePanPrimary =
        _spaceHeld && event.buttons & kPrimaryMouseButton != 0;
    return isMiddleDown || isSpacePanPrimary;
  }

  EnginePointerEvent _toEnginePointerEvent({
    required EnginePointerEventType type,
    required PointerEvent event,
    required Offset outputPoint,
  }) {
    final orientationRadians = event.orientation;
    final tiltRadians = event.tilt;
    int inputFlags = 0;
    if (event.kind == PointerDeviceKind.stylus ||
        event.kind == PointerDeviceKind.invertedStylus) {
      inputFlags |= enginePointerInputFlagHasOrientationRadians;
      inputFlags |= enginePointerInputFlagHasTiltRadians;
    }
    return EnginePointerEvent(
      type: type,
      kind: _kind(event.kind),
      coordinateSpace: EnginePointerCoordinateSpace.engineOutputPixels,
      pointerId: event.pointer,
      timestampSeconds: event.timeStamp.inMicroseconds / 1000000.0,
      x: outputPoint.dx,
      y: outputPoint.dy,
      pressure: event.pressure,
      // Flutter tilt is inclination magnitude (radians); orientation is
      // azimuth. Decompose into X/Y tilt and convert to degrees.
      tiltX: event.tilt * math.cos(event.orientation) * (180.0 / math.pi),
      tiltY: event.tilt * math.sin(event.orientation) * (180.0 / math.pi),
      orientationRadians: orientationRadians,
      tiltRadians: tiltRadians,
      buttons: event.buttons,
      modifiers: 0,
      inputFlags: inputFlags,
    );
  }

  EnginePointerKind _kind(PointerDeviceKind kind) => switch (kind) {
    PointerDeviceKind.touch => EnginePointerKind.touch,
    PointerDeviceKind.stylus ||
    PointerDeviceKind.invertedStylus => EnginePointerKind.stylus,
    _ => EnginePointerKind.mouse,
  };
}
