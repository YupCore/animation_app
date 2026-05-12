import 'package:animation_app/features/editor_shell/application/editor_tool_coordinator.dart';
import 'package:animation_app/features/right_panel/application/right_panel_brush_controller.dart';
import 'package:animation_app/features/toolbar/application/toolbar_controller.dart';
import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('smudge tool selects toolbar item and smudge brush type', () async {
    final container = ProviderContainer.test();
    addTearDown(container.dispose);

    await container
        .read(editorToolCoordinatorProvider)
        .selectTool(ToolId.handMovingRight);

    expect(
      container.read(toolbarControllerProvider).selectedTool,
      ToolId.handMovingRight,
    );
    expect(
      container.read(rightPanelBrushControllerProvider).settings.type,
      BrushType.smudge,
    );
  });

  test('paint tool exits smudge without clobbering texture brushes', () async {
    final container = ProviderContainer.test();
    addTearDown(container.dispose);

    await container
        .read(rightPanelBrushControllerProvider.notifier)
        .applySettings(const BrushSettings(type: BrushType.smudge));
    await container
        .read(editorToolCoordinatorProvider)
        .selectTool(ToolId.brush);
    expect(
      container.read(rightPanelBrushControllerProvider).settings.type,
      BrushType.standard,
    );

    await container
        .read(rightPanelBrushControllerProvider.notifier)
        .applySettings(const BrushSettings(type: BrushType.texture));
    await container
        .read(editorToolCoordinatorProvider)
        .selectTool(ToolId.brush);
    expect(
      container.read(rightPanelBrushControllerProvider).settings.type,
      BrushType.texture,
    );
  });
}
