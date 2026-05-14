import 'package:animation_app/features/editor_shell/application/editor_tool_coordinator.dart';
import 'package:animation_app/features/right_panel/application/right_panel_brush_controller.dart';
import 'package:animation_app/features/toolbar/application/toolbar_controller.dart';
import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test(
    'smudge tool selects toolbar item and transparent smudge brush',
    () async {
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
      expect(
        container.read(rightPanelBrushControllerProvider).settings.color.a,
        0.0,
      );
    },
  );

  test('paint tool restores prior paint settings after smudge tool', () async {
    final container = ProviderContainer.test();
    addTearDown(container.dispose);

    await container
        .read(rightPanelBrushControllerProvider.notifier)
        .applySettings(const BrushSettings(type: BrushType.texture));
    await container
        .read(editorToolCoordinatorProvider)
        .selectTool(ToolId.handMovingRight);
    await container
        .read(editorToolCoordinatorProvider)
        .selectTool(ToolId.brush);
    expect(
      container.read(rightPanelBrushControllerProvider).settings.type,
      BrushType.texture,
    );
  });

  test('blur tool selects toolbar item and transparent blur brush', () async {
    final container = ProviderContainer.test();
    addTearDown(container.dispose);

    await container
        .read(editorToolCoordinatorProvider)
        .selectTool(ToolId.droplet);

    expect(
      container.read(toolbarControllerProvider).selectedTool,
      ToolId.droplet,
    );
    final settings = container.read(rightPanelBrushControllerProvider).settings;
    expect(settings.type, BrushType.blur);
    expect(settings.color.a, 0.0);
    expect(settings.blur.strength.baseValue, closeTo(0.75, 0.0001));
    expect(settings.blur.radius.baseValue, closeTo(0.45, 0.0001));
  });

  test('paint tool restores prior paint settings after blur tool', () async {
    final container = ProviderContainer.test();
    addTearDown(container.dispose);

    await container
        .read(rightPanelBrushControllerProvider.notifier)
        .applySettings(const BrushSettings(type: BrushType.texture));
    await container
        .read(editorToolCoordinatorProvider)
        .selectTool(ToolId.droplet);
    await container
        .read(editorToolCoordinatorProvider)
        .selectTool(ToolId.brush);

    expect(
      container.read(rightPanelBrushControllerProvider).settings.type,
      BrushType.texture,
    );
  });
}
