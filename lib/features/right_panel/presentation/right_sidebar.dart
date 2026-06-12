import 'package:animation_app/features/right_panel/application/right_panel_brush_controller.dart';
import 'package:animation_app/features/right_panel/domain/tool_properties_kind.dart';
import 'package:animation_app/features/right_panel/presentation/blur_tool_properties_panel.dart';
import 'package:animation_app/features/right_panel/presentation/audio_layer_properties_panel.dart';
import 'package:animation_app/features/right_panel/presentation/brush_properties_panel.dart';
import 'package:animation_app/features/right_panel/presentation/liquify_tool_properties_panel.dart';
import 'package:animation_app/features/right_panel/presentation/smudge_tool_properties_panel.dart';
import 'package:animation_app/features/right_panel/presentation/transform_tool_properties_panel.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/toolbar/application/toolbar_controller.dart';
import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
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
        child: _ToolPropertiesContent(
          selectedTool: selectedTool,
        ),
      ),
    );
  }
}

class _ToolPropertiesContent extends ConsumerWidget {
  const _ToolPropertiesContent({required this.selectedTool});

  final ToolId selectedTool;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final timelineState = ref.watch(timelinePanelControllerProvider);
    EngineLayerSnapshot? activeAudioLayer;
    if (timelineState.activeLayerId > 0) {
      for (final layer in timelineState.layers) {
        if (layer.id == timelineState.activeLayerId &&
            layer.kind == EngineLayerKind.audio) {
          activeAudioLayer = layer;
          break;
        }
      }
    }
    if (activeAudioLayer != null) {
      return AudioLayerPropertiesPanel(layer: activeAudioLayer);
    }
    final kind = resolveToolPropertiesKind(selectedTool);
    if (kind == ToolPropertiesKind.empty) {
      return const SizedBox.expand();
    }
    if (kind == ToolPropertiesKind.brush) {
      return const BrushPropertiesPanel();
    }
    if (kind == ToolPropertiesKind.smudge) {
      return const SmudgeToolPropertiesPanel();
    }
    if (kind == ToolPropertiesKind.blur) {
      return const BlurToolPropertiesPanel();
    }
    if (kind == ToolPropertiesKind.liquify) {
      return const LiquifyToolPropertiesPanel();
    }
    if (kind == ToolPropertiesKind.eraser) {
      return const BrushPropertiesPanel();
    }
    if (kind == ToolPropertiesKind.transform) {
      return const TransformToolPropertiesPanel();
    }
    return Center(
      child: Text('No properties mapped for ${selectedTool.name} yet'),
    );
  }
}
