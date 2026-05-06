import 'package:animation_app/features/toolbar/application/color_state.dart';
import 'package:animation_app/features/toolbar/application/toolbar_controller.dart';
import 'package:animation_app/features/toolbar/application/toolbar_models.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

void main() {
  group('ToolbarController', () {
    test('selectTool updates selected tool', () {
      final container = ProviderContainer();
      addTearDown(container.dispose);

      container.read(toolbarControllerProvider.notifier).selectTool(ToolId.brush);

      expect(container.read(toolbarControllerProvider).selectedTool, ToolId.brush);
    });

    test('swapPrimarySecondary swaps colors', () {
      final container = ProviderContainer();
      addTearDown(container.dispose);
      final controller = container.read(toolbarControllerProvider.notifier);

      final red = ColorDerivative.fromColor(Colors.red);
      final blue = ColorDerivative.fromColor(Colors.blue);
      controller.setSlotColor(ColorSlot.primary, red);
      controller.setSlotColor(ColorSlot.secondary, blue);

      controller.swapPrimarySecondary();
      final state = container.read(toolbarControllerProvider);

      expect(state.primary, blue);
      expect(state.secondary, red);
    });

    test('committed colors push history with dedup and cap', () {
      final container = ProviderContainer();
      addTearDown(container.dispose);
      final controller = container.read(toolbarControllerProvider.notifier);

      final c1 = ColorDerivative.fromColor(Colors.red);
      final c2 = ColorDerivative.fromColor(Colors.green);
      final c3 = ColorDerivative.fromColor(Colors.blue);

      controller.setSlotColor(ColorSlot.primary, c1, commit: true);
      controller.setSlotColor(ColorSlot.primary, c2, commit: true);
      controller.setSlotColor(ColorSlot.primary, c3, commit: true);
      controller.setSlotColor(ColorSlot.primary, c2, commit: true);

      final history = container.read(toolbarControllerProvider).lastUsed;
      expect(history.first, c2);
      expect(history.where((c) => c == c2).length, 1);

      for (var i = 0; i < 20; i++) {
        final v = (i * 11) % 255;
        controller.setSlotColor(
          ColorSlot.primary,
          ColorDerivative.fromColor(Color.fromARGB(255, v, (v + 20) % 255, (v + 40) % 255)),
          commit: true,
        );
      }

      expect(container.read(toolbarControllerProvider).lastUsed.length, 12);
    });
  });
}
