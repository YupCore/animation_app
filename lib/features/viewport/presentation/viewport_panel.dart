import 'dart:async';
import 'dart:math' as math;
import 'dart:ui';

import 'package:animation_app/features/toolbar/application/toolbar_controller.dart';
import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/features/viewport/domain/viewport_transform.dart';
import 'package:animation_app/shared/engine/engine_input.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:flutter/gestures.dart';
import 'package:flutter/services.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

bool canForwardEngineViewportPointer({
  required EnginePointerEventType type,
  required ToolId selectedTool,
  required bool forwardedEngineStrokeActive,
}) {
  switch (type) {
    case EnginePointerEventType.down:
      return selectedTool == ToolId.brush;
    case EnginePointerEventType.move:
      return selectedTool == ToolId.brush && forwardedEngineStrokeActive;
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
  return previous == ToolId.brush &&
      next != ToolId.brush &&
      forwardedEngineStrokeActive;
}

class ViewportPanel extends ConsumerStatefulWidget {
  const ViewportPanel({super.key});

  @override
  ConsumerState<ViewportPanel> createState() => _ViewportPanelState();
}

class _ViewportPanelState extends ConsumerState<ViewportPanel> {
  final FocusNode _focusNode = FocusNode(debugLabel: 'viewport_panel_focus');
  int? _engineWidth;
  int? _engineHeight;
  bool _forwardedEngineStrokeActive = false;
  int? _strokePointer;
  int? _panPointer;
  Offset _lastPanPosition = Offset.zero;
  Offset? _smoothedCanvasPoint;
  bool _spaceHeld = false;

  @override
  void dispose() {
    _focusNode.dispose();
    super.dispose();
  }

  void _ensureEngineSize(int width, int height) {
    if (width <= 0 || height <= 0) {
      return;
    }
    if (_engineWidth == width && _engineHeight == height) {
      return;
    }

    final service = ref.read(engineServiceProvider.notifier);
    if (!ref.read(engineServiceProvider).initialized) {
      unawaited(service.init(width, height));
    } else {
      unawaited(service.resize(width, height));
    }
    _engineWidth = width;
    _engineHeight = height;
  }

  EnginePointerKind _kind(PointerDeviceKind kind) => switch (kind) {
    PointerDeviceKind.touch => EnginePointerKind.touch,
    PointerDeviceKind.stylus ||
    PointerDeviceKind.invertedStylus => EnginePointerKind.stylus,
    _ => EnginePointerKind.mouse,
  };

  int _primaryButton(int buttons) {
    if (buttons & kPrimaryButton != 0) return 0;
    if (buttons & kSecondaryButton != 0) return 1;
    if (buttons & kTertiaryButton != 0) return 2;
    return 0;
  }

  void _post(EnginePointerEventType type, PointerEvent e, Offset canvasPoint) {
    ref
        .read(engineServiceProvider.notifier)
        .postPointerUnawaited(
          EnginePointerEvent(
            type: type,
            kind: _kind(e.kind),
            x: canvasPoint.dx,
            y: canvasPoint.dy,
            pressure: e.pressure,
            // Flutter tilt is inclination magnitude (radians); orientation is
            // azimuth. Decompose into X/Y tilt and convert to degrees.
            tiltX: e.tilt * math.cos(e.orientation) * (180.0 / math.pi),
            tiltY: e.tilt * math.sin(e.orientation) * (180.0 / math.pi),
            button: _primaryButton(e.buttons),
          ),
        );
  }

  void _postSyntheticCancel() {
    ref
        .read(engineServiceProvider.notifier)
        .postPointerUnawaited(
          const EnginePointerEvent(
            type: EnginePointerEventType.cancel,
            kind: EnginePointerKind.mouse,
            x: 0,
            y: 0,
          ),
        );
  }

  bool _shouldStartPan(PointerDownEvent event) {
    final isMiddleDown = event.buttons & kMiddleMouseButton != 0;
    final isSpacePanPrimary =
        _spaceHeld && event.buttons & kPrimaryMouseButton != 0;
    return isMiddleDown || isSpacePanPrimary;
  }

  KeyEventResult _onKeyEvent(KeyEvent event) {
    if (event.logicalKey != LogicalKeyboardKey.space) {
      return KeyEventResult.ignored;
    }
    if (event is KeyDownEvent) {
      _spaceHeld = true;
      return KeyEventResult.handled;
    }
    if (event is KeyUpEvent) {
      _spaceHeld = false;
      return KeyEventResult.handled;
    }
    return KeyEventResult.ignored;
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final textureId = ref.watch(
      engineServiceProvider.select((engineState) => engineState.textureId),
    );
    final selectedTool = ref.watch(
      toolbarControllerProvider.select((state) => state.selectedTool),
    );
    final viewportState = ref.watch(viewportPanelControllerProvider);
    final activeComposition = viewportState.activeComposition;
    final compositionSize = Size(
      activeComposition.width.toDouble(),
      activeComposition.height.toDouble(),
    );

    ref.listen(
      toolbarControllerProvider.select((state) => state.selectedTool),
      (previous, next) {
        if (shouldCancelForwardedEngineStrokeOnToolSwitch(
          previous: previous,
          next: next,
          forwardedEngineStrokeActive: _forwardedEngineStrokeActive,
        )) {
          _postSyntheticCancel();
          _forwardedEngineStrokeActive = false;
          _strokePointer = null;
          _smoothedCanvasPoint = null;
        }
      },
    );

    return Focus(
      focusNode: _focusNode,
      onKeyEvent: (_, event) => _onKeyEvent(event),
      child: LayoutBuilder(
        builder: (context, constraints) {
          final viewportSize = Size(
            constraints.maxWidth,
            constraints.maxHeight,
          );
          WidgetsBinding.instance.addPostFrameCallback((_) {
            if (!mounted) return;
            _ensureEngineSize(
              activeComposition.width,
              activeComposition.height,
            );
          });

          final metrics = computeViewportDisplayMetrics(
            viewportSize: viewportSize,
            compositionSize: compositionSize,
            zoomMode: viewportState.transform.zoomMode,
            manualScale: viewportState.transform.manualScale,
            pan: viewportState.transform.pan,
          );

          return Listener(
            onPointerSignal: (event) {
              if (event is! PointerScrollEvent) {
                return;
              }
              final zoomFactor = ref
                  .read(viewportPanelControllerProvider.notifier)
                  .zoomFactorFromScrollDelta(event.scrollDelta.dy);
              ref
                  .read(viewportPanelControllerProvider.notifier)
                  .zoomAt(
                    anchor: event.localPosition,
                    viewportSize: viewportSize,
                    zoomFactor: zoomFactor,
                  );
            },
            onPointerDown: (event) {
              _focusNode.requestFocus();
              if (_shouldStartPan(event)) {
                _panPointer = event.pointer;
                _lastPanPosition = event.localPosition;
                return;
              }
              if (!canForwardEngineViewportPointer(
                type: EnginePointerEventType.down,
                selectedTool: selectedTool,
                forwardedEngineStrokeActive: _forwardedEngineStrokeActive,
              )) {
                return;
              }
              final canvasPoint = mapViewportToCanvas(
                viewportPoint: event.localPosition,
                compositionSize: compositionSize,
                canvasRect: metrics.canvasRect,
                requireInside: true,
                clampToBounds: false,
              );
              if (canvasPoint == null) {
                return;
              }
              _smoothedCanvasPoint = canvasPoint;
              _post(EnginePointerEventType.down, event, _smoothedCanvasPoint!);
              _forwardedEngineStrokeActive = true;
              _strokePointer = event.pointer;
            },
            onPointerMove: (event) {
              if (_panPointer == event.pointer) {
                final delta = event.localPosition - _lastPanPosition;
                _lastPanPosition = event.localPosition;
                ref
                    .read(viewportPanelControllerProvider.notifier)
                    .panBy(delta: delta, viewportSize: viewportSize);
                return;
              }
              if (!canForwardEngineViewportPointer(
                type: EnginePointerEventType.move,
                selectedTool: selectedTool,
                forwardedEngineStrokeActive: _forwardedEngineStrokeActive,
              )) {
                return;
              }
              if (_strokePointer != event.pointer) {
                return;
              }
              final canvasPoint = mapViewportToCanvas(
                viewportPoint: event.localPosition,
                compositionSize: compositionSize,
                canvasRect: metrics.canvasRect,
                requireInside: false,
                clampToBounds: true,
              );
              if (canvasPoint == null) {
                return;
              }
              _smoothedCanvasPoint = smoothZoomedOutCanvasPoint(
                previous: _smoothedCanvasPoint,
                next: canvasPoint,
                displayScale: metrics.displayScale,
              );
              _post(EnginePointerEventType.move, event, _smoothedCanvasPoint!);
            },
            onPointerUp: (event) {
              if (_panPointer == event.pointer) {
                _panPointer = null;
                return;
              }
              if (!canForwardEngineViewportPointer(
                type: EnginePointerEventType.up,
                selectedTool: selectedTool,
                forwardedEngineStrokeActive: _forwardedEngineStrokeActive,
              )) {
                return;
              }
              if (_strokePointer != event.pointer) {
                return;
              }
              final canvasPoint = mapViewportToCanvas(
                viewportPoint: event.localPosition,
                compositionSize: compositionSize,
                canvasRect: metrics.canvasRect,
                requireInside: false,
                clampToBounds: true,
              );
              if (canvasPoint == null) {
                return;
              }
              _smoothedCanvasPoint = smoothZoomedOutCanvasPoint(
                previous: _smoothedCanvasPoint,
                next: canvasPoint,
                displayScale: metrics.displayScale,
              );
              _post(EnginePointerEventType.up, event, _smoothedCanvasPoint!);
              _forwardedEngineStrokeActive = false;
              _strokePointer = null;
              _smoothedCanvasPoint = null;
            },
            onPointerCancel: (event) {
              if (_panPointer == event.pointer) {
                _panPointer = null;
                return;
              }
              if (!canForwardEngineViewportPointer(
                type: EnginePointerEventType.cancel,
                selectedTool: selectedTool,
                forwardedEngineStrokeActive: _forwardedEngineStrokeActive,
              )) {
                return;
              }
              if (_strokePointer != event.pointer) {
                return;
              }
              final canvasPoint = mapViewportToCanvas(
                viewportPoint: event.localPosition,
                compositionSize: compositionSize,
                canvasRect: metrics.canvasRect,
                requireInside: false,
                clampToBounds: true,
              );
              if (canvasPoint == null) {
                return;
              }
              _post(
                EnginePointerEventType.cancel,
                event,
                _smoothedCanvasPoint ?? canvasPoint,
              );
              _forwardedEngineStrokeActive = false;
              _strokePointer = null;
              _smoothedCanvasPoint = null;
            },
            child: ColoredBox(
              color: colors.viewport,
              child: ClipRect(
                child: Stack(
                  children: [
                    Positioned(
                      left: metrics.canvasRect.left,
                      top: metrics.canvasRect.top,
                      width: metrics.canvasRect.width,
                      height: metrics.canvasRect.height,
                      child: textureId != -1
                          ? Texture(textureId: textureId)
                          : const SizedBox.expand(),
                    ),
                  ],
                ),
              ),
            ),
          );
        },
      ),
    );
  }
}
