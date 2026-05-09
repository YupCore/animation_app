import 'package:animation_app/features/right_panel/application/right_panel_brush_controller.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

void main() {
  test(
    'syncPrimaryColor updates local brush color even before engine init',
    () async {
      final container = ProviderContainer.test();
      addTearDown(container.dispose);

      final controller = container.read(
        rightPanelBrushControllerProvider.notifier,
      );
      final nextColor = ColorDerivative.fromColor(const Color(0xFF3366AA));

      await controller.syncPrimaryColor(nextColor);

      final state = container.read(rightPanelBrushControllerProvider);
      expect(state.settings.color.r, closeTo(0x33 / 255.0, 0.0001));
      expect(state.settings.color.g, closeTo(0x66 / 255.0, 0.0001));
      expect(state.settings.color.b, closeTo(0xAA / 255.0, 0.0001));
    },
  );
}
