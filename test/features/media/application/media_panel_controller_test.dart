import 'package:animation_app/features/media/application/media_panel_controller.dart';
import 'package:animation_app/features/media/domain/media_panel_state.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('MediaPanelController updates active tab', () {
    final container = ProviderContainer.test();

    container
        .read(mediaPanelControllerProvider.notifier)
        .setActiveTab(RightPanelTab.effects);

    expect(
      container.read(mediaPanelControllerProvider).activeTab,
      RightPanelTab.effects,
    );
  });

  test('MediaPanelController ignores duplicate active tab writes', () {
    final container = ProviderContainer.test();
    final notifier = container.read(mediaPanelControllerProvider.notifier);

    notifier.setActiveTab(RightPanelTab.media);

    expect(
      container.read(mediaPanelControllerProvider).activeTab,
      RightPanelTab.media,
    );
  });
}
