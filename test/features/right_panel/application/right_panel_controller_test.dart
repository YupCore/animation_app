import 'package:animation_app/features/right_panel/application/right_panel_controller.dart';
import 'package:animation_app/features/right_panel/domain/right_panel_state.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('RightPanelController updates active tab', () {
    final container = ProviderContainer.test();

    container
        .read(rightPanelControllerProvider.notifier)
        .setActiveTab(RightPanelTab.effects);

    expect(
      container.read(rightPanelControllerProvider).activeTab,
      RightPanelTab.effects,
    );
  });

  test('RightPanelController ignores duplicate active tab writes', () {
    final container = ProviderContainer.test();
    final notifier = container.read(rightPanelControllerProvider.notifier);

    notifier.setActiveTab(RightPanelTab.media);

    expect(
      container.read(rightPanelControllerProvider).activeTab,
      RightPanelTab.media,
    );
  });
}
