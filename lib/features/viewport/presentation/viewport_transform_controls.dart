import 'package:animation_app/features/toolbar/application/toolbar_controller.dart';
import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/features/viewport/domain/viewport_transform_tool.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/ui/editor_switch.dart';
import 'package:animation_app/shared/ui/floating_editor_window.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart'
    hide Column, Expanded, Positioned, Row;

class ViewportTransformControlsHost extends ConsumerWidget {
  const ViewportTransformControlsHost({super.key});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final transformToolSelected = ref.watch(
      toolbarControllerProvider.select(
        (state) => state.selectedTool == ToolId.transform,
      ),
    );
    if (!transformToolSelected) {
      return const SizedBox.shrink();
    }
    final projectReady = ref.watch(
      engineServiceProvider.select((state) => state.projectReady),
    );
    if (!projectReady) {
      return const SizedBox.shrink();
    }

    final transformState = ref.watch(
      viewportPanelControllerProvider.select((state) => state.transformTool),
    );
    return Positioned.fill(
      child: FloatingEditorWindow(
        key: const ValueKey('viewport-transform-floating-window'),
        title: 'Transform',
        preferredSize: const Size(282, 0),
        minSize: const Size(248, 0),
        margin: const EdgeInsets.all(12),
        shrinkWrapHeight: true,
        initialPlacement: FloatingEditorWindowInitialPlacement.bottomRight,
        surfaceKey: const ValueKey(
          'viewport-transform-floating-window-surface',
        ),
        titleBarKey: const ValueKey(
          'viewport-transform-floating-window-titlebar',
        ),
        onClose: () {
          ref
              .read(toolbarControllerProvider.notifier)
              .selectTool(ToolId.cursor);
        },
        child: _ViewportTransformControls(state: transformState),
      ),
    );
  }
}

class _ViewportTransformControls extends ConsumerWidget {
  const _ViewportTransformControls({required this.state});

  final ViewportTransformToolState state;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    final controller = ref.read(viewportPanelControllerProvider.notifier);
    return Column(
      key: const ValueKey('viewport-transform-controls'),
      mainAxisSize: MainAxisSize.min,
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        Padding(
          padding: const EdgeInsets.fromLTRB(12, 12, 12, 10),
          child: Column(
            spacing: 10,
            crossAxisAlignment: CrossAxisAlignment.stretch,
            children: [
              _TransformControlRow(
                label: 'Mode',
                child: SizedBox(
                  height: 28,
                  child: Select<ViewportTransformMode>(
                    key: const ValueKey('viewport-transform-mode-select'),
                    value: state.mode,
                    itemBuilder: (context, item) =>
                        Text(viewportTransformModeLabel(item)),
                    onChanged: (next) {
                      if (next != null) {
                        controller.setTransformMode(next);
                      }
                    },
                    popup: SelectPopup(
                      items: SelectItemList(
                        children: [
                          for (final item in ViewportTransformMode.values)
                            SelectItemButton(
                              value: item,
                              child: Text(viewportTransformModeLabel(item)),
                            ),
                        ],
                      ),
                    ).call,
                  ),
                ),
              ),
              _TransformControlRow(
                label: 'Bounds',
                child: SizedBox(
                  height: 28,
                  child: Select<ViewportTransformBoundsPolicy>(
                    key: const ValueKey('viewport-transform-bounds-select'),
                    value: state.boundsPolicy,
                    itemBuilder: (context, item) =>
                        Text(viewportTransformBoundsPolicyLabel(item)),
                    onChanged: (next) {
                      if (next != null) {
                        controller.setTransformBoundsPolicy(next);
                      }
                    },
                    popup: SelectPopup(
                      items: SelectItemList(
                        children: [
                          for (final item
                              in ViewportTransformBoundsPolicy.values)
                            SelectItemButton(
                              value: item,
                              child: Text(
                                viewportTransformBoundsPolicyLabel(item),
                              ),
                            ),
                        ],
                      ),
                    ).call,
                  ),
                ),
              ),
              _TransformControlRow(
                label: 'Space',
                child: SizedBox(
                  height: 28,
                  child: Select<ViewportTransformSpace>(
                    key: const ValueKey('viewport-transform-space-select'),
                    value: state.space,
                    itemBuilder: (context, item) =>
                        Text(viewportTransformSpaceLabel(item)),
                    onChanged: (next) {
                      if (next != null) {
                        controller.setTransformSpace(next);
                      }
                    },
                    popup: SelectPopup(
                      items: SelectItemList(
                        children: [
                          for (final item in ViewportTransformSpace.values)
                            SelectItemButton(
                              value: item,
                              child: Text(viewportTransformSpaceLabel(item)),
                            ),
                        ],
                      ),
                    ).call,
                  ),
                ),
              ),
              _TransformControlRow(
                label: 'Snap',
                child: Align(
                  alignment: Alignment.centerRight,
                  child: EditorSwitch(
                    key: const ValueKey('viewport-transform-snap-switch'),
                    value: state.snapEnabled,
                    onChanged: (_) => controller.toggleTransformSnapEnabled(),
                  ),
                ),
              ),
              _TransformControlRow(
                label: 'Pivot Compensate',
                child: Align(
                  alignment: Alignment.centerRight,
                  child: EditorSwitch(
                    key: const ValueKey(
                      'viewport-transform-pivot-compensation-switch',
                    ),
                    value: state.pivotCompensationEnabled,
                    onChanged: (_) =>
                        controller.toggleTransformPivotCompensation(),
                  ),
                ),
              ),
            ],
          ),
        ),
        DecoratedBox(
          decoration: BoxDecoration(
            border: Border(top: BorderSide(color: colors.border)),
          ),
          child: Padding(
            padding: const EdgeInsets.fromLTRB(12, 8, 12, 10),
            child: Text(
              viewportTransformModeLabel(state.mode),
              style: TextStyle(
                color: colors.mutedForeground.withValues(alpha: 0.9),
                fontSize: 11,
                fontWeight: FontWeight.w600,
              ),
            ),
          ),
        ),
      ],
    );
  }
}

class _TransformControlRow extends StatelessWidget {
  const _TransformControlRow({required this.label, required this.child});

  final String label;
  final Widget child;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Row(
      children: [
        SizedBox(
          width: 110,
          child: Text(
            label,
            style: TextStyle(
              color: colors.mutedForeground,
              fontSize: 11,
              fontWeight: FontWeight.w600,
            ),
          ),
        ),
        Expanded(child: child),
      ],
    );
  }
}
