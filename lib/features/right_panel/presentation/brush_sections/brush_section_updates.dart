import 'package:animation_app/features/right_panel/application/right_panel_brush_controller.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

T brushPanelSelect<T>(
  WidgetRef ref,
  T Function(BrushSettings settings) selector,
) {
  return ref.watch(
    rightPanelBrushControllerProvider.select(
      (state) => selector(state.settings),
    ),
  );
}

void brushPanelUpdate(
  WidgetRef ref,
  BrushSettings Function(BrushSettings current) updater,
) {
  ref
      .read(rightPanelBrushControllerProvider.notifier)
      .updateSetting(updater, applyMode: BrushApplyMode.immediate);
}

void brushPanelUpdateDebounced(
  WidgetRef ref,
  BrushSettings Function(BrushSettings current) updater,
) {
  ref
      .read(rightPanelBrushControllerProvider.notifier)
      .updateSetting(updater, applyMode: BrushApplyMode.debounced);
}
