import 'package:animation_app/features/right_panel/application/right_panel_brush_controller.dart';
import 'package:animation_app/features/right_panel/domain/tool_properties_kind.dart';
import 'package:animation_app/features/right_panel/presentation/blur_tool_properties_panel.dart';
import 'package:animation_app/features/right_panel/presentation/brush_properties_panel.dart';
import 'package:animation_app/features/right_panel/presentation/eraser_tool_properties_panel.dart';
import 'package:animation_app/features/right_panel/presentation/smudge_tool_properties_panel.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/toolbar/application/toolbar_controller.dart';
import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/layer_transform_editor.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class RightSidebar extends ConsumerStatefulWidget {
  const RightSidebar({super.key, this.width});

  final double? width;

  @override
  ConsumerState<RightSidebar> createState() => _RightSidebarState();
}

class _RightSidebarState extends ConsumerState<RightSidebar> {
  @override
  void initState() {
    super.initState();
    ref.listenManual(
      engineServiceProvider.select((state) => state.initialized),
      (_, initialized) {
        if (initialized) {
          _afterBuild(
            () => ref
                .read(rightPanelBrushControllerProvider.notifier)
                .initializeIfReady(),
          );
        }
      },
      fireImmediately: true,
    );
  }

  void _afterBuild(VoidCallback callback) {
    WidgetsBinding.instance.addPostFrameCallback((_) {
      if (mounted) {
        callback();
      }
    });
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final selectedTool = ref.watch(
      toolbarControllerProvider.select((state) => state.selectedTool),
    );
    return SizedBox(
      width: widget.width,
      child: ColoredBox(
        color: colors.panel,
        child: _RightPanelBody(selectedTool: selectedTool),
      ),
    );
  }
}

enum _PropertiesSubTab { layer, tool }

class _RightPanelBody extends ConsumerStatefulWidget {
  const _RightPanelBody({required this.selectedTool});

  final ToolId selectedTool;

  @override
  ConsumerState<_RightPanelBody> createState() => _RightPanelBodyState();
}

class _RightPanelBodyState extends ConsumerState<_RightPanelBody> {
  _PropertiesSubTab _tab = _PropertiesSubTab.layer;

  @override
  Widget build(BuildContext context) {
    final activeLayer = ref.watch(
      timelinePanelControllerProvider.select((state) {
        final activeLayerId = state.activeLayerId;
        if (activeLayerId == 0) {
          return null;
        }
        for (final layer in state.layers) {
          if (layer.id == activeLayerId) {
            return layer;
          }
        }
        return null;
      }),
    );
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        Padding(
          padding: const EdgeInsets.fromLTRB(
            AppDims.gapLg,
            AppDims.gapLg,
            AppDims.gapLg,
            AppDims.gapSm,
          ),
          child: Row(
            children: [
              _TabButton(
                key: const ValueKey('properties-subtab-layer'),
                label: 'Layer',
                selected: _tab == _PropertiesSubTab.layer,
                onTap: () => setState(() => _tab = _PropertiesSubTab.layer),
              ),
              const SizedBox(width: 6),
              _TabButton(
                key: const ValueKey('properties-subtab-tool'),
                label: 'Tool',
                selected: _tab == _PropertiesSubTab.tool,
                onTap: () => setState(() => _tab = _PropertiesSubTab.tool),
              ),
            ],
          ),
        ),
        Expanded(
          child: _tab == _PropertiesSubTab.layer
              ? _LayerPropertiesTab(activeLayer: activeLayer)
              : _ToolPropertiesContent(selectedTool: widget.selectedTool),
        ),
      ],
    );
  }
}

class _TabButton extends StatelessWidget {
  const _TabButton({
    super.key,
    required this.label,
    required this.selected,
    required this.onTap,
  });

  final String label;
  final bool selected;
  final VoidCallback onTap;

  @override
  Widget build(BuildContext context) {
    return Button(
      onPressed: onTap,
      style: ButtonStyle(
        variance: (selected ? ButtonVariance.secondary : ButtonVariance.ghost),
        density: ButtonDensity.compact,
      ),
      child: Text(label).small.foreground,
    );
  }
}

class _LayerPropertiesTab extends ConsumerWidget {
  const _LayerPropertiesTab({required this.activeLayer});

  final EngineLayerSnapshot? activeLayer;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final layer = activeLayer;
    if (layer == null) {
      return const Center(child: Text('No layer selected.'));
    }
    return SingleChildScrollView(
      key: const ValueKey('layer-properties-scroll-view'),
      padding: const EdgeInsets.fromLTRB(
        AppDims.gapLg,
        0,
        AppDims.gapLg,
        AppDims.gapLg,
      ),
      child: LayerTransformEditor(
        keyPrefix: 'inspector-layer-${layer.id}',
        showReset: true,
        showStopwatch: true,
        readOnly: layer.locked,
        value: LayerTransformEditorValue(
          anchorX: layer.anchorX,
          anchorY: layer.anchorY,
          positionX: layer.positionX,
          positionY: layer.positionY,
          scaleX: layer.scaleX,
          scaleY: layer.scaleY,
          rotationDegrees: layer.rotationDegrees,
          opacity: layer.opacity,
        ),
        onReset: () {
          ref
              .read(timelinePanelControllerProvider.notifier)
              .resetActiveLayerProperties();
        },
        onCommit: (next) {
          ref
              .read(timelinePanelControllerProvider.notifier)
              .setLayerProperties(
                layer,
                properties: TimelineLayerProperties(
                  anchorX: next.anchorX,
                  anchorY: next.anchorY,
                  positionX: next.positionX,
                  positionY: next.positionY,
                  scaleX: next.scaleX,
                  scaleY: next.scaleY,
                  rotationDegrees: next.rotationDegrees,
                  opacity: next.opacity,
                ),
              );
        },
      ),
    );
  }
}

class _ToolPropertiesContent extends StatelessWidget {
  const _ToolPropertiesContent({required this.selectedTool});

  final ToolId selectedTool;

  @override
  Widget build(BuildContext context) {
    final kind = resolveToolPropertiesKind(selectedTool);
    if (kind == ToolPropertiesKind.brush) {
      return const BrushPropertiesPanel();
    }
    if (kind == ToolPropertiesKind.smudge) {
      return const SmudgeToolPropertiesPanel();
    }
    if (kind == ToolPropertiesKind.blur) {
      return const BlurToolPropertiesPanel();
    }
    if (kind == ToolPropertiesKind.eraser) {
      return const EraserToolPropertiesPanel();
    }
    return Center(
      child: Text('No properties mapped for ${selectedTool.name} yet'),
    );
  }
}
