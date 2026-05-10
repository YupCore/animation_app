import 'dart:math' as math;

import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/features/viewport/domain/viewport_panel_state.dart';
import 'package:animation_app/features/toolbar/application/toolbar_controller.dart';
import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:animation_app/shared/engine/engine_input.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/engine/engine_texture_controller.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/theme/app_typography.dart';
import 'package:animation_app/shared/ui/editor_panel_header.dart';
import 'package:animation_app/shared/ui/editor_tab_button.dart';
import 'package:flutter/gestures.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

bool canForwardViewportPointer({
  required EnginePointerEventType type,
  required ToolId selectedTool,
  required bool forwardedStrokeActive,
}) {
  switch (type) {
    case EnginePointerEventType.down:
      return selectedTool == ToolId.brush;
    case EnginePointerEventType.move:
      return selectedTool == ToolId.brush && forwardedStrokeActive;
    case EnginePointerEventType.up:
    case EnginePointerEventType.cancel:
      return forwardedStrokeActive;
  }
}

bool shouldCancelStrokeOnToolSwitch({
  required ToolId? previous,
  required ToolId next,
  required bool forwardedStrokeActive,
}) {
  return previous == ToolId.brush &&
      next != ToolId.brush &&
      forwardedStrokeActive;
}

class ViewportPanel extends ConsumerStatefulWidget {
  const ViewportPanel({super.key});

  @override
  ConsumerState<ViewportPanel> createState() => _ViewportPanelState();
}

class _ViewportPanelState extends ConsumerState<ViewportPanel> {
  int? _lastWidth;
  int? _lastHeight;
  bool _forwardedStrokeActive = false;

  void _onLayout(Size size, double devicePixelRatio) {
    final w = (size.width * devicePixelRatio).round();
    final h = (size.height * devicePixelRatio).round();
    if (w <= 0 || h <= 0) return;
    if (w == _lastWidth && h == _lastHeight) return;

    final service = ref.read(engineServiceProvider.notifier);
    if (!ref.read(engineServiceProvider).initialized) {
      service.init(w, h);
    } else {
      service.resize(w, h);
    }
    _lastWidth = w;
    _lastHeight = h;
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

  void _post(
    EnginePointerEventType type,
    PointerEvent e,
    double devicePixelRatio,
  ) {
    ref
        .read(engineServiceProvider.notifier)
        .postPointer(
          EnginePointerEvent(
            type: type,
            kind: _kind(e.kind),
            x: e.localPosition.dx * devicePixelRatio,
            y: e.localPosition.dy * devicePixelRatio,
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
        .postPointer(
          const EnginePointerEvent(
            type: EnginePointerEventType.cancel,
            kind: EnginePointerKind.mouse,
            x: 0,
            y: 0,
          ),
        );
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final devicePixelRatio = MediaQuery.devicePixelRatioOf(context);
    final activeTab = ref.watch(
      viewportPanelControllerProvider.select((s) => s.activeTab),
    );
    final textureId = ref.watch(engineTextureIdProvider);
    final selectedTool = ref.watch(
      toolbarControllerProvider.select((state) => state.selectedTool),
    );

    ref.listen(
      toolbarControllerProvider.select((state) => state.selectedTool),
      (previous, next) {
        if (shouldCancelStrokeOnToolSwitch(
          previous: previous,
          next: next,
          forwardedStrokeActive: _forwardedStrokeActive,
        )) {
          _postSyntheticCancel();
          _forwardedStrokeActive = false;
        }
      },
    );

    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        _CompositionBar(
          activeTab: activeTab,
          onTabChanged: (tab) => ref
              .read(viewportPanelControllerProvider.notifier)
              .setActiveTab(tab),
        ),
        Expanded(
          child: LayoutBuilder(
            builder: (context, constraints) {
              WidgetsBinding.instance.addPostFrameCallback((_) {
                if (!mounted) return;
                _onLayout(
                  Size(constraints.maxWidth, constraints.maxHeight),
                  devicePixelRatio,
                );
              });

              return Listener(
                onPointerDown: (e) {
                  if (!canForwardViewportPointer(
                    type: EnginePointerEventType.down,
                    selectedTool: selectedTool,
                    forwardedStrokeActive: _forwardedStrokeActive,
                  )) {
                    return;
                  }
                  _post(EnginePointerEventType.down, e, devicePixelRatio);
                  _forwardedStrokeActive = true;
                },
                onPointerMove: (e) {
                  if (!canForwardViewportPointer(
                    type: EnginePointerEventType.move,
                    selectedTool: selectedTool,
                    forwardedStrokeActive: _forwardedStrokeActive,
                  )) {
                    return;
                  }
                  _post(EnginePointerEventType.move, e, devicePixelRatio);
                },
                onPointerUp: (e) {
                  if (!canForwardViewportPointer(
                    type: EnginePointerEventType.up,
                    selectedTool: selectedTool,
                    forwardedStrokeActive: _forwardedStrokeActive,
                  )) {
                    return;
                  }
                  _post(EnginePointerEventType.up, e, devicePixelRatio);
                  _forwardedStrokeActive = false;
                },
                onPointerCancel: (e) {
                  if (!canForwardViewportPointer(
                    type: EnginePointerEventType.cancel,
                    selectedTool: selectedTool,
                    forwardedStrokeActive: _forwardedStrokeActive,
                  )) {
                    return;
                  }
                  _post(EnginePointerEventType.cancel, e, devicePixelRatio);
                  _forwardedStrokeActive = false;
                },
                child: ColoredBox(
                  color: colors.viewport,
                  child: textureId != -1
                      ? Texture(textureId: textureId)
                      : const SizedBox.expand(),
                ),
              );
            },
          ),
        ),
      ],
    );
  }
}

class _CompositionBar extends StatelessWidget {
  final ViewportTabId activeTab;
  final ValueChanged<ViewportTabId> onTabChanged;

  const _CompositionBar({required this.activeTab, required this.onTabChanged});

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);

    return EditorPanelHeader(
      height: AppDims.editorTabBarHeight,
      color: colors.compBar,
      padding: const EdgeInsets.symmetric(
        horizontal: AppDims.gapLg,
        vertical: AppDims.radius,
      ),
      child: Align(
        alignment: Alignment.centerLeft,
        child: EditorTabButton(
          selected: activeTab == ViewportTabId.composition1,
          onPressed: () => onTabChanged(ViewportTabId.composition1),
          constraints: const BoxConstraints(
            minWidth: AppDims.compositionTabMinWidth,
            minHeight: AppDims.compositionTabHeight,
            maxHeight: AppDims.compositionTabHeight,
          ),
          borderRadius: AppDims.radius,
          alignment: Alignment.centerLeft,
          padding: const EdgeInsets.symmetric(horizontal: AppDims.panelPadMd),
          activeColor: colors.compTab,
          inactiveColor: colors.muted,
          child: Row(
            mainAxisSize: MainAxisSize.min,
            children: [
              Text(
                'x',
                textAlign: TextAlign.center,
                style: context.tabMutedLabelTextStyle,
              ),
              const SizedBox(width: AppDims.radius),
              Text(
                'Composition 1',
                textAlign: TextAlign.center,
                style: context.tabLabelTextStyle,
              ),
            ],
          ),
        ),
      ),
    );
  }
}
