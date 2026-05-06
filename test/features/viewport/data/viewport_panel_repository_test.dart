import 'package:animation_app/features/viewport/data/viewport_panel_repository.dart';
import 'package:animation_app/features/viewport/domain/viewport_panel_state.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('InMemoryViewportPanelRepository updates active tab', () {
    const repository = InMemoryViewportPanelRepository();
    final state = repository.initialState();

    final next = repository.setActiveTab(state, ViewportTabId.composition1);

    expect(next.activeTab, ViewportTabId.composition1);
  });
}

