import 'package:animation_app/features/right_panel/application/right_panel_brush_controller.dart';
import 'package:animation_app/features/toolbar/application/toolbar_controller.dart';
import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

final editorToolCoordinatorProvider = Provider<EditorToolCoordinator>(
  EditorToolCoordinator.new,
);

class EditorToolCoordinator {
  const EditorToolCoordinator(this._ref);

  final Ref _ref;

  Future<void> selectTool(ToolId tool) async {
    _ref.read(toolbarControllerProvider.notifier).selectTool(tool);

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

    if (tool == ToolId.eraser) {
      await _ref
          .read(rightPanelBrushControllerProvider.notifier)
          .activateEraserTool();
      return;
    }

    if (tool == ToolId.brush) {
      await _ref
          .read(rightPanelBrushControllerProvider.notifier)
          .activatePaintTool();
    }
  }
}
