import 'package:animation_app/features/right_panel/application/right_panel_brush_controller.dart';
import 'package:animation_app/features/toolbar/application/toolbar_controller.dart';
import 'package:animation_app/features/toolbar/domain/color_state.dart';
import 'package:animation_app/features/toolbar/domain/editor_color.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

final editorColorCoordinatorProvider = Provider<EditorColorCoordinator>(
  EditorColorCoordinator.new,
);

class EditorColorCoordinator {
  EditorColorCoordinator(this._ref);

  final Ref _ref;

  Future<void> commitToolbarSlotColor(
    ColorSlot slot,
    EditorColor color, {
    bool commit = true,
  }) async {
    _ref
        .read(toolbarControllerProvider.notifier)
        .setSlotColor(slot, color, commit: commit);
    if (!commit || slot != ColorSlot.primary) {
      return;
    }
    await _ref
        .read(rightPanelBrushControllerProvider.notifier)
        .syncPrimaryColor(color);
  }

  Future<void> commitToolbarActiveSlotColor(
    EditorColor color, {
    bool commit = true,
  }) {
    final slot = _ref.read(toolbarControllerProvider).activeSlot;
    return commitToolbarSlotColor(slot, color, commit: commit);
  }

  Future<void> swapToolbarPrimarySecondary() async {
    final toolbar = _ref.read(toolbarControllerProvider);
    if (toolbar.primary == toolbar.secondary) {
      return;
    }
    final nextPrimary = toolbar.secondary;
    _ref.read(toolbarControllerProvider.notifier).swapPrimarySecondary();
    await _ref
        .read(rightPanelBrushControllerProvider.notifier)
        .syncPrimaryColor(nextPrimary);
  }

  Future<void> commitBrushColor(BrushColor color) async {
    await _ref
        .read(rightPanelBrushControllerProvider.notifier)
        .updateSetting((settings) => settings.copyWith(color: color));
    _ref
        .read(toolbarControllerProvider.notifier)
        .setSlotColor(ColorSlot.primary, _toEditorColor(color), commit: true);
  }

  EditorColor _toEditorColor(BrushColor color) {
    int toByte(double channel) =>
        (channel.clamp(0.0, 1.0) * 255.0).round().clamp(0, 255).toInt();

    final a = toByte(color.a);
    final r = toByte(color.r);
    final g = toByte(color.g);
    final b = toByte(color.b);
    return EditorColor((a << 24) | (r << 16) | (g << 8) | b);
  }
}
