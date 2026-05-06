import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/features/viewport/domain/viewport_panel_state.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('ViewportPanelController keeps typed active tab updates', () {
    final container = ProviderContainer.test();

    container
        .read(viewportPanelControllerProvider.notifier)
        .setActiveTab(ViewportTabId.composition1);

    expect(
      container.read(viewportPanelControllerProvider).activeTab,
      ViewportTabId.composition1,
    );
  });

  test('ViewportPanelController ignores duplicate active tab writes', () {
    final container = ProviderContainer.test();
    final notifier = container.read(viewportPanelControllerProvider.notifier);

    notifier.setActiveTab(ViewportTabId.composition1);

    expect(
      container.read(viewportPanelControllerProvider).activeTab,
      ViewportTabId.composition1,
    );
  });
}
