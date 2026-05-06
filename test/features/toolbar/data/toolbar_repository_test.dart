import 'package:animation_app/features/toolbar/data/toolbar_repository.dart';
import 'package:animation_app/features/toolbar/domain/color_state.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

void main() {
  group('InMemoryToolbarRepository', () {
    const repository = InMemoryToolbarRepository();

    test('setSlotColor(commit=true) updates history with dedupe and cap', () {
      var state = repository.initialState();

      final c1 = ColorDerivative.fromColor(Colors.red);
      final c2 = ColorDerivative.fromColor(Colors.green);
      final c3 = ColorDerivative.fromColor(Colors.blue);

      state = repository.setSlotColor(
        state,
        ColorSlot.primary,
        c1,
        commit: true,
      );
      state = repository.setSlotColor(
        state,
        ColorSlot.primary,
        c2,
        commit: true,
      );
      state = repository.setSlotColor(
        state,
        ColorSlot.primary,
        c3,
        commit: true,
      );
      state = repository.setSlotColor(
        state,
        ColorSlot.primary,
        c2,
        commit: true,
      );

      expect(state.lastUsed.first, c2);
      expect(state.lastUsed.where((c) => c == c2).length, 1);

      for (var i = 0; i < 20; i++) {
        final v = (i * 13) % 255;
        state = repository.setSlotColor(
          state,
          ColorSlot.primary,
          ColorDerivative.fromColor(
            Color.fromARGB(255, v, (v + 20) % 255, (v + 40) % 255),
          ),
          commit: true,
        );
      }

      expect(state.lastUsed.length, 12);
    });

    test('commit after preview of same color still records history', () {
      var state = repository.initialState();
      final orange = ColorDerivative.fromColor(Colors.orange);

      state = repository.setSlotColor(
        state,
        ColorSlot.primary,
        orange,
        commit: false,
      );
      state = repository.setSlotColor(
        state,
        ColorSlot.primary,
        orange,
        commit: true,
      );

      expect(state.primary, orange);
      expect(state.lastUsed, isNotEmpty);
      expect(state.lastUsed.first, orange);
    });

    test('swapPrimarySecondary swaps colors', () {
      var state = repository.initialState();
      final red = ColorDerivative.fromColor(Colors.red);
      final blue = ColorDerivative.fromColor(Colors.blue);

      state = repository.setSlotColor(state, ColorSlot.primary, red);
      state = repository.setSlotColor(state, ColorSlot.secondary, blue);
      state = repository.swapPrimarySecondary(state);

      expect(state.primary, blue);
      expect(state.secondary, red);
    });
  });
}
