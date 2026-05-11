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

  void syncToolbarFromBrushColor(BrushColor color) {
    int channel(double value) => (value.clamp(0.0, 1.0) * 255).round();
    final editorColor = EditorColor(
      (channel(color.a) << 24) |
          (channel(color.r) << 16) |
          (channel(color.g) << 8) |
          channel(color.b),
    );
    final slot = _ref.read(toolbarControllerProvider).activeSlot;
    _ref
        .read(toolbarControllerProvider.notifier)
        .setSlotColor(slot, editorColor, commit: true);
  }
}
