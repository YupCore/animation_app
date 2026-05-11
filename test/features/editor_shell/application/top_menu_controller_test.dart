import 'package:animation_app/features/editor_shell/application/editor_dock_controller.dart';
import 'package:animation_app/features/editor_shell/application/top_menu_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_dock_models.dart';
import 'package:animation_app/features/editor_shell/domain/top_menu_models.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('top menu panel toggle actions mutate dock visibility', () async {
    final container = ProviderContainer();
    addTearDown(container.dispose);

    final controller = container.read(topMenuControllerProvider);

    await controller.run(TopMenuActionId.toggleToolsPanel);
    await controller.run(TopMenuActionId.toggleMediaPanel);
    await controller.run(TopMenuActionId.toggleEffectsPanel);

    final state = container.read(editorDockControllerProvider);
    expect(state.toolsVisible, isFalse);
    expect(state.mediaVisible, isFalse);
    expect(state.effectsVisible, isFalse);
  });

  test('top menu reset layout action bumps layout revision', () async {
    final container = ProviderContainer();
    addTearDown(container.dispose);

    final dock = container.read(editorDockControllerProvider.notifier);
    dock.setPanelVisible(EditorDockPanelId.tools, false);
    final before = container.read(editorDockControllerProvider).layoutRevision;

    await container
        .read(topMenuControllerProvider)
        .run(TopMenuActionId.resetLayout);

    final after = container.read(editorDockControllerProvider);
    expect(after.layoutRevision, before + 1);
    expect(after.toolsVisible, isTrue);
    expect(after.viewportVisible, isTrue);
    expect(after.timelineVisible, isTrue);
    expect(after.propertiesVisible, isTrue);
    expect(after.mediaVisible, isTrue);
    expect(after.effectsVisible, isTrue);
  });
}
