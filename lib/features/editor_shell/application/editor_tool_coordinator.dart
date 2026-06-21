import 'package:animation_app/features/editor_shell/application/editor_color_coordinator.dart';
import 'package:animation_app/features/editor_shell/application/global_color_picker_client.dart';
import 'package:animation_app/features/right_panel/application/right_panel_brush_controller.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/toolbar/application/toolbar_controller.dart';
import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:animation_app/shared/engine/bridge_transport_metrics.dart';
import 'package:flutter/foundation.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

final editorToolCoordinatorProvider = Provider<EditorToolCoordinator>(
  EditorToolCoordinator.new,
);

class EditorToolCoordinator {
  EditorToolCoordinator(this._ref);

  final Ref _ref;
  bool _colorPickerActive = false;

  Future<void> selectTool(ToolId tool) async {
    _debugLog('selectTool tool=${tool.name} active=$_colorPickerActive');
    if (tool == ToolId.colorPicker) {
      await _pickGlobalColorWithTool();
      return;
    }

    _ref.read(toolbarControllerProvider.notifier).selectTool(tool);

    if (tool == ToolId.transform) {
      await _ref
          .read(timelinePanelControllerProvider.notifier)
          .syncTransformToolTargetForActiveLayer();
      return;
    }

    if (tool == ToolId.handMovingRight) {
      await _ref
          .read(rightPanelBrushControllerProvider.notifier)
          .activateSmudgeTool();
      return;
    }

    if (tool == ToolId.droplet) {
      await _ref
          .read(rightPanelBrushControllerProvider.notifier)
          .activateBlurTool();
      return;
    }

    if (tool == ToolId.liquify) {
      await _ref
          .read(rightPanelBrushControllerProvider.notifier)
          .activateLiquifyTool();
      return;
    }

    if (tool == ToolId.eraser) {
      await _ref
          .read(rightPanelBrushControllerProvider.notifier)
          .activateEraserTool();
      return;
    }

    if (tool == ToolId.paintBucket) {
      await _ref
          .read(rightPanelBrushControllerProvider.notifier)
          .activateFillTool();
      return;
    }

    if (tool == ToolId.brush) {
      await _ref
          .read(rightPanelBrushControllerProvider.notifier)
          .activatePaintTool();
    }
  }

  Future<void> _pickGlobalColorWithTool() async {
    if (_colorPickerActive) {
      _debugLog('tool picker clicked while active; requesting native cancel');
      final cancelled = await _ref
          .read(globalColorPickerClientProvider)
          .cancelGlobalColorPick();
      _debugLog('tool picker cancel request result=$cancelled');
      return;
    }

    final previousTool = _ref.read(toolbarControllerProvider).selectedTool;
    _debugLog('tool picker start previousTool=${previousTool.name}');
    _colorPickerActive = true;
    _ref
        .read(toolbarControllerProvider.notifier)
        .selectTool(ToolId.colorPicker);
    _debugLog('tool picker selected toolbar colorPicker');
    try {
      await _ref.read(editorColorCoordinatorProvider).pickGlobalPrimaryColor();
      _debugLog('tool picker pick future completed');
    } catch (error, stackTrace) {
      _debugLog('tool picker error type=${error.runtimeType} value=$error');
      FlutterError.reportError(
        FlutterErrorDetails(
          exception: error,
          stack: stackTrace,
          library: 'editor_shell',
          context: ErrorDescription('while picking a global color'),
        ),
      );
    } finally {
      _colorPickerActive = false;
      final toolbar = _ref.read(toolbarControllerProvider);
      _debugLog(
        'tool picker finally selectedTool=${toolbar.selectedTool.name} previousTool=${previousTool.name}',
      );
      if (toolbar.selectedTool == ToolId.colorPicker) {
        _ref
            .read(toolbarControllerProvider.notifier)
            .selectTool(
              previousTool == ToolId.colorPicker
                  ? ToolId.transform
                  : previousTool,
            );
        _debugLog('tool picker restored previous tool');
      }
    }
  }

  void _debugLog(String message) {
    BridgeTransportMetrics.instance.recordDebug(
      'global_color_picker.tool $message',
    );
  }
}
