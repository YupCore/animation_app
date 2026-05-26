import 'dart:async';
import 'dart:math' as math;
import 'dart:ui';

import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:animation_app/features/viewport/domain/viewport_transform.dart';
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
    required this.activeCompositionId,
    required this.compositionSize,
    required this.metrics,
  });

  final ToolId selectedTool;
  final bool engineInitialized;
  final bool activeLayerAcceptsInput;
  final int activeCompositionId;
  final Size compositionSize;
  final ViewportDisplayMetrics metrics;
}

bool isEngineBrushTool(ToolId tool) =>
    tool == ToolId.brush ||
    tool == ToolId.handMovingRight ||
    tool == ToolId.droplet ||
    tool == ToolId.eraser;

bool canForwardEngineViewportPointer({
  required EnginePointerEventType type,
  required ToolId selectedTool,
  required bool activeLayerAcceptsInput,
  required bool forwardedEngineStrokeActive,
}) {
  switch (type) {
    case EnginePointerEventType.down:
      return isEngineBrushTool(selectedTool) && activeLayerAcceptsInput;
    case EnginePointerEventType.move:
      return isEngineBrushTool(selectedTool) &&
          activeLayerAcceptsInput &&
          forwardedEngineStrokeActive;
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
  return previous != null &&
      isEngineBrushTool(previous) &&
      !isEngineBrushTool(next) &&
      forwardedEngineStrokeActive;
}

class ViewportInputSession {
  bool _forwardedEngineStrokeActive = false;
  int? _strokePointer;
  int? _strokeCompositionId;
  int? _panPointer;
  Offset _lastPanPosition = Offset.zero;
  Offset? _smoothedCanvasPoint;
  bool _spaceHeld = false;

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
    _smoothedCanvasPoint = null;
    _spaceHeld = false;
  }

  void handleToolSelectionChange({
    required ToolId? previous,
    required ToolId next,
    required bool engineInitialized,
    required ViewportPointerPost postPointer,
  }) {
    if (!shouldCancelForwardedEngineStrokeOnToolSwitch(
      previous: previous,
      next: next,
      forwardedEngineStrokeActive: _forwardedEngineStrokeActive,
    )) {
      return;
    }

    if (engineInitialized) {
      postPointer(
        const EnginePointerEvent(
          type: EnginePointerEventType.cancel,
          kind: EnginePointerKind.mouse,
          x: 0,
          y: 0,
        ),
      );
    }
    _forwardedEngineStrokeActive = false;
    _strokePointer = null;
    _strokeCompositionId = null;
    _smoothedCanvasPoint = null;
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
          x: 0,
          y: 0,
        ),
      );
    }
    _forwardedEngineStrokeActive = false;
    _strokePointer = null;
    _strokeCompositionId = null;
    _smoothedCanvasPoint = null;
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
          forwardedEngineStrokeActive: _forwardedEngineStrokeActive,
        )) {
      return;
    }
    if (_forwardedEngineStrokeActive) {
      return;
    }

    final canvasPoint = _mapCanvasPoint(
      event,
      context: context,
      requireInside: true,
      clampToBounds: false,
    );
    if (canvasPoint == null) {
      return;
    }

    _smoothedCanvasPoint = canvasPoint;
    postPointer(
      _toEnginePointerEvent(
        type: EnginePointerEventType.down,
        event: event,
        canvasPoint: _smoothedCanvasPoint!,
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
          forwardedEngineStrokeActive: _forwardedEngineStrokeActive,
        )) {
      return;
    }
    if (_strokePointer != event.pointer) {
      return;
    }

    final canvasPoint = _mapCanvasPoint(
      event,
      context: context,
      requireInside: false,
      clampToBounds: true,
    );
    if (canvasPoint == null) {
      return;
    }

    _smoothedCanvasPoint = smoothZoomedOutCanvasPoint(
      previous: _smoothedCanvasPoint,
      next: canvasPoint,
      displayScale: context.metrics.displayScale,
    );
    postPointer(
      _toEnginePointerEvent(
        type: EnginePointerEventType.move,
        event: event,
        canvasPoint: _smoothedCanvasPoint!,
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
        !isEngineBrushTool(context.selectedTool)) {
      return;
    }
    if (!context.activeLayerAcceptsInput) {
      return;
    }

    final canvasPoint = _mapCanvasPoint(
      event,
      context: context,
      requireInside: true,
      clampToBounds: false,
    );
    if (canvasPoint == null) {
      return;
    }

    postPointer(
      _toEnginePointerEvent(
        type: EnginePointerEventType.move,
        event: event,
        canvasPoint: canvasPoint,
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
            forwardedEngineStrokeActive: _forwardedEngineStrokeActive,
          )) {
        return false;
      }

      final canvasPoint = _mapCanvasPoint(
        event,
        context: context,
        requireInside: false,
        clampToBounds: true,
      );
      if (canvasPoint == null) {
        return false;
      }

      _smoothedCanvasPoint = smoothZoomedOutCanvasPoint(
        previous: _smoothedCanvasPoint,
        next: canvasPoint,
        displayScale: context.metrics.displayScale,
      );
      final posted = postPointer(
        _toEnginePointerEvent(
          type: EnginePointerEventType.up,
          event: event,
          canvasPoint: _smoothedCanvasPoint!,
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
      _smoothedCanvasPoint = null;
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
            forwardedEngineStrokeActive: _forwardedEngineStrokeActive,
          )) {
        return false;
      }

      final canvasPoint = _mapCanvasPoint(
        event,
        context: context,
        requireInside: false,
        clampToBounds: true,
      );
      if (canvasPoint == null) {
        return false;
      }

      final posted = postPointer(
        _toEnginePointerEvent(
          type: EnginePointerEventType.cancel,
          event: event,
          canvasPoint: _smoothedCanvasPoint ?? canvasPoint,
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
      _smoothedCanvasPoint = null;
    }
  }

  bool _shouldStartPan(PointerDownEvent event) {
    final isMiddleDown = event.buttons & kMiddleMouseButton != 0;
    final isSpacePanPrimary =
        _spaceHeld && event.buttons & kPrimaryMouseButton != 0;
    return isMiddleDown || isSpacePanPrimary;
  }

  Offset? _mapCanvasPoint(
    PointerEvent event, {
    required ViewportInputContext context,
    required bool requireInside,
    required bool clampToBounds,
  }) {
    return mapViewportToCanvas(
      viewportPoint: event.localPosition,
      compositionSize: context.compositionSize,
      canvasRect: context.metrics.canvasRect,
      requireInside: requireInside,
      clampToBounds: clampToBounds,
    );
  }

  EnginePointerEvent _toEnginePointerEvent({
    required EnginePointerEventType type,
    required PointerEvent event,
    required Offset canvasPoint,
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
      pointerId: event.pointer,
      timestampSeconds: event.timeStamp.inMicroseconds / 1000000.0,
      x: canvasPoint.dx,
      y: canvasPoint.dy,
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
