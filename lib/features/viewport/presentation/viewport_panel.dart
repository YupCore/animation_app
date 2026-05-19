import 'dart:async';

import 'package:animation_app/features/editor_shell/application/project_startup_controller.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/toolbar/application/toolbar_controller.dart';
import 'package:animation_app/features/viewport/application/viewport_input_session.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/features/viewport/domain/viewport_transform.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter/gestures.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class ViewportPanel extends ConsumerStatefulWidget {
  const ViewportPanel({super.key});

  @override
  ConsumerState<ViewportPanel> createState() => _ViewportPanelState();
}

class _ViewportPanelState extends ConsumerState<ViewportPanel> {
  final FocusNode _focusNode = FocusNode(debugLabel: 'viewport_panel_focus');
  final ViewportInputSession _inputSession = ViewportInputSession();
  int? _lastOutputWidth;
  int? _lastOutputHeight;
  int? _pendingOutputWidth;
  int? _pendingOutputHeight;
  bool _outputResizeInFlight = false;

  Future<void> _ensureEngineInitialized(int width, int height) async {
    if (width <= 0 || height <= 0) {
      return;
    }
    if (ref.read(engineServiceProvider).initialized) {
      return;
    }
    try {
      await ref.read(engineServiceProvider.notifier).init(width, height);
    } catch (_) {
      // Next frame retries; native resize/init errors are platform-visible.
    }
  }

  @override
  void dispose() {
    _focusNode.dispose();
    super.dispose();
  }

  Future<void> _ensureViewportOutputSize(int width, int height) async {
    if (width <= 0 ||
        height <= 0 ||
        !ref.read(engineServiceProvider).initialized) {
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
          await ref
              .read(engineServiceProvider.notifier)
              .resizeOutput(nextWidth, nextHeight);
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

  KeyEventResult _onKeyEvent(KeyEvent event) {
    return _inputSession.handleKeyEvent(event)
        ? KeyEventResult.handled
        : KeyEventResult.ignored;
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final fallbackTextureId = ref.watch(
      engineServiceProvider.select((engineState) => engineState.textureId),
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
    final viewportState = ref.watch(viewportPanelControllerProvider);
    final activeLayerAcceptsInput = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => _activeLayerAcceptsInputForTimelineState(
          state,
          viewportState.activeCompositionId,
        ),
      ),
    );
    final compositionSize = Size(
      viewportState.compositionWidth.toDouble(),
      viewportState.compositionHeight.toDouble(),
    );

    ref.listen(
      toolbarControllerProvider.select((state) => state.selectedTool),
      (previous, next) {
        _inputSession.handleToolSelectionChange(
          previous: previous,
          next: next,
          engineInitialized:
              ref.read(engineServiceProvider).initialized &&
              ref.read(engineServiceProvider).projectReady,
          postPointer: ref
              .read(engineServiceProvider.notifier)
              .postPointerUnawaited,
        );
      },
    );
    ref.listen(
      timelinePanelControllerProvider.select(
        (state) => _activeLayerAcceptsInputForTimelineState(
          state,
          ref.read(viewportPanelControllerProvider).activeCompositionId,
        ),
      ),
      (previous, next) {
        _inputSession.handleInputTargetChange(
          activeCompositionId: ref
              .read(viewportPanelControllerProvider)
              .activeCompositionId,
          activeLayerAcceptsInput: next,
          engineInitialized:
              ref.read(engineServiceProvider).initialized &&
              ref.read(engineServiceProvider).projectReady,
          postPointer: ref
              .read(engineServiceProvider.notifier)
              .postPointerUnawaited,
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
          activeLayerAcceptsInput: _activeLayerAcceptsInputForTimelineState(
            ref.read(timelinePanelControllerProvider),
            next,
          ),
          engineInitialized:
              ref.read(engineServiceProvider).initialized &&
              ref.read(engineServiceProvider).projectReady,
          postPointer: ref
              .read(engineServiceProvider.notifier)
              .postPointerUnawaited,
        );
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
          final metrics = computeViewportDisplayMetrics(
            viewportSize: viewportSize,
            compositionSize: compositionSize,
            zoomMode: viewportState.transform.zoomMode,
            manualScale: viewportState.transform.manualScale,
            pan: viewportState.transform.pan,
          );
          final presentationSize = computeNativePresentationSize(
            compositionSize: compositionSize,
            displayScale: metrics.displayScale,
          );
          WidgetsBinding.instance.addPostFrameCallback((_) {
            if (!mounted) return;
            unawaited(
              _ensureEngineInitialized(
                presentationSize.width,
                presentationSize.height,
              ),
            );
            if (projectReady) {
              unawaited(
                _ensureViewportOutputSize(
                  presentationSize.width,
                  presentationSize.height,
                ),
              );
            }
          });
          final textureId = fallbackTextureId;

          return Listener(
            key: ValueKey(
              'viewport-input-listener-${viewportState.activeCompositionId}',
            ),
            behavior: HitTestBehavior.opaque,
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
                postPointer: ref
                    .read(engineServiceProvider.notifier)
                    .postPointerUnawaited,
              );
            },
            onPointerMove: (event) {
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
                  ref
                      .read(viewportPanelControllerProvider.notifier)
                      .panBy(delta: delta, viewportSize: viewportSize);
                },
                postPointer: ref
                    .read(engineServiceProvider.notifier)
                    .postPointerUnawaited,
              );
            },
            onPointerHover: (event) {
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
                postPointer: ref
                    .read(engineServiceProvider.notifier)
                    .postPointerUnawaited,
              );
            },
            onPointerUp: (event) {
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
                postPointer: ref
                    .read(engineServiceProvider.notifier)
                    .postPointerUnawaited,
              );
            },
            onPointerCancel: (event) {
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
                postPointer: ref
                    .read(engineServiceProvider.notifier)
                    .postPointerUnawaited,
              );
            },
            child: _ViewportCompositionDropTarget(
              enabled: projectReady,
              child: ColoredBox(
                color: colors.viewport,
                child: ClipRect(
                  child: Stack(
                    children: [
                      if (projectReady)
                        Positioned(
                          left: metrics.canvasRect.left,
                          top: metrics.canvasRect.top,
                          width: metrics.canvasRect.width,
                          height: metrics.canvasRect.height,
                          child: textureId != -1
                              ? Texture(textureId: textureId)
                              : const SizedBox.expand(),
                        )
                      else
                        _ViewportEmptyProjectActions(
                          engineInitialized: engineInitialized,
                          busy: ref.watch(
                            projectStartupControllerProvider.select(
                              (state) => state.busy,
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

class _ViewportEmptyProjectActions extends ConsumerWidget {
  const _ViewportEmptyProjectActions({
    required this.engineInitialized,
    required this.busy,
  });

  final bool engineInitialized;
  final bool busy;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    final enabled = engineInitialized && !busy;
    return Positioned.fill(
      key: const ValueKey('viewport-empty-project-actions'),
      child: ColoredBox(
        color: Color.lerp(colors.viewport, colors.primary, 0.08)!,
        child: Center(
          child: ConstrainedBox(
            constraints: const BoxConstraints(maxWidth: 660),
            child: Wrap(
              alignment: WrapAlignment.center,
              spacing: AppDims.panelPadLg,
              runSpacing: AppDims.panelPadLg,
              children: [
                _ViewportProjectActionTile(
                  key: const ValueKey('viewport-open-project'),
                  icon: Icons.folder_open,
                  label: 'Open Project',
                  enabled: enabled,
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
                  enabled: enabled,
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
    super.key,
  });

  final IconData icon;
  final String label;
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
    return GestureDetector(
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
                child: Text(
                  label,
                  textAlign: TextAlign.center,
                  style: TextStyle(color: foreground),
                ).small(),
              ),
            ],
          ),
        ),
      ),
    );
  }
}
