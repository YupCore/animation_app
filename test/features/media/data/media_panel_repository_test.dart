import 'package:animation_app/features/media/data/media_panel_repository.dart';
import 'package:animation_app/features/media/domain/media_panel_state.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('InMemoryMediaPanelRepository updates active tab', () {
    const repository = InMemoryMediaPanelRepository();
    final state = repository.initialState();

    final next = repository.setActiveTab(state, MediaPanelTab.effects);

    expect(next.activeTab, MediaPanelTab.effects);
  });
}

