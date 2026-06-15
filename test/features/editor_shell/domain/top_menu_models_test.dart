import 'package:animation_app/features/editor_shell/domain/top_menu_models.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('top menu model exposes groups with all action ids', () {
    final groups = buildTopMenuGroups(
      engineInitialized: true,
      projectReady: true,
      hasActiveComposition: true,
      canUndo: true,
      canRedo: true,
    );

    expect(groups.map((group) => group.label), <String>[
      'File',
      'Edit',
      'Composition',
      'Layer',
      'Windows',
    ]);

    final actions = groups
        .expand((group) => _flattenItems(group.items))
        .where((item) => !item.divider)
        .map((item) => item.action)
        .whereType<TopMenuActionId>()
        .toSet();
    expect(actions, TopMenuActionId.values.toSet());

    final enabledEntries = groups
        .expand((group) => _flattenItems(group.items))
        .where((item) => !item.divider);
    expect(enabledEntries.every((item) => item.enabled), isTrue);
    expect(
      enabledEntries
          .singleWhere((item) => item.action == TopMenuActionId.newLayer)
          .label,
      'New Layer',
    );
    expect(
      enabledEntries
          .singleWhere(
            (item) => item.action == TopMenuActionId.togglePropertiesPanel,
          )
          .label,
      'Tool Properties',
    );

    final fileGroup = groups.firstWhere((group) => group.label == 'File');
    expect(
      fileGroup.items
          .where((item) => item.action != null)
          .map((item) => item.action),
      isNot(contains(TopMenuActionId.compositionSettings)),
    );

    final compositionGroup = groups.firstWhere(
      (group) => group.label == 'Composition',
    );
    expect(
      compositionGroup.items
          .where((item) => item.action != null)
          .map((item) => item.action),
      <TopMenuActionId>[
        TopMenuActionId.newComposition,
        TopMenuActionId.compositionSettings,
      ],
    );
  });

  test('file actions disable when engine is not initialized', () {
    final groups = buildTopMenuGroups(
      engineInitialized: false,
      projectReady: false,
      hasActiveComposition: false,
    );
    final actionStates = <TopMenuActionId, bool>{};

    for (final group in groups) {
      for (final item in _flattenItems(group.items)) {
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
    expect(actionStates[TopMenuActionId.preferences], isTrue);
    expect(actionStates[TopMenuActionId.compositionSettings], isFalse);
    expect(actionStates[TopMenuActionId.newComposition], isFalse);
    expect(actionStates[TopMenuActionId.newLayer], isFalse);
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
      hasActiveComposition: true,
    );
    final actionStates = <TopMenuActionId, bool>{};

    for (final group in groups) {
      for (final item in _flattenItems(group.items)) {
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
    expect(actionStates[TopMenuActionId.preferences], isTrue);
    expect(actionStates[TopMenuActionId.compositionSettings], isFalse);
    expect(actionStates[TopMenuActionId.newComposition], isFalse);
    expect(actionStates[TopMenuActionId.newLayer], isFalse);
  });

  test('new composition action requires a ready project', () {
    final groups = buildTopMenuGroups(
      engineInitialized: true,
      projectReady: true,
      hasActiveComposition: false,
    );
    final actionStates = <TopMenuActionId, bool>{};

    for (final group in groups) {
      for (final item in _flattenItems(group.items)) {
        final action = item.action;
        if (action == null) {
          continue;
        }
        actionStates[action] = item.enabled;
      }
    }

    expect(actionStates[TopMenuActionId.newComposition], isTrue);
  });

  test('new layer action requires active composition', () {
    final groups = buildTopMenuGroups(
      engineInitialized: true,
      projectReady: true,
      hasActiveComposition: false,
    );
    final actionStates = <TopMenuActionId, bool>{};

    for (final group in groups) {
      for (final item in _flattenItems(group.items)) {
        final action = item.action;
        if (action == null) {
          continue;
        }
        actionStates[action] = item.enabled;
      }
    }

    expect(actionStates[TopMenuActionId.newLayer], isFalse);
  });
}

Iterable<TopMenuItem> _flattenItems(Iterable<TopMenuItem> items) sync* {
  for (final item in items) {
    yield item;
    yield* _flattenItems(item.children);
  }
}
