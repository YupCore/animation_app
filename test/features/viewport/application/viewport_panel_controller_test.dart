import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_state.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('ViewportPanelController keeps typed active tab updates', () {
    final container = ProviderContainer();
    addTearDown(container.dispose);

    container
        .read(viewportPanelControllerProvider.notifier)
        .setActiveTab(ViewportTabId.composition1);

    expect(
      container.read(viewportPanelControllerProvider).activeTab,
      ViewportTabId.composition1,
    );
  });
}
