import 'package:animation_app/features/editor_shell/domain/top_menu_models.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test(
    'top menu model exposes file and windows groups with all action ids',
    () {
      final groups = buildTopMenuGroups(
        engineInitialized: true,
        projectReady: true,
      );

      expect(groups.map((group) => group.label), <String>['File', 'Windows']);

      final actions = groups
          .expand((group) => group.items)
          .where((item) => !item.divider)
          .map((item) => item.action)
          .whereType<TopMenuActionId>()
          .toSet();
      expect(actions, TopMenuActionId.values.toSet());

      final enabledEntries = groups
          .expand((group) => group.items)
          .where((item) => !item.divider);
      expect(enabledEntries.every((item) => item.enabled), isTrue);
    },
  );

  test('file actions disable when engine is not initialized', () {
    final groups = buildTopMenuGroups(
      engineInitialized: false,
      projectReady: false,
    );
    final actionStates = <TopMenuActionId, bool>{};

    for (final group in groups) {
      for (final item in group.items) {
        final action = item.action;
        if (action == null) {
          continue;
        }
        actionStates[action] = item.enabled;
      }
    }

    expect(actionStates[TopMenuActionId.newProject], isFalse);
    expect(actionStates[TopMenuActionId.openProject], isFalse);
    expect(actionStates[TopMenuActionId.saveProject], isFalse);
    expect(actionStates[TopMenuActionId.saveProjectAs], isFalse);
    expect(actionStates[TopMenuActionId.projectSettings], isFalse);
    expect(actionStates[TopMenuActionId.toggleToolsPanel], isTrue);
    expect(actionStates[TopMenuActionId.toggleViewportPanel], isTrue);
    expect(actionStates[TopMenuActionId.toggleTimelinePanel], isTrue);
    expect(actionStates[TopMenuActionId.togglePropertiesPanel], isTrue);
    expect(actionStates[TopMenuActionId.toggleMediaPanel], isTrue);
    expect(actionStates[TopMenuActionId.toggleEffectsPanel], isTrue);
    expect(actionStates[TopMenuActionId.resetLayout], isTrue);
  });

  test('save actions wait for an active project', () {
    final groups = buildTopMenuGroups(
      engineInitialized: true,
      projectReady: false,
    );
    final actionStates = <TopMenuActionId, bool>{};

    for (final group in groups) {
      for (final item in group.items) {
        final action = item.action;
        if (action == null) {
          continue;
        }
        actionStates[action] = item.enabled;
      }
    }

    expect(actionStates[TopMenuActionId.newProject], isTrue);
    expect(actionStates[TopMenuActionId.openProject], isTrue);
    expect(actionStates[TopMenuActionId.saveProject], isFalse);
    expect(actionStates[TopMenuActionId.saveProjectAs], isFalse);
    expect(actionStates[TopMenuActionId.projectSettings], isFalse);
  });
}
