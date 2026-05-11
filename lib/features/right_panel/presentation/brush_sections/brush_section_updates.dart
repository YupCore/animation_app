import 'package:animation_app/features/right_panel/application/right_panel_brush_controller.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_panel_section_descriptor.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

T brushPanelSelect<T>(
  BrushPanelContext ctx,
  T Function(BrushSettings settings) selector,
) {
  return ctx.ref.watch(
    rightPanelBrushControllerProvider.select(
      (state) => selector(state.settings),
    ),
  );
}

void brushPanelUpdate(
  BrushPanelContext ctx,
  BrushSettings Function(BrushSettings current) updater,
) {
  ctx.ref
      .read(rightPanelBrushControllerProvider.notifier)
      .updateSetting(updater, applyMode: BrushApplyMode.immediate);
}

void brushPanelUpdateDebounced(
  BrushPanelContext ctx,
  BrushSettings Function(BrushSettings current) updater,
) {
  ctx.ref
      .read(rightPanelBrushControllerProvider.notifier)
      .updateSetting(updater, applyMode: BrushApplyMode.debounced);
}
