import 'package:animation_app/features/editor_shell/domain/top_menu_models.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('top menu only exposes implemented file actions', () {
    expect(topMenuGroups, hasLength(1));
    expect(topMenuGroups.single.label, 'File');

    final entries = topMenuGroups.single.items.where((item) => !item.divider);
    final actions = entries.map((item) => item.action).toList(growable: false);
    final labels = entries.map((item) => item.label).toList(growable: false);

    expect(actions, <TopMenuActionId>[
      TopMenuActionId.openProject,
      TopMenuActionId.saveProject,
      TopMenuActionId.saveProjectAs,
    ]);
    expect(labels, <String>['Open...', 'Save', 'Save As...']);
    expect(entries.every((item) => item.enabled), isTrue);
  });
}
