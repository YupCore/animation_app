import 'dart:async';

import 'package:animation_app/features/toolbar/application/toolbar_controller.dart';
import 'package:animation_app/features/viewport/application/viewport_input_session.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/features/viewport/domain/viewport_transform.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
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
  int? _engineWidth;
  int? _engineHeight;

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

  KeyEventResult _onKeyEvent(KeyEvent event) {
    return _inputSession.handleKeyEvent(event)
        ? KeyEventResult.handled
        : KeyEventResult.ignored;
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
        _inputSession.handleToolSelectionChange(
          previous: previous,
          next: next,
          engineInitialized: ref.read(engineServiceProvider).initialized,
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
              _inputSession.handlePointerDown(
                event,
                context: ViewportInputContext(
                  selectedTool: selectedTool,
                  engineInitialized: ref
                      .read(engineServiceProvider)
                      .initialized,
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
                  engineInitialized: ref
                      .read(engineServiceProvider)
                      .initialized,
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
            onPointerUp: (event) {
              _inputSession.handlePointerUp(
                event,
                context: ViewportInputContext(
                  selectedTool: selectedTool,
                  engineInitialized: ref
                      .read(engineServiceProvider)
                      .initialized,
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
                  engineInitialized: ref
                      .read(engineServiceProvider)
                      .initialized,
                  compositionSize: compositionSize,
                  metrics: metrics,
                ),
                postPointer: ref
                    .read(engineServiceProvider.notifier)
                    .postPointerUnawaited,
              );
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
