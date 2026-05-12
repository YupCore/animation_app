import 'package:animation_app/features/right_panel/application/right_panel_brush_controller.dart';
import 'package:animation_app/features/toolbar/application/toolbar_controller.dart';
import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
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
          .updateSetting(
            (settings) => settings.copyWith(type: BrushType.smudge),
          );
      return;
    }

    if (tool == ToolId.brush) {
      await _ref.read(rightPanelBrushControllerProvider.notifier).updateSetting(
        (settings) {
          if (settings.type != BrushType.smudge) {
            return settings;
          }
          return settings.copyWith(type: BrushType.standard);
        },
      );
    }
  }
}
