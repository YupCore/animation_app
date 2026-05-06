import 'package:animation_app/features/media/application/media_panel_controller.dart';
import 'package:animation_app/features/media/application/media_panel_state.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('MediaPanelController updates active tab', () {
    final container = ProviderContainer();
    addTearDown(container.dispose);

    container
        .read(mediaPanelControllerProvider.notifier)
        .setActiveTab(MediaPanelTab.effects);

    expect(
      container.read(mediaPanelControllerProvider).activeTab,
      MediaPanelTab.effects,
    );
  });
}
