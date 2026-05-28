import 'dart:async';
import 'dart:typed_data';
import 'dart:ui';

import 'package:animation_app/features/editor_shell/application/editor_hotkey_controller.dart';
import 'package:animation_app/features/editor_shell/application/editor_history_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_history_models.dart';
import 'package:animation_app/features/editor_shell/application/project_startup_controller.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/toolbar/application/toolbar_controller.dart';
import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:animation_app/features/viewport/application/viewport_input_session.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/features/viewport/domain/viewport_transform.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/shared/engine/engine_input.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/app_tooltip.dart';
import 'package:flutter/gestures.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:path/path.dart' as p;
import 'package:shadcn_flutter/shadcn_flutter.dart';

class ViewportPanel extends ConsumerStatefulWidget {
  const ViewportPanel({super.key});

  @override
  ConsumerState<ViewportPanel> createState() => _ViewportPanelState();
}

class _ViewportPanelState extends ConsumerState<ViewportPanel>
    with WidgetsBindingObserver {
  final FocusNode _focusNode = FocusNode(debugLabel: 'viewport_panel_focus');
  final ViewportInputSession _inputSession = ViewportInputSession();
  late final EngineService _engine;
  late final ViewportPanelController _viewportController;
  int? _lastOutputWidth;
  int? _lastOutputHeight;
  int? _lastOverlayOutputWidth;
  int? _lastOverlayOutputHeight;
  Offset? _lastOverlayCanvasOrigin;
  Offset? _lastOverlayScale;
  int? _pendingOutputWidth;
  int? _pendingOutputHeight;
  int? _pendingOverlayOutputWidth;
  int? _pendingOverlayOutputHeight;
  Offset? _pendingOverlayCanvasOrigin;
  Offset? _pendingOverlayScale;
  EngineViewportCameraState? _lastViewportCameraState;
  EngineViewportCameraState? _pendingViewportCameraState;
  bool _outputResizeInFlight = false;
  bool _viewportCameraSyncInFlight = false;
  bool _viewportCameraSyncErrorReported = false;
  bool _disposed = false;
  bool _engineInitialized = false;
  bool _engineReadyForInput = false;
  bool _activeLayerAcceptsInput = false;
  bool _restoreCandidateRequested = false;
  int _activeCompositionId = 0;

  @override
  void initState() {
    super.initState();
    WidgetsBinding.instance.addObserver(this);
    _engine = ref.read(engineServiceProvider.notifier);
    _viewportController = ref.read(viewportPanelControllerProvider.notifier);
  }

  Future<void> _ensureEngineInitialized(
    int width,
    int height, {
    required NativeOverlayPresentationMetrics overlayMetrics,
  }) async {
    final overlayWidth = overlayMetrics.size.width;
    final overlayHeight = overlayMetrics.size.height;
    if (width <= 0 || height <= 0 || overlayWidth <= 0 || overlayHeight <= 0) {
      return;
    }
    if (_engineInitialized) {
      return;
    }
    try {
      await _engine.init(
        width,
        height,
        overlayWidth: overlayWidth,
        overlayHeight: overlayHeight,
        overlayCanvasOriginX: overlayMetrics.canvasOrigin.dx,
        overlayCanvasOriginY: overlayMetrics.canvasOrigin.dy,
        overlayScaleX: overlayMetrics.scale.dx,
        overlayScaleY: overlayMetrics.scale.dy,
      );
    } catch (_) {
      // Next frame retries; native resize/init errors are platform-visible.
    }
  }

  @override
  void dispose() {
    _disposed = true;
    WidgetsBinding.instance.removeObserver(this);
    _focusNode.dispose();
    super.dispose();
  }

  @override
  void didChangeAppLifecycleState(AppLifecycleState state) {
    switch (state) {
      case AppLifecycleState.inactive:
      case AppLifecycleState.hidden:
      case AppLifecycleState.paused:
      case AppLifecycleState.detached:
        _cancelTransientInput();
      case AppLifecycleState.resumed:
        break;
    }
  }

  @override
  void didChangeViewFocus(ViewFocusEvent event) {
    if (event.state == ViewFocusState.unfocused) {
      _cancelTransientInput();
    }
  }

  void _cancelTransientInput() {
    _inputSession.cancelTransientInput(
      engineInitialized: _engineReadyForInput,
      postPointer: _postPointer,
    );
  }

  Future<void> _ensureViewportOutputSize(
    int width,
    int height, {
    required NativeOverlayPresentationMetrics overlayMetrics,
  }) async {
    final overlayWidth = overlayMetrics.size.width;
    final overlayHeight = overlayMetrics.size.height;
    if (width <= 0 ||
        height <= 0 ||
        overlayWidth <= 0 ||
        overlayHeight <= 0 ||
        !_engineInitialized) {
      return;
    }
    _pendingOutputWidth = width;
    _pendingOutputHeight = height;
    _pendingOverlayOutputWidth = overlayWidth;
    _pendingOverlayOutputHeight = overlayHeight;
    _pendingOverlayCanvasOrigin = overlayMetrics.canvasOrigin;
    _pendingOverlayScale = overlayMetrics.scale;
    if (_outputResizeInFlight) {
      return;
    }

    _outputResizeInFlight = true;
    try {
      while (mounted) {
        final nextWidth = _pendingOutputWidth;
        final nextHeight = _pendingOutputHeight;
        final nextOverlayWidth = _pendingOverlayOutputWidth;
        final nextOverlayHeight = _pendingOverlayOutputHeight;
        final nextOverlayCanvasOrigin = _pendingOverlayCanvasOrigin;
        final nextOverlayScale = _pendingOverlayScale;
        if (nextWidth == null ||
            nextHeight == null ||
            nextOverlayWidth == null ||
            nextOverlayHeight == null ||
            nextOverlayCanvasOrigin == null ||
            nextOverlayScale == null) {
          break;
        }
        _pendingOutputWidth = null;
        _pendingOutputHeight = null;
        _pendingOverlayOutputWidth = null;
        _pendingOverlayOutputHeight = null;
        _pendingOverlayCanvasOrigin = null;
        _pendingOverlayScale = null;

        if (_lastOutputWidth == nextWidth &&
            _lastOutputHeight == nextHeight &&
            _lastOverlayOutputWidth == nextOverlayWidth &&
            _lastOverlayOutputHeight == nextOverlayHeight &&
            _lastOverlayCanvasOrigin == nextOverlayCanvasOrigin &&
            _lastOverlayScale == nextOverlayScale) {
          continue;
        }

        try {
          await _engine.resizeOutput(
            nextWidth,
            nextHeight,
            overlayWidth: nextOverlayWidth,
            overlayHeight: nextOverlayHeight,
            overlayCanvasOriginX: nextOverlayCanvasOrigin.dx,
            overlayCanvasOriginY: nextOverlayCanvasOrigin.dy,
            overlayScaleX: nextOverlayScale.dx,
            overlayScaleY: nextOverlayScale.dy,
          );
          _lastOutputWidth = nextWidth;
          _lastOutputHeight = nextHeight;
          _lastOverlayOutputWidth = nextOverlayWidth;
          _lastOverlayOutputHeight = nextOverlayHeight;
          _lastOverlayCanvasOrigin = nextOverlayCanvasOrigin;
          _lastOverlayScale = nextOverlayScale;
        } catch (_) {
          _lastOutputWidth = null;
          _lastOutputHeight = null;
          _lastOverlayOutputWidth = null;
          _lastOverlayOutputHeight = null;
          _lastOverlayCanvasOrigin = null;
          _lastOverlayScale = null;
          if (_pendingOutputWidth == null ||
              _pendingOutputHeight == null ||
              _pendingOverlayOutputWidth == null ||
              _pendingOverlayOutputHeight == null ||
              _pendingOverlayCanvasOrigin == null ||
              _pendingOverlayScale == null) {
            break;
          }
        }
      }
    } finally {
      _outputResizeInFlight = false;
    }
  }

  Future<void> _ensureViewportCameraState(
    EngineViewportCameraState cameraState,
  ) async {
    if (!_engineInitialized) {
      return;
    }
    _pendingViewportCameraState = cameraState;
    if (_viewportCameraSyncInFlight) {
      return;
    }

    _viewportCameraSyncInFlight = true;
    try {
      while (mounted) {
        final nextState = _pendingViewportCameraState;
        if (nextState == null) {
          break;
        }
        _pendingViewportCameraState = null;
        final previousState = _lastViewportCameraState;
        if (previousState != null &&
            _viewportCameraStateEquals(previousState, nextState)) {
          continue;
        }

        try {
          await _engine.setViewportCameraState(nextState);
          _lastViewportCameraState = nextState;
          _viewportCameraSyncErrorReported = false;
        } catch (error, stackTrace) {
          if (!_viewportCameraSyncErrorReported) {
            _viewportCameraSyncErrorReported = true;
            FlutterError.reportError(
              FlutterErrorDetails(
                exception: error,
                stack: stackTrace,
                library: 'viewport',
                context: ErrorDescription(
                  'while syncing viewport camera parity state',
                ),
              ),
            );
          }
          _lastViewportCameraState = null;
          if (_pendingViewportCameraState == null) {
            break;
          }
        }
      }
    } finally {
      _viewportCameraSyncInFlight = false;
    }
  }

  KeyEventResult _onKeyEvent(KeyEvent event) {
    final hotkeyResult = ref.read(editorHotkeyDispatcherProvider).handle(event);
    if (hotkeyResult == KeyEventResult.handled) {
      return hotkeyResult;
    }
    return _inputSession.handleKeyEvent(event)
        ? KeyEventResult.handled
        : KeyEventResult.ignored;
  }

  void _postPointer(EnginePointerEvent event) {
    if (_disposed) {
      return;
    }
    _engine.postPointerUnawaited(event);
  }

  Future<void> _postPointerAwaited(EnginePointerEvent event) async {
    if (_disposed) {
      return;
    }
    await _engine.postPointerAwaited(event);
  }

  Future<void> _recordCommittedBrushStroke(ToolId selectedTool) async {
    final snapshot = await _engine.takeCommittedBrushStrokeUndo();
    if (_disposed || snapshot == null || snapshot.isEmpty) {
      return;
    }
    final historyPayload = Uint8List.fromList(snapshot);
    ref
        .read(editorHistoryControllerProvider.notifier)
        .recordApplied(
          CallbackHistoryCommand(
            label: _brushStrokeHistoryLabel(selectedTool),
            undo: (ref) => ref
                .read(engineServiceProvider.notifier)
                .undoBrushStroke(historyPayload),
            redo: (ref) => ref
                .read(engineServiceProvider.notifier)
                .redoBrushStroke(historyPayload),
            dispose: (ref) {
              try {
                unawaited(
                  ref
                      .read(engineServiceProvider.notifier)
                      .releaseBrushStrokeUndo(historyPayload)
                      .catchError((Object _) {}),
                );
              } catch (_) {}
            },
          ),
        );
  }

  String _brushStrokeHistoryLabel(ToolId selectedTool) =>
      switch (selectedTool) {
        ToolId.droplet => 'Blur stroke',
        ToolId.eraser => 'Eraser stroke',
        ToolId.handMovingRight => 'Smudge stroke',
        _ => 'Brush stroke',
      };

  Future<void> _finishPointerStroke(
    Future<bool> terminalPointer,
    ToolId selectedTool,
  ) async {
    try {
      final postedTerminalPointer = await terminalPointer;
      if (!postedTerminalPointer) {
        return;
      }
      await _recordCommittedBrushStroke(selectedTool);
    } catch (error, stackTrace) {
      FlutterError.reportError(
        FlutterErrorDetails(
          exception: error,
          stack: stackTrace,
          library: 'viewport',
          context: ErrorDescription('while committing a brush stroke'),
        ),
      );
    }
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final fallbackTextureId = ref.watch(
      engineServiceProvider.select((engineState) => engineState.textureId),
    );
    final overlayTextureId = ref.watch(
      engineServiceProvider.select(
        (engineState) => engineState.overlayTextureId,
      ),
    );
    final engineInitialized = ref.watch(
      engineServiceProvider.select((engineState) => engineState.initialized),
    );
    final projectReady = ref.watch(
      engineServiceProvider.select((engineState) => engineState.projectReady),
    );
    final selectedTool = ref.watch(
      toolbarControllerProvider.select((state) => state.selectedTool),
    );
    final historyBusy = ref.watch(
      editorHistoryControllerProvider.select((state) => state.busy),
    );
    final viewportState = ref.watch(viewportPanelControllerProvider);
    final timelineActiveLayerAcceptsInput = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => _activeLayerAcceptsInputForTimelineState(
          state,
          viewportState.activeCompositionId,
        ),
      ),
    );
    final activeLayerAcceptsInput =
        timelineActiveLayerAcceptsInput && !historyBusy;
    final compositionSize = Size(
      viewportState.compositionWidth.toDouble(),
      viewportState.compositionHeight.toDouble(),
    );
    _engineInitialized = engineInitialized;
    _engineReadyForInput = engineInitialized && projectReady;
    _activeLayerAcceptsInput = activeLayerAcceptsInput;
    _activeCompositionId = viewportState.activeCompositionId;
    if (!projectReady) {
      _lastViewportCameraState = null;
      _pendingViewportCameraState = null;
    }
    if (engineInitialized && !projectReady && !_restoreCandidateRequested) {
      _restoreCandidateRequested = true;
      WidgetsBinding.instance.addPostFrameCallback((_) {
        if (!mounted) return;
        unawaited(
          ref
              .read(projectStartupControllerProvider.notifier)
              .loadRestoreCandidate(),
        );
      });
    }

    ref.listen(
      toolbarControllerProvider.select((state) => state.selectedTool),
      (previous, next) {
        _inputSession.handleToolSelectionChange(
          previous: previous,
          next: next,
          engineInitialized: _engineReadyForInput,
          postPointer: _postPointer,
        );
      },
    );
    ref.listen(
      timelinePanelControllerProvider.select(
        (state) => _activeLayerAcceptsInputForTimelineState(
          state,
          viewportState.activeCompositionId,
        ),
      ),
      (previous, next) {
        _inputSession.handleInputTargetChange(
          activeCompositionId: _activeCompositionId,
          activeLayerAcceptsInput: next,
          engineInitialized: _engineReadyForInput,
          postPointer: _postPointer,
        );
      },
    );
    ref.listen(
      viewportPanelControllerProvider.select(
        (state) => state.activeCompositionId,
      ),
      (previous, next) {
        _inputSession.handleInputTargetChange(
          activeCompositionId: next,
          activeLayerAcceptsInput: _activeLayerAcceptsInput,
          engineInitialized: _engineReadyForInput,
          postPointer: _postPointer,
        );
      },
    );

    return Focus(
      focusNode: _focusNode,
      onFocusChange: (hasFocus) {
        if (!hasFocus) {
          _cancelTransientInput();
        }
      },
      onKeyEvent: (_, event) => _onKeyEvent(event),
      child: LayoutBuilder(
        builder: (context, constraints) {
          final viewportSize = Size(
            constraints.maxWidth,
            constraints.maxHeight,
          );
          final devicePixelRatio = View.of(context).devicePixelRatio;
          _viewportController.rememberViewportSize(viewportSize);
          final metrics = snapViewportDisplayMetricsToDevicePixels(
            computeViewportDisplayMetrics(
              viewportSize: viewportSize,
              compositionSize: compositionSize,
              zoomMode: viewportState.transform.zoomMode,
              manualScale: viewportState.transform.manualScale,
              pan: viewportState.transform.pan,
            ),
            devicePixelRatio: devicePixelRatio,
            compositionSize: compositionSize,
          );
          final presentationSize = computeNativePresentationSize(
            compositionSize: compositionSize,
            displaySize: metrics.canvasRect.size,
            devicePixelRatio: devicePixelRatio,
          );
          final overlayMetrics = computeNativeOverlayPresentationMetrics(
            viewportSize: viewportSize,
            canvasRect: metrics.canvasRect,
            compositionSize: compositionSize,
            displaySize: metrics.canvasRect.size,
            devicePixelRatio: devicePixelRatio,
          );
          final cameraState = EngineViewportCameraState(
            viewportWidth: viewportSize.width
                .round()
                .clamp(1, 0x7fffffff)
                .toInt(),
            viewportHeight: viewportSize.height
                .round()
                .clamp(1, 0x7fffffff)
                .toInt(),
            compositionWidth: compositionSize.width
                .round()
                .clamp(1, 0x7fffffff)
                .toInt(),
            compositionHeight: compositionSize.height
                .round()
                .clamp(1, 0x7fffffff)
                .toInt(),
            zoomMode: _toEngineViewportZoomMode(
              viewportState.transform.zoomMode,
            ),
            manualScale: viewportState.transform.manualScale,
            panX: viewportState.transform.pan.dx,
            panY: viewportState.transform.pan.dy,
            devicePixelRatio: devicePixelRatio,
          );
          WidgetsBinding.instance.addPostFrameCallback((_) {
            if (!mounted) return;
            unawaited(
              _ensureEngineInitialized(
                presentationSize.width,
                presentationSize.height,
                overlayMetrics: overlayMetrics,
              ),
            );
            if (projectReady) {
              unawaited(
                _ensureViewportOutputSize(
                  presentationSize.width,
                  presentationSize.height,
                  overlayMetrics: overlayMetrics,
                ),
              );
              unawaited(_ensureViewportCameraState(cameraState));
            }
          });
          final textureId = fallbackTextureId;

          return Listener(
            key: ValueKey(
              'viewport-input-listener-${viewportState.activeCompositionId}',
            ),
            behavior: HitTestBehavior.opaque,
            onPointerSignal: (event) {
              if (_disposed) {
                return;
              }
              if (event is! PointerScrollEvent) {
                return;
              }
              final zoomFactor = _viewportController.zoomFactorFromScrollDelta(
                event.scrollDelta.dy,
              );
              _viewportController.zoomAt(
                anchor: event.localPosition,
                viewportSize: viewportSize,
                zoomFactor: zoomFactor,
              );
            },
            onPointerDown: (event) {
              if (_disposed) {
                return;
              }
              _focusNode.requestFocus();
              _inputSession.handlePointerDown(
                event,
                context: ViewportInputContext(
                  selectedTool: selectedTool,
                  engineInitialized: engineInitialized && projectReady,
                  activeLayerAcceptsInput: activeLayerAcceptsInput,
                  activeCompositionId: viewportState.activeCompositionId,
                  compositionSize: compositionSize,
                  metrics: metrics,
                ),
                postPointer: _postPointer,
              );
            },
            onPointerMove: (event) {
              if (_disposed) {
                return;
              }
              _inputSession.handlePointerMove(
                event,
                context: ViewportInputContext(
                  selectedTool: selectedTool,
                  engineInitialized: engineInitialized && projectReady,
                  activeLayerAcceptsInput: activeLayerAcceptsInput,
                  activeCompositionId: viewportState.activeCompositionId,
                  compositionSize: compositionSize,
                  metrics: metrics,
                ),
                panBy: (delta) {
                  _viewportController.panBy(
                    delta: delta,
                    viewportSize: viewportSize,
                  );
                },
                postPointer: _postPointer,
              );
            },
            onPointerHover: (event) {
              if (_disposed) {
                return;
              }
              _inputSession.handlePointerHover(
                event,
                context: ViewportInputContext(
                  selectedTool: selectedTool,
                  engineInitialized: engineInitialized && projectReady,
                  activeLayerAcceptsInput: activeLayerAcceptsInput,
                  activeCompositionId: viewportState.activeCompositionId,
                  compositionSize: compositionSize,
                  metrics: metrics,
                ),
                postPointer: _postPointer,
              );
            },
            onPointerUp: (event) {
              if (_disposed) {
                return;
              }
              unawaited(
                _finishPointerStroke(
                  _inputSession.handlePointerUp(
                    event,
                    context: ViewportInputContext(
                      selectedTool: selectedTool,
                      engineInitialized: engineInitialized && projectReady,
                      activeLayerAcceptsInput: activeLayerAcceptsInput,
                      activeCompositionId: viewportState.activeCompositionId,
                      compositionSize: compositionSize,
                      metrics: metrics,
                    ),
                    postPointer: _postPointerAwaited,
                  ),
                  selectedTool,
                ),
              );
            },
            onPointerCancel: (event) {
              if (_disposed) {
                return;
              }
              unawaited(
                _finishPointerStroke(
                  _inputSession.handlePointerCancel(
                    event,
                    context: ViewportInputContext(
                      selectedTool: selectedTool,
                      engineInitialized: engineInitialized && projectReady,
                      activeLayerAcceptsInput: activeLayerAcceptsInput,
                      activeCompositionId: viewportState.activeCompositionId,
                      compositionSize: compositionSize,
                      metrics: metrics,
                    ),
                    postPointer: _postPointerAwaited,
                  ),
                  selectedTool,
                ),
              );
            },
            child: _ViewportCompositionDropTarget(
              enabled: projectReady,
              child: ColoredBox(
                color: colors.viewport,
                child: ClipRect(
                  child: Stack(
                    children: [
                      if (projectReady) ...[
                        Positioned(
                          left: metrics.canvasRect.left,
                          top: metrics.canvasRect.top,
                          width: metrics.canvasRect.width,
                          height: metrics.canvasRect.height,
                          child: textureId != -1
                              ? Texture(
                                  textureId: textureId,
                                  filterQuality: FilterQuality.none,
                                )
                              : const SizedBox.expand(),
                        ),
                        if (overlayTextureId != -1)
                          Positioned(
                            left: overlayMetrics.visibleRect.left,
                            top: overlayMetrics.visibleRect.top,
                            width: overlayMetrics.visibleRect.width,
                            height: overlayMetrics.visibleRect.height,
                            child: IgnorePointer(
                              child: Texture(
                                textureId: overlayTextureId,
                                filterQuality: FilterQuality.none,
                              ),
                            ),
                          ),
                      ] else
                        Positioned.fill(
                          child: ViewportEmptyProjectActions(
                            engineInitialized: engineInitialized,
                            busy: ref.watch(
                              projectStartupControllerProvider.select(
                                (state) => state.busy,
                              ),
                            ),
                            restoreCandidateLoading: ref.watch(
                              projectStartupControllerProvider.select(
                                (state) => state.restoreCandidateLoading,
                              ),
                            ),
                            lastProjectPath: ref.watch(
                              projectStartupControllerProvider.select(
                                (state) => state.lastProjectPath,
                              ),
                            ),
                          ),
                        ),
                    ],
                  ),
                ),
              ),
            ),
          );
        },
      ),
    );
  }
}

bool _activeLayerAcceptsInputForTimelineState(
  TimelinePanelState state,
  int activeCompositionId,
) {
  if (state.activeCompositionId != activeCompositionId ||
      state.activeLayerId == 0 ||
      state.activeFrameCommitInFlight) {
    return false;
  }
  for (final layer in state.layers) {
    if (layer.id != state.activeLayerId) {
      continue;
    }
    return layer.visible &&
        !layer.locked &&
        layer.kind == EngineLayerKind.raster &&
        layer.containsFrame(state.activeFrame);
  }
  return false;
}

EngineViewportCameraZoomMode _toEngineViewportZoomMode(
  ViewportZoomMode zoomMode,
) => switch (zoomMode) {
  ViewportZoomMode.fit => EngineViewportCameraZoomMode.fit,
  ViewportZoomMode.manual => EngineViewportCameraZoomMode.manual,
};

bool _viewportCameraStateEquals(
  EngineViewportCameraState left,
  EngineViewportCameraState right,
) {
  return left.viewportWidth == right.viewportWidth &&
      left.viewportHeight == right.viewportHeight &&
      left.compositionWidth == right.compositionWidth &&
      left.compositionHeight == right.compositionHeight &&
      left.zoomMode == right.zoomMode &&
      left.manualScale == right.manualScale &&
      left.panX == right.panX &&
      left.panY == right.panY &&
      left.devicePixelRatio == right.devicePixelRatio;
}

class _ViewportCompositionDropTarget extends ConsumerStatefulWidget {
  const _ViewportCompositionDropTarget({
    required this.enabled,
    required this.child,
  });

  final bool enabled;
  final Widget child;

  @override
  ConsumerState<_ViewportCompositionDropTarget> createState() =>
      _ViewportCompositionDropTargetState();
}

class _ViewportCompositionDropTargetState
    extends ConsumerState<_ViewportCompositionDropTarget> {
  bool _hovered = false;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return DragTarget<EngineCompositionSnapshot>(
      onWillAcceptWithDetails: (details) {
        final canDrop =
            widget.enabled &&
            ref
                .read(timelinePanelControllerProvider.notifier)
                .canCreateCompositionLayerFromMedia(details.data.id);
        if (canDrop && !_hovered) {
          setState(() => _hovered = true);
        }
        return canDrop;
      },
      onLeave: (_) {
        if (_hovered) {
          setState(() => _hovered = false);
        }
      },
      onAcceptWithDetails: (details) {
        if (_hovered) {
          setState(() => _hovered = false);
        }
        unawaited(
          ref
              .read(timelinePanelControllerProvider.notifier)
              .createCompositionLayerFromMedia(details.data.id),
        );
      },
      builder: (context, candidates, rejects) {
        return Stack(
          fit: StackFit.expand,
          children: [
            widget.child,
            if (_hovered)
              Positioned.fill(
                child: IgnorePointer(
                  child: DecoratedBox(
                    key: const ValueKey('viewport-composition-drop-indicator'),
                    decoration: BoxDecoration(
                      border: Border.all(
                        color: colors.primary.withValues(alpha: 0.88),
                        width: 2,
                      ),
                      color: colors.primary.withValues(alpha: 0.08),
                    ),
                  ),
                ),
              ),
          ],
        );
      },
    );
  }
}

class ViewportEmptyProjectActions extends ConsumerWidget {
  const ViewportEmptyProjectActions({
    required this.engineInitialized,
    required this.busy,
    required this.restoreCandidateLoading,
    required this.lastProjectPath,
    super.key,
  });

  final bool engineInitialized;
  final bool busy;
  final bool restoreCandidateLoading;
  final String? lastProjectPath;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    final commandEnabled = engineInitialized && !busy;
    final restoreEnabled = commandEnabled && !restoreCandidateLoading;
    final restorePath = lastProjectPath?.trim();
    final restoreAvailable = restorePath != null && restorePath.isNotEmpty;
    return ColoredBox(
      key: const ValueKey('viewport-empty-project-actions'),
      color: Color.lerp(colors.viewport, colors.primary, 0.08)!,
      child: Center(
        child: ConstrainedBox(
          constraints: const BoxConstraints(maxWidth: 660),
          child: Wrap(
            alignment: WrapAlignment.center,
            spacing: AppDims.panelPadLg,
            runSpacing: AppDims.panelPadLg,
            children: [
              if (restoreAvailable)
                _ViewportProjectActionTile(
                  key: const ValueKey('viewport-restore-last-project'),
                  icon: Icons.restore_page_outlined,
                  label: 'Restore Last Project',
                  subtitle: p.windows.basename(restorePath),
                  tooltip: restorePath,
                  enabled: restoreEnabled,
                  onPressed: () {
                    unawaited(
                      ref
                          .read(projectStartupControllerProvider.notifier)
                          .restoreLastProject(),
                    );
                  },
                ),
              _ViewportProjectActionTile(
                key: const ValueKey('viewport-open-project'),
                icon: Icons.folder_open,
                label: 'Open Project',
                enabled: commandEnabled,
                onPressed: () {
                  unawaited(
                    ref
                        .read(projectStartupControllerProvider.notifier)
                        .openProjectWithDialog(),
                  );
                },
              ),
              _ViewportProjectActionTile(
                key: const ValueKey('viewport-new-project'),
                icon: Icons.add_box_outlined,
                label: 'New Project',
                enabled: commandEnabled,
                onPressed: () {
                  ref
                      .read(projectStartupControllerProvider.notifier)
                      .openCreateWindow();
                },
              ),
              const _ViewportProjectActionTile(
                key: ValueKey('viewport-new-project-from-footage'),
                icon: Icons.movie_filter_outlined,
                label: 'New Project from footage',
                enabled: false,
                onPressed: null,
              ),
            ],
          ),
        ),
      ),
    );
  }
}

class _ViewportProjectActionTile extends StatelessWidget {
  const _ViewportProjectActionTile({
    required this.icon,
    required this.label,
    required this.enabled,
    required this.onPressed,
    this.subtitle,
    this.tooltip,
    super.key,
  });

  final IconData icon;
  final String label;
  final String? subtitle;
  final String? tooltip;
  final bool enabled;
  final VoidCallback? onPressed;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final background = enabled
        ? Color.lerp(
            colors.editorControlSurfaceRaised,
            colors.foreground,
            0.04,
          )!
        : colors.editorControlSurface.withValues(alpha: 0.44);
    final border = enabled
        ? colors.editorControlBorderStrong.withValues(alpha: 0.82)
        : colors.editorControlBorder.withValues(alpha: 0.38);
    final foreground = enabled
        ? colors.foreground
        : colors.mutedForeground.withValues(alpha: 0.62);
    final tile = GestureDetector(
      onTap: enabled ? onPressed : null,
      child: DecoratedBox(
        decoration: BoxDecoration(
          color: background,
          border: Border.all(color: border),
          borderRadius: BorderRadius.circular(AppDims.radius),
          boxShadow: enabled
              ? [
                  BoxShadow(
                    color: colors.background.withValues(alpha: 0.22),
                    blurRadius: 14,
                    offset: const Offset(0, 7),
                  ),
                ]
              : null,
        ),
        child: SizedBox(
          width: 172,
          height: 88,
          child: Column(
            mainAxisAlignment: MainAxisAlignment.center,
            spacing: AppDims.gapSm,
            children: [
              Icon(icon, size: 23, color: foreground),
              Padding(
                padding: const EdgeInsets.symmetric(horizontal: AppDims.gapMd),
                child: Column(
                  spacing: 2,
                  children: [
                    Text(
                      label,
                      textAlign: TextAlign.center,
                      style: TextStyle(color: foreground),
                    ).small(),
                    if (subtitle != null)
                      Text(
                        subtitle!,
                        maxLines: 1,
                        overflow: TextOverflow.ellipsis,
                        textAlign: TextAlign.center,
                        style: TextStyle(
                          color: foreground.withValues(alpha: 0.74),
                          fontSize: 11,
                        ),
                      ),
                  ],
                ),
              ),
            ],
          ),
        ),
      ),
    );
    final message = tooltip;
    if (message == null || message.isEmpty) {
      return tile;
    }
    return AppTooltip(message: message, child: tile);
  }
}
