import 'dart:async';
import 'dart:ui';

import 'package:animation_app/features/editor_shell/application/editor_hotkey_controller.dart';
import 'package:animation_app/features/editor_shell/application/editor_history_controller.dart';
import 'package:animation_app/features/editor_shell/application/editor_preferences_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_history_models.dart';
import 'package:animation_app/features/editor_shell/application/project_startup_controller.dart';
import 'package:animation_app/features/right_panel/application/media_panel_controller.dart';
import 'package:animation_app/features/right_panel/presentation/right_media_panel.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/toolbar/application/toolbar_controller.dart';
import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:animation_app/features/viewport/application/viewport_input_session.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/features/viewport/domain/viewport_output_size.dart';
import 'package:animation_app/features/viewport/domain/viewport_panel_state.dart';
import 'package:animation_app/features/viewport/domain/viewport_transform_tool.dart';
import 'package:animation_app/features/viewport/presentation/viewport_transform_controls.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_transform_scope.dart';
import 'package:animation_app/shared/engine/engine_input.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/engine/engine_viewport_debug_state.dart';
import 'package:animation_app/shared/engine/engine_viewport_sampling_mode.dart';
import 'package:animation_app/shared/engine/viewport_debug_config.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/app_tooltip.dart';
import 'package:animation_app/shared/ui/editor_switch.dart';
import 'package:flutter/gestures.dart';
import 'package:flutter/services.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:path/path.dart' as p;
import 'package:shadcn_flutter/shadcn_flutter.dart';

const double _viewportControlBarHeight = 30;

class ViewportPanel extends ConsumerStatefulWidget {
  const ViewportPanel({super.key});

  @override
  ConsumerState<ViewportPanel> createState() => _ViewportPanelState();
}

class _ViewportPanelState extends ConsumerState<ViewportPanel> {
  @override
  Widget build(BuildContext context) {
    return _ViewportEngineHost(
      builder: (context, hostFrame) {
        final colors = ColorScheme.of(context);
        final detachedViewport =
            hostFrame.viewportDebugMode &&
            hostFrame.viewportDebugState.detachedActive;
        return Column(
          children: [
            Expanded(
              child: Stack(
                fit: StackFit.expand,
                children: [
                  if (detachedViewport)
                    ColoredBox(
                      color: colors.viewport,
                      child: _DetachedViewportPlaceholder(
                        engineInitialized: hostFrame.engineInitialized,
                        projectReady: hostFrame.projectReady,
                        debugState: hostFrame.viewportDebugState,
                      ),
                    )
                  else
                    _ViewportInputSurface(
                      viewportLogicalSize: hostFrame.viewportLogicalSize,
                      outputPixelSize: hostFrame.outputPixelSize,
                      child: _ViewportCompositionDropTarget(
                        enabled: hostFrame.projectReady,
                        child: ColoredBox(
                          color: colors.viewport,
                          child: ClipRect(
                            child: Stack(
                              children: [
                                if (hostFrame.projectReady)
                                  Positioned.fill(
                                    child: hostFrame.textureId != -1
                                        ? Texture(
                                            textureId: hostFrame.textureId,
                                            filterQuality: FilterQuality.none,
                                          )
                                        : const SizedBox.expand(),
                                  )
                                else
                                  Positioned.fill(
                                    child: _ViewportEmptyProjectSurface(
                                      engineInitialized:
                                          hostFrame.engineInitialized,
                                    ),
                                  ),
                              ],
                            ),
                          ),
                        ),
                      ),
                    ),
                  if (!detachedViewport) const ViewportTransformControlsHost(),
                ],
              ),
            ),
            const _ViewportControlBar(),
          ],
        );
      },
    );
  }
}

class _ViewportControlBar extends StatelessWidget {
  const _ViewportControlBar();

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Container(
      key: const ValueKey('viewport-control-bar'),
      height: _viewportControlBarHeight,
      decoration: BoxDecoration(
        color: colors.bottomBar,
        border: Border(top: BorderSide(color: colors.editorControlBorder)),
      ),
      padding: const EdgeInsets.symmetric(horizontal: 8),
      child: const Row(
        children: [
          _ViewportSamplingSelect(),
          SizedBox(width: 12),
          _ViewportFrameDropToggle(),
          Spacer(),
        ],
      ),
    );
  }
}

class _ViewportFrameDropToggle extends ConsumerWidget {
  const _ViewportFrameDropToggle();

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final allowFrameDropping = ref.watch(
      editorPreferencesValueProvider.select(
        (preferences) => preferences.allowPreviewFrameDropping,
      ),
    );
    final colors = ColorScheme.of(context);
    return AppTooltip(
      message: allowFrameDropping
          ? 'Frame dropping is enabled for responsive preview playback and scrubbing.'
          : 'Frame dropping is disabled; preview frames render in order and may fall behind.',
      child: Row(
        mainAxisSize: MainAxisSize.min,
        children: [
          Text(
            'Drop Frames',
            style: TextStyle(
              color: colors.mutedForeground,
              fontSize: 11,
              height: 1,
              fontWeight: FontWeight.w700,
            ),
          ),
          const SizedBox(width: 6),
          EditorSwitch(
            key: const ValueKey('viewport-preview-frame-drop-toggle'),
            value: allowFrameDropping,
            onChanged: (next) {
              unawaited(
                ref
                    .read(editorPreferencesControllerProvider.notifier)
                    .setPreviewFrameDroppingAllowed(next),
              );
            },
          ),
        ],
      ),
    );
  }
}

class _ViewportSamplingSelect extends ConsumerWidget {
  const _ViewportSamplingSelect();

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final mode = ref.watch(
      viewportPanelControllerProvider.select((state) => state.samplingMode),
    );
    final colors = ColorScheme.of(context);
    return Row(
      mainAxisSize: MainAxisSize.min,
      children: [
        Text(
          'Sampling',
          style: TextStyle(
            color: colors.mutedForeground,
            fontSize: 11,
            height: 1,
            fontWeight: FontWeight.w700,
          ),
        ),
        const SizedBox(width: 6),
        SizedBox(
          width: 116,
          child: Select<EngineViewportSamplingMode>(
            key: const ValueKey('viewport-sampling-select'),
            value: mode,
            itemBuilder: (context, item) =>
                Text(_viewportSamplingModeLabel(item)),
            onChanged: (next) {
              if (next != null) {
                ref
                    .read(viewportPanelControllerProvider.notifier)
                    .setSamplingMode(next);
              }
            },
            popup: SelectPopup(
              items: SelectItemList(
                children: [
                  for (final item in EngineViewportSamplingMode.values)
                    SelectItemButton(
                      value: item,
                      child: Text(_viewportSamplingModeLabel(item)),
                    ),
                ],
              ),
            ).call,
          ),
        ),
      ],
    );
  }
}

String _viewportSamplingModeLabel(EngineViewportSamplingMode mode) {
  return switch (mode) {
    EngineViewportSamplingMode.pixelated => 'Pixelated',
    EngineViewportSamplingMode.filtered => 'Filtered',
  };
}

typedef _ViewportEngineHostBuilder =
    Widget Function(BuildContext context, _ViewportHostFrame frame);

class _ViewportHostFrame {
  const _ViewportHostFrame({
    required this.viewportLogicalSize,
    required this.outputPixelSize,
    required this.engineInitialized,
    required this.projectReady,
    required this.textureId,
    required this.viewportDebugMode,
    required this.viewportDebugState,
  });

  final Size viewportLogicalSize;
  final ViewportOutputSize outputPixelSize;
  final bool engineInitialized;
  final bool projectReady;
  final int textureId;
  final bool viewportDebugMode;
  final EngineViewportDebugState viewportDebugState;
}

class _ViewportEngineHost extends ConsumerStatefulWidget {
  const _ViewportEngineHost({required this.builder});

  final _ViewportEngineHostBuilder builder;

  @override
  ConsumerState<_ViewportEngineHost> createState() =>
      _ViewportEngineHostState();
}

class _ViewportEngineHostState extends ConsumerState<_ViewportEngineHost> {
  late final EngineService _engine;
  late final ViewportPanelController _viewportController;
  int? _lastOutputWidth;
  int? _lastOutputHeight;
  int? _pendingOutputWidth;
  int? _pendingOutputHeight;
  bool _outputResizeInFlight = false;
  bool _restoreCandidateRequested = false;
  bool _overlaySyncEngineInitialized = false;

  @override
  void initState() {
    super.initState();
    _engine = ref.read(engineServiceProvider.notifier);
    _viewportController = ref.read(viewportPanelControllerProvider.notifier);
  }

  Future<void> _ensureEngineInitialized(int width, int height) async {
    if (width <= 0 || height <= 0) {
      return;
    }
    if (ref.read(engineServiceProvider).initialized) {
      return;
    }
    try {
      await _engine.init(width, height);
    } catch (_) {
      // Next frame retries; native resize/init errors are platform-visible.
    }
  }

  Future<void> _ensureViewportOutputSize(int width, int height) async {
    if (width <= 0 || height <= 0) {
      return;
    }
    _pendingOutputWidth = width;
    _pendingOutputHeight = height;
    if (_outputResizeInFlight) {
      return;
    }

    _outputResizeInFlight = true;
    try {
      while (mounted) {
        final nextWidth = _pendingOutputWidth;
        final nextHeight = _pendingOutputHeight;
        if (nextWidth == null || nextHeight == null) {
          break;
        }
        _pendingOutputWidth = null;
        _pendingOutputHeight = null;

        if (_lastOutputWidth == nextWidth && _lastOutputHeight == nextHeight) {
          continue;
        }

        try {
          await _engine.resizeOutput(nextWidth, nextHeight);
          _lastOutputWidth = nextWidth;
          _lastOutputHeight = nextHeight;
        } catch (_) {
          _lastOutputWidth = null;
          _lastOutputHeight = null;
          if (_pendingOutputWidth == null || _pendingOutputHeight == null) {
            break;
          }
        }
      }
    } finally {
      _outputResizeInFlight = false;
    }
  }

  @override
  Widget build(BuildContext context) {
    final textureId = ref.watch(
      engineServiceProvider.select((engineState) => engineState.textureId),
    );
    final engineInitialized = ref.watch(
      engineServiceProvider.select((engineState) => engineState.initialized),
    );
    final projectReady = ref.watch(
      engineServiceProvider.select((engineState) => engineState.projectReady),
    );
    final viewportDebugState = ref.watch(
      engineServiceProvider.select(
        (engineState) => engineState.viewportDebugState,
      ),
    );
    final viewportDebugMode = ref.watch(viewportDebugModeProvider);
    final selectedTool = ref.watch(
      toolbarControllerProvider.select((state) => state.selectedTool),
    );
    final activeCompositionId = ref.watch(
      viewportPanelControllerProvider.select(
        (state) => state.activeCompositionId,
      ),
    );
    final cursorTransformState = ref.watch(
      viewportPanelControllerProvider.select(
        (state) => (
          active: state.cursorTransformActive,
          hoverPreview: state.cursorHoverPreview,
        ),
      ),
    );
    final cursorTransformActive = cursorTransformState.active;
    final cursorHoverPreview = cursorTransformState.hoverPreview;
    final transformToolState = ref.watch(
      viewportPanelControllerProvider.select((state) => state.transformTool),
    );
    final activeLayerId = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.activeCompositionId == activeCompositionId
            ? state.activeLayerId
            : 0,
      ),
    );
    final activeLayerAcceptsInput = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => _activeLayerAcceptsInputForTimelineState(
          state,
          activeCompositionId,
        ),
      ),
    );
    final activeLayerAcceptsTransform = ref.watch(
      timelinePanelControllerProvider.select(
        (state) =>
            timelineActiveLayerAcceptsTransform(state, activeCompositionId),
      ),
    );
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

    return LayoutBuilder(
      builder: (context, constraints) {
        final viewportHeight =
            (constraints.maxHeight - _viewportControlBarHeight)
                .clamp(0.0, double.infinity)
                .toDouble();
        final viewportSize = Size(constraints.maxWidth, viewportHeight);
        final devicePixelRatio = View.of(context).devicePixelRatio;
        final outputSize = computeViewportOutputSize(
          viewportSize: viewportSize,
          devicePixelRatio: devicePixelRatio,
        );
        _viewportController.rememberViewportMetrics(
          viewportSize: viewportSize,
          outputSize: outputSize,
          devicePixelRatio: devicePixelRatio,
        );
        WidgetsBinding.instance.addPostFrameCallback((_) {
          if (!mounted) return;
          final forceOverlaySync =
              engineInitialized && !_overlaySyncEngineInitialized;
          _overlaySyncEngineInitialized = engineInitialized;
          unawaited(
            _ensureEngineInitialized(outputSize.width, outputSize.height),
          );
          if (engineInitialized) {
            final cursorHoverOverlay =
                selectedTool == ToolId.cursor &&
                !cursorTransformActive &&
                cursorHoverPreview != null;
            final cursorActiveOverlay =
                selectedTool == ToolId.cursor &&
                cursorTransformActive &&
                activeLayerAcceptsTransform;
            final overlayEnabled =
                projectReady &&
                (selectedTool == ToolId.transform ||
                    cursorActiveOverlay ||
                    cursorHoverOverlay);
            final overlayLayerId = cursorHoverOverlay
                ? cursorHoverPreview.layerId
                : activeLayerId;
            final overlayTransformTool = cursorHoverOverlay
                ? transformToolState.copyWith(target: cursorHoverPreview.target)
                : transformToolState;
            unawaited(
              _viewportController.syncTransformOverlaySettings(
                enabled: overlayEnabled,
                activeLayerId: projectReady ? overlayLayerId : 0,
                transformTool: overlayTransformTool,
                force: forceOverlaySync,
              ),
            );
            unawaited(
              _engine.setViewportInteractionState(
                EngineViewportInteractionState(
                  selectedTool: selectedTool.name,
                  activeCompositionId: projectReady ? activeCompositionId : 0,
                  activeLayerId: projectReady ? activeLayerId : 0,
                  activeLayerAcceptsInput:
                      projectReady && activeLayerAcceptsInput,
                  brushToolActive: isEngineBrushTool(selectedTool),
                  transformToolActive:
                      selectedTool == ToolId.transform || cursorActiveOverlay,
                ),
              ),
            );
            if (viewportDebugMode) {
              unawaited(_engine.refreshViewportDebugState());
            }
          }
          if (projectReady) {
            if (!viewportDebugMode) {
              unawaited(
                _ensureViewportOutputSize(outputSize.width, outputSize.height),
              );
            }
            unawaited(_viewportController.syncViewportCameraContext());
          }
        });
        return widget.builder(
          context,
          _ViewportHostFrame(
            viewportLogicalSize: viewportSize,
            outputPixelSize: outputSize,
            engineInitialized: engineInitialized,
            projectReady: projectReady,
            textureId: textureId,
            viewportDebugMode: viewportDebugMode,
            viewportDebugState: viewportDebugState,
          ),
        );
      },
    );
  }
}

class _ViewportInputSurface extends ConsumerStatefulWidget {
  const _ViewportInputSurface({
    required this.viewportLogicalSize,
    required this.outputPixelSize,
    required this.child,
  });

  final Size viewportLogicalSize;
  final ViewportOutputSize outputPixelSize;
  final Widget child;

  @override
  ConsumerState<_ViewportInputSurface> createState() =>
      _ViewportInputSurfaceState();
}

class _ViewportInputSurfaceState extends ConsumerState<_ViewportInputSurface>
    with WidgetsBindingObserver {
  final FocusNode _focusNode = FocusNode(debugLabel: 'viewport_panel_focus');
  final ViewportInputSession _inputSession = ViewportInputSession();
  late final EngineService _engine;
  late final ViewportPanelController _viewportController;
  bool _disposed = false;
  bool _engineReadyForInput = false;
  bool _activeLayerAcceptsInput = false;
  int _activeCompositionId = 0;
  TimelineLayerProperties? _transformDragBeforeLayerProperties;
  TimelineCelTransform? _transformDragBeforeCelTransform;
  TimelineTransformTarget _transformDragTarget = TimelineTransformTarget.layer;
  int _transformDragCompositionId = 0;
  int _transformDragLayerId = 0;
  int _transformDragDrawingId = 0;
  int? _pendingCursorPickPointer;
  int _cursorHoverRequestId = 0;

  @override
  void initState() {
    super.initState();
    WidgetsBinding.instance.addObserver(this);
    _engine = ref.read(engineServiceProvider.notifier);
    _viewportController = ref.read(viewportPanelControllerProvider.notifier);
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
    _clearTransformDragBaseline();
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
        ToolId.liquify => 'Liquify stroke',
        _ => 'Brush stroke',
      };

  void _captureTransformDragBaseline({
    required ToolId selectedTool,
    required int activeCompositionId,
  }) {
    if (!_isTransformGestureTool(selectedTool)) {
      return;
    }
    if (_transformDragBeforeLayerProperties != null ||
        _transformDragBeforeCelTransform != null) {
      return;
    }
    final timelineState = ref.read(timelinePanelControllerProvider);
    if (timelineState.activeCompositionId != activeCompositionId) {
      return;
    }
    if (timelineState.activeLayerId <= 0) {
      return;
    }
    final activeLayers = timelineState.layers.where(
      (layer) =>
          layer.id == timelineState.activeLayerId &&
          layer.visible &&
          !layer.locked,
    );
    if (activeLayers.isEmpty) {
      return;
    }
    final layer = activeLayers.first;
    _transformDragTarget = timelineState.transformTarget;
    if (_transformDragTarget == TimelineTransformTarget.cel) {
      final before = timelineState.activeCelTransform;
      final drawingId = timelineState.activeCelDrawingId;
      if (before == null || drawingId <= 0) {
        return;
      }
      _transformDragBeforeCelTransform = before;
      _transformDragDrawingId = drawingId;
    } else {
      _transformDragBeforeLayerProperties = TimelineLayerProperties(
        anchorX: layer.anchorX,
        anchorY: layer.anchorY,
        positionX: layer.positionX,
        positionY: layer.positionY,
        scaleX: layer.scaleX,
        scaleY: layer.scaleY,
        rotationDegrees: layer.rotationDegrees,
        opacity: layer.opacity,
      );
      _transformDragDrawingId = 0;
    }
    _transformDragCompositionId = layer.compositionId;
    _transformDragLayerId = layer.id;
  }

  void _clearTransformDragBaseline() {
    _transformDragBeforeLayerProperties = null;
    _transformDragBeforeCelTransform = null;
    _transformDragTarget = TimelineTransformTarget.layer;
    _transformDragCompositionId = 0;
    _transformDragLayerId = 0;
    _transformDragDrawingId = 0;
  }

  Future<void> _recordCommittedTransformDragIfAny() async {
    final target = _transformDragTarget;
    final compositionId = _transformDragCompositionId;
    final layerId = _transformDragLayerId;
    final drawingId = _transformDragDrawingId;
    final beforeLayer = _transformDragBeforeLayerProperties;
    final beforeCel = _transformDragBeforeCelTransform;
    if ((target == TimelineTransformTarget.layer && beforeLayer == null) ||
        (target == TimelineTransformTarget.cel && beforeCel == null) ||
        compositionId <= 0 ||
        layerId <= 0 ||
        _disposed) {
      return;
    }
    await ref
        .read(timelinePanelControllerProvider.notifier)
        .refreshActiveCompositionLayers();
    if (_disposed) {
      return;
    }
    if (target == TimelineTransformTarget.cel) {
      if (drawingId <= 0) {
        return;
      }
      await ref
          .read(timelinePanelControllerProvider.notifier)
          .commitExternalCelTransform(
            compositionId: compositionId,
            layerId: layerId,
            drawingId: drawingId,
            beforeTransform: beforeCel!,
          );
      return;
    }
    await ref
        .read(timelinePanelControllerProvider.notifier)
        .commitExternalLayerTransform(
          compositionId: compositionId,
          layerId: layerId,
          beforeProperties: beforeLayer!,
        );
  }

  Future<void> _finishPointerStroke(
    Future<bool> terminalPointer,
    ToolId selectedTool,
    bool terminalWasCancel,
  ) async {
    try {
      final postedTerminalPointer = await terminalPointer;
      if (!postedTerminalPointer) {
        return;
      }
      if (isEngineBrushTool(selectedTool)) {
        await _recordCommittedBrushStroke(selectedTool);
      } else if (_isTransformGestureTool(selectedTool) && !terminalWasCancel) {
        await _recordCommittedTransformDragIfAny();
      }
    } catch (error, stackTrace) {
      FlutterError.reportError(
        FlutterErrorDetails(
          exception: error,
          stack: stackTrace,
          library: 'viewport',
          context: ErrorDescription('while committing a brush stroke'),
        ),
      );
    } finally {
      _clearTransformDragBaseline();
    }
  }

  @override
  Widget build(BuildContext context) {
    final selectedTool = ref.watch(
      toolbarControllerProvider.select((state) => state.selectedTool),
    );
    final engineInitialized = ref.watch(
      engineServiceProvider.select((engineState) => engineState.initialized),
    );
    final projectReady = ref.watch(
      engineServiceProvider.select((engineState) => engineState.projectReady),
    );
    final historyBusy = ref.watch(
      editorHistoryControllerProvider.select((state) => state.busy),
    );
    final activeCompositionId = ref.watch(
      viewportPanelControllerProvider.select(
        (state) => state.activeCompositionId,
      ),
    );
    final cursorTransformState = ref.watch(
      viewportPanelControllerProvider.select(
        (state) => (
          active: state.cursorTransformActive,
          hoverPreview: state.cursorHoverPreview,
        ),
      ),
    );
    final cursorTransformActive = cursorTransformState.active;
    final cursorHoverPreview = cursorTransformState.hoverPreview;
    final timelineBrushInputEnabled = ref.watch(
      timelinePanelControllerProvider.select(
        (state) =>
            timelineActiveLayerAcceptsBrushInput(state, activeCompositionId),
      ),
    );
    final activeLayerAcceptsInput = timelineBrushInputEnabled && !historyBusy;
    _engineReadyForInput = engineInitialized && projectReady;
    _activeLayerAcceptsInput = activeLayerAcceptsInput;
    _activeCompositionId = activeCompositionId;

    ref.listen(
      toolbarControllerProvider.select((state) => state.selectedTool),
      (previous, next) {
        _inputSession.handleToolSelectionChange(
          previous: previous,
          next: next,
          engineInitialized: _engineReadyForInput,
          postPointer: _postPointer,
        );
        if (next == ToolId.cursor || previous == ToolId.cursor) {
          _viewportController.clearCursorTransformSession();
        }
        if (_isTransformGestureTool(previous) &&
            !_isTransformGestureTool(next)) {
          _clearTransformDragBaseline();
        }
      },
    );
    ref.listen(
      timelinePanelControllerProvider.select(
        (state) => _activeLayerAcceptsInputForTimelineState(
          state,
          activeCompositionId,
        ),
      ),
      (previous, next) {
        _inputSession.handleInputTargetChange(
          activeCompositionId: _activeCompositionId,
          activeLayerAcceptsInput: next,
          engineInitialized: _engineReadyForInput,
          postPointer: _postPointer,
        );
        if (!next) {
          _viewportController.setCursorTransformActive(false);
          _clearTransformDragBaseline();
        }
      },
    );
    ref.listen(
      timelinePanelControllerProvider.select((state) {
        return state.activeCompositionId == activeCompositionId
            ? state.activeLayerId
            : 0;
      }),
      (previous, next) {
        if (next <= 0) {
          _viewportController.clearCursorTransformSession();
          _clearTransformDragBaseline();
        }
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
        if (previous != next) {
          _viewportController.clearCursorTransformSession();
          _clearTransformDragBaseline();
        }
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
      child: MouseRegion(
        key: const ValueKey('viewport-mouse-region'),
        cursor: _viewportCursor(
          selectedTool: selectedTool,
          engineReady: _engineReadyForInput,
          activeLayerAcceptsInput: activeLayerAcceptsInput,
          cursorTransformActive: cursorTransformActive,
          cursorHoverPreviewVisible: cursorHoverPreview != null,
        ),
        onExit: (_) {
          if (selectedTool == ToolId.cursor && !cursorTransformActive) {
            _viewportController.setCursorHoverPreview(null);
          }
        },
        child: Listener(
          key: ValueKey('viewport-input-listener-$activeCompositionId'),
          behavior: HitTestBehavior.opaque,
          onPointerSignal: (event) {
            if (_disposed || event is! PointerScrollEvent) {
              return;
            }
            GestureBinding.instance.pointerSignalResolver.register(event, (
              signalEvent,
            ) {
              if (_disposed ||
                  signalEvent is! PointerScrollEvent ||
                  !_inputSession.shouldHandleScrollZoom(signalEvent)) {
                return;
              }
              final zoomFactor = _viewportController.zoomFactorFromScrollDelta(
                signalEvent.scrollDelta.dy,
              );
              _viewportController.zoomAt(
                anchorLogical: signalEvent.localPosition,
                zoomFactor: zoomFactor,
              );
            });
          },
          onPointerDown: (event) {
            if (_disposed) {
              return;
            }
            _focusNode.requestFocus();
            if (selectedTool == ToolId.cursor) {
              if (_inputSession.shouldStartPan(event)) {
                _inputSession.handlePointerDown(
                  event,
                  context: _buildInputContext(
                    selectedTool: selectedTool,
                    activeCompositionId: activeCompositionId,
                    activeLayerAcceptsInput: activeLayerAcceptsInput,
                    cursorTransformActive: cursorTransformActive,
                  ),
                  postPointer: _postPointer,
                );
                return;
              }
              unawaited(
                _handleCursorTransformPointerDown(
                  event,
                  activeCompositionId: activeCompositionId,
                  activeLayerAcceptsInput: activeLayerAcceptsInput,
                ),
              );
              return;
            }
            _captureTransformDragBaseline(
              selectedTool: selectedTool,
              activeCompositionId: activeCompositionId,
            );
            _inputSession.handlePointerDown(
              event,
              context: _buildInputContext(
                selectedTool: selectedTool,
                activeCompositionId: activeCompositionId,
                activeLayerAcceptsInput: activeLayerAcceptsInput,
                cursorTransformActive: cursorTransformActive,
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
              context: _buildInputContext(
                selectedTool: selectedTool,
                activeCompositionId: activeCompositionId,
                activeLayerAcceptsInput: activeLayerAcceptsInput,
                cursorTransformActive: cursorTransformActive,
              ),
              panBy: (delta) => _viewportController.panBy(delta: delta),
              postPointer: _postPointer,
            );
          },
          onPointerHover: (event) {
            if (_disposed) {
              return;
            }
            if (selectedTool == ToolId.cursor) {
              if (cursorTransformActive) {
                _inputSession.handlePointerHover(
                  event,
                  context: _buildInputContext(
                    selectedTool: selectedTool,
                    activeCompositionId: activeCompositionId,
                    activeLayerAcceptsInput: activeLayerAcceptsInput,
                    cursorTransformActive: cursorTransformActive,
                  ),
                  postPointer: _postPointer,
                );
              } else {
                unawaited(_updateCursorHoverPreview(event.localPosition));
              }
              return;
            }
            _inputSession.handlePointerHover(
              event,
              context: _buildInputContext(
                selectedTool: selectedTool,
                activeCompositionId: activeCompositionId,
                activeLayerAcceptsInput: activeLayerAcceptsInput,
                cursorTransformActive: cursorTransformActive,
              ),
              postPointer: _postPointer,
            );
          },
          onPointerUp: (event) {
            if (_disposed) {
              return;
            }
            if (_pendingCursorPickPointer == event.pointer) {
              _pendingCursorPickPointer = null;
            }
            unawaited(
              _finishPointerStroke(
                _inputSession.handlePointerUp(
                  event,
                  context: _buildInputContext(
                    selectedTool: selectedTool,
                    activeCompositionId: activeCompositionId,
                    activeLayerAcceptsInput: activeLayerAcceptsInput,
                    cursorTransformActive: cursorTransformActive,
                  ),
                  postPointer: _postPointerAwaited,
                ),
                selectedTool,
                false,
              ),
            );
          },
          onPointerCancel: (event) {
            if (_disposed) {
              return;
            }
            if (_pendingCursorPickPointer == event.pointer) {
              _pendingCursorPickPointer = null;
            }
            unawaited(
              _finishPointerStroke(
                _inputSession.handlePointerCancel(
                  event,
                  context: _buildInputContext(
                    selectedTool: selectedTool,
                    activeCompositionId: activeCompositionId,
                    activeLayerAcceptsInput: activeLayerAcceptsInput,
                    cursorTransformActive: cursorTransformActive,
                  ),
                  postPointer: _postPointerAwaited,
                ),
                selectedTool,
                true,
              ),
            );
          },
          child: widget.child,
        ),
      ),
    );
  }

  ViewportInputContext _buildInputContext({
    required ToolId selectedTool,
    required int activeCompositionId,
    required bool activeLayerAcceptsInput,
    required bool cursorTransformActive,
  }) {
    return ViewportInputContext(
      selectedTool: selectedTool,
      engineInitialized: _engineReadyForInput,
      activeLayerAcceptsInput: activeLayerAcceptsInput,
      activeCompositionId: activeCompositionId,
      viewportLogicalSize: widget.viewportLogicalSize,
      outputPixelSize: widget.outputPixelSize,
      transformGestureEnabled:
          selectedTool == ToolId.transform ||
          (selectedTool == ToolId.cursor && cursorTransformActive),
    );
  }

  Future<void> _updateCursorHoverPreview(Offset localPosition) async {
    if (ref.read(viewportPanelControllerProvider).cursorTransformActive) {
      return;
    }
    if (!_engineReadyForInput) {
      _viewportController.setCursorHoverPreview(null);
      return;
    }
    final outputPoint = logicalViewportToOutputPixel(
      viewportLogicalPoint: localPosition,
      viewportLogicalSize: widget.viewportLogicalSize,
      outputPixelSize: widget.outputPixelSize,
      requireInsideViewport: true,
      clampToOutputBounds: false,
    );
    if (outputPoint == null) {
      _viewportController.setCursorHoverPreview(null);
      return;
    }

    final requestId = ++_cursorHoverRequestId;
    final pick = await _engine.pickViewportTransformTarget(
      coordinateSpace: EnginePointerCoordinateSpace.engineOutputPixels,
      x: outputPoint.dx,
      y: outputPoint.dy,
    );
    if (_disposed || requestId != _cursorHoverRequestId) {
      return;
    }
    if (pick == null) {
      _viewportController.setCursorHoverPreview(null);
      return;
    }
    _viewportController.setCursorHoverPreview(
      ViewportCursorTransformPreview(
        layerId: pick.layerId,
        target: pick.scope == EngineViewportTransformPickScope.artwork
            ? ViewportTransformTarget.cel
            : ViewportTransformTarget.layer,
      ),
    );
  }

  Future<void> _handleCursorTransformPointerDown(
    PointerDownEvent event, {
    required int activeCompositionId,
    required bool activeLayerAcceptsInput,
  }) async {
    if (!_engineReadyForInput ||
        _pendingCursorPickPointer != null ||
        (event.buttons & kPrimaryButton) == 0) {
      return;
    }
    _cursorHoverRequestId++;
    final outputPoint = logicalViewportToOutputPixel(
      viewportLogicalPoint: event.localPosition,
      viewportLogicalSize: widget.viewportLogicalSize,
      outputPixelSize: widget.outputPixelSize,
      requireInsideViewport: true,
      clampToOutputBounds: false,
    );
    if (outputPoint == null) {
      return;
    }

    _pendingCursorPickPointer = event.pointer;
    try {
      final pick = await _engine.pickViewportTransformTarget(
        coordinateSpace: EnginePointerCoordinateSpace.engineOutputPixels,
        x: outputPoint.dx,
        y: outputPoint.dy,
      );
      if (_disposed || _pendingCursorPickPointer != event.pointer) {
        return;
      }
      if (pick == null) {
        _viewportController.setCursorHoverPreview(null);
        return;
      }

      final timelineController = ref.read(
        timelinePanelControllerProvider.notifier,
      );
      final timelineState = ref.read(timelinePanelControllerProvider);
      EngineLayerSnapshot? pickedLayer;
      for (final layer in timelineState.layers) {
        if (layer.id == pick.layerId) {
          pickedLayer = layer;
          break;
        }
      }
      if (pickedLayer == null) {
        return;
      }

      if (timelineState.activeLayerId != pick.layerId) {
        await timelineController.selectLayer(pickedLayer);
        if (_disposed || _pendingCursorPickPointer != event.pointer) {
          return;
        }
      }

      _viewportController.setCursorTransformActive(true);
      _viewportController.setCursorHoverPreview(null);
      await timelineController.setTransformTarget(
        pick.scope == EngineViewportTransformPickScope.artwork
            ? TimelineTransformTarget.cel
            : TimelineTransformTarget.layer,
      );
      if (_disposed || _pendingCursorPickPointer != event.pointer) {
        return;
      }

      final transformTool = ref
          .read(viewportPanelControllerProvider)
          .transformTool;
      await _viewportController.syncTransformOverlaySettings(
        enabled: true,
        activeLayerId: pick.layerId,
        transformTool: transformTool,
        force: true,
      );
      if (_disposed || _pendingCursorPickPointer != event.pointer) {
        return;
      }

      _captureTransformDragBaseline(
        selectedTool: ToolId.cursor,
        activeCompositionId: activeCompositionId,
      );
      _inputSession.handlePointerDown(
        event,
        context: _buildInputContext(
          selectedTool: ToolId.cursor,
          activeCompositionId: activeCompositionId,
          activeLayerAcceptsInput: activeLayerAcceptsInput,
          cursorTransformActive: true,
        ),
        postPointer: _postPointer,
      );
    } finally {
      if (_pendingCursorPickPointer == event.pointer) {
        _pendingCursorPickPointer = null;
      }
    }
  }
}

class _DetachedViewportPlaceholder extends StatelessWidget {
  const _DetachedViewportPlaceholder({
    required this.engineInitialized,
    required this.projectReady,
    required this.debugState,
  });

  final bool engineInitialized;
  final bool projectReady;
  final EngineViewportDebugState debugState;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final status = switch ((
      engineInitialized,
      projectReady,
      debugState.focused,
    )) {
      (false, _, _) => 'Initializing detached native viewport',
      (true, false, _) => 'Detached native viewport ready',
      (true, true, true) => 'Detached native viewport focused',
      (true, true, false) => 'Detached native viewport active',
    };
    final sizeLabel = debugState.hasSize
        ? '${debugState.width} x ${debugState.height}'
        : 'Waiting for native window size';
    return Center(
      child: ConstrainedBox(
        constraints: const BoxConstraints(maxWidth: 440),
        child: DecoratedBox(
          decoration: BoxDecoration(
            color: colors.editorControlSurfaceRaised.withValues(alpha: 0.9),
            border: Border.all(color: colors.editorControlBorderStrong),
            borderRadius: BorderRadius.circular(AppDims.radius),
          ),
          child: Padding(
            padding: const EdgeInsets.all(AppDims.panelPadLg),
            child: Column(
              key: const ValueKey('detached-viewport-placeholder'),
              mainAxisSize: MainAxisSize.min,
              children: [
                Text(
                  'Viewport detached to native debug window',
                  textAlign: TextAlign.center,
                  style: TextStyle(
                    color: colors.foreground,
                    fontSize: 14,
                    fontWeight: FontWeight.w700,
                  ),
                ),
                const SizedBox(height: AppDims.gapMd),
                Text(
                  status,
                  textAlign: TextAlign.center,
                  style: TextStyle(color: colors.mutedForeground),
                ),
                const SizedBox(height: AppDims.gapSm),
                Text(
                  sizeLabel,
                  textAlign: TextAlign.center,
                  style: TextStyle(
                    color: colors.foreground,
                    fontFeatures: const [FontFeature.tabularFigures()],
                  ),
                ),
              ],
            ),
          ),
        ),
      ),
    );
  }
}

MouseCursor _viewportCursor({
  required ToolId selectedTool,
  required bool engineReady,
  required bool activeLayerAcceptsInput,
  required bool cursorTransformActive,
  required bool cursorHoverPreviewVisible,
}) {
  if (!engineReady) {
    return SystemMouseCursors.basic;
  }
  if (selectedTool == ToolId.transform) {
    return SystemMouseCursors.move;
  }
  if (selectedTool == ToolId.cursor) {
    return cursorTransformActive || cursorHoverPreviewVisible
        ? SystemMouseCursors.move
        : SystemMouseCursors.basic;
  }
  if (isEngineBrushTool(selectedTool)) {
    return activeLayerAcceptsInput
        ? SystemMouseCursors.precise
        : SystemMouseCursors.basic;
  }
  return SystemMouseCursors.basic;
}

bool _isTransformGestureTool(ToolId? tool) {
  return tool == ToolId.transform || tool == ToolId.cursor;
}

class _ViewportEmptyProjectSurface extends ConsumerWidget {
  const _ViewportEmptyProjectSurface({required this.engineInitialized});

  final bool engineInitialized;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    return ViewportEmptyProjectActions(
      engineInitialized: engineInitialized,
      busy: ref.watch(
        projectStartupControllerProvider.select((state) => state.busy),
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
    );
  }
}

bool _activeLayerAcceptsInputForTimelineState(
  TimelinePanelState state,
  int activeCompositionId,
) {
  // Only the user-scrub commit flag blocks input. The
  // activeFrameCommitInFlightForPlayback flag is intentionally ignored
  // here so brush and transform input remain live while a preview frame
  // is still being published during playback.
  return timelineActiveLayerAcceptsBrushInput(state, activeCompositionId);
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
    return DragTarget<Object>(
      onWillAcceptWithDetails: (details) {
        final data = details.data;
        final canDrop = switch (data) {
          EngineCompositionSnapshot() =>
            widget.enabled &&
                ref
                    .read(timelinePanelControllerProvider.notifier)
                    .canCreateCompositionLayerFromMedia(data.id),
          MediaDragPayload() =>
            widget.enabled &&
                ref
                    .read(mediaImportControllerProvider.notifier)
                    .canCreateMediaLayerFromImport(),
          _ => false,
        };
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
        final data = details.data;
        if (data is EngineCompositionSnapshot) {
          unawaited(
            ref
                .read(timelinePanelControllerProvider.notifier)
                .createCompositionLayerFromMedia(data.id),
          );
          return;
        }
        if (data is MediaDragPayload) {
          unawaited(
            ref
                .read(mediaImportControllerProvider.notifier)
                .createMediaLayerForImported(imported: data.imported),
          );
        }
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
