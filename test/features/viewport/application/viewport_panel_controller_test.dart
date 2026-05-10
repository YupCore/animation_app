import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/features/viewport/domain/viewport_panel_state.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('ViewportPanelController sets active composition by id', () {
    final container = ProviderContainer.test();
    final notifier = container.read(viewportPanelControllerProvider.notifier);

    notifier.addComposition('Composition 2');
    notifier.setActiveComposition('comp-1');

    expect(
      container.read(viewportPanelControllerProvider).activeCompositionId,
      'comp-1',
    );
  });

  test('ViewportPanelController ignores unknown composition id', () {
    final container = ProviderContainer.test();
    final notifier = container.read(viewportPanelControllerProvider.notifier);
    final initial = container.read(viewportPanelControllerProvider);

    notifier.setActiveComposition('unknown-id');

    expect(
      container.read(viewportPanelControllerProvider).activeCompositionId,
      initial.activeCompositionId,
    );
  });

  test(
    'ViewportPanelController addComposition appends and selects new one',
    () {
      final container = ProviderContainer.test();
      final notifier = container.read(viewportPanelControllerProvider.notifier);

      notifier.addComposition('Composition 2');

      final state = container.read(viewportPanelControllerProvider);
      expect(state.compositions.length, 2);
      expect(state.activeComposition.title, 'Composition 2');
      expect(
        state.compositions.last,
        isA<ViewportComposition>().having((c) => c.id, 'id', 'comp-2'),
      );
    },
  );
}
