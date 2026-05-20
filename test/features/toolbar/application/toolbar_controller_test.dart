import 'package:animation_app/features/toolbar/domain/color_state.dart';
import 'package:animation_app/features/toolbar/application/toolbar_controller.dart';
import 'package:animation_app/features/toolbar/domain/editor_color.dart';
import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

void main() {
  group('ToolbarController', () {
    test('selectTool updates selected tool', () {
      final container = ProviderContainer.test();

      container
          .read(toolbarControllerProvider.notifier)
          .selectTool(ToolId.brush);

      expect(
        container.read(toolbarControllerProvider).selectedTool,
        ToolId.brush,
      );
    });

    test('swapPrimarySecondary swaps colors', () {
      final container = ProviderContainer.test();
      final controller = container.read(toolbarControllerProvider.notifier);

      const red = EditorColor(0xFFFF0000);
      const blue = EditorColor(0xFF0000FF);
      controller.setSlotColor(ColorSlot.primary, red);
      controller.setSlotColor(ColorSlot.secondary, blue);

      controller.swapPrimarySecondary();
      final state = container.read(toolbarControllerProvider);

      expect(state.primary, blue);
      expect(state.secondary, red);
    });

    test('committed colors push history with dedup and cap', () {
      final container = ProviderContainer.test();
      final controller = container.read(toolbarControllerProvider.notifier);

      const c1 = EditorColor(0xFFFF0000);
      const c2 = EditorColor(0xFF00FF00);
      const c3 = EditorColor(0xFF0000FF);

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
          EditorColor(
            (0xFF << 24) |
                (v << 16) |
                (((v + 20) % 255) << 8) |
                ((v + 40) % 255),
          ),
          commit: true,
        );
      }

      expect(container.read(toolbarControllerProvider).lastUsed.length, 12);
    });

    test('commit after preview of same color still records history', () {
      final container = ProviderContainer.test();
      final controller = container.read(toolbarControllerProvider.notifier);

      const orange = EditorColor(0xFFFFA500);
      controller.setSlotColor(ColorSlot.primary, orange, commit: false);
      controller.setSlotColor(ColorSlot.primary, orange, commit: true);

      final state = container.read(toolbarControllerProvider);
      expect(state.primary, orange);
      expect(state.lastUsed, isNotEmpty);
      expect(state.lastUsed.first, orange);
    });
  });
}
