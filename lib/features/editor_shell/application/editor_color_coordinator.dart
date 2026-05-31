import 'package:animation_app/features/editor_shell/application/editor_history_controller.dart';
import 'package:animation_app/features/editor_shell/application/global_color_picker_client.dart';
import 'package:animation_app/features/editor_shell/domain/editor_history_models.dart';
import 'package:animation_app/features/right_panel/application/right_panel_brush_controller.dart';
import 'package:animation_app/features/toolbar/application/toolbar_controller.dart';
import 'package:animation_app/features/toolbar/domain/color_state.dart';
import 'package:animation_app/features/toolbar/domain/editor_color.dart';
import 'package:animation_app/shared/engine/bridge_transport_metrics.dart';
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
    if (!commit) {
      await applyToolbarSlotColor(slot, color, commit: false);
      return;
    }
    final toolbar = _ref.read(toolbarControllerProvider);
    final before = slot == ColorSlot.primary
        ? toolbar.primary
        : toolbar.secondary;
    if (before == color) {
      await applyToolbarSlotColor(slot, color, commit: true);
      return;
    }
    await applyToolbarSlotColor(slot, color, commit: true);
    _ref
        .read(editorHistoryControllerProvider.notifier)
        .recordApplied(
          CallbackHistoryCommand(
            label: 'Set Color',
            undo: (ref) => ref
                .read(editorColorCoordinatorProvider)
                .applyToolbarSlotColor(slot, before, commit: true),
            redo: (ref) => ref
                .read(editorColorCoordinatorProvider)
                .applyToolbarSlotColor(slot, color, commit: true),
          ),
        );
  }

  Future<void> applyToolbarSlotColor(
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
        .syncPrimaryColorRaw(color);
  }

  Future<void> commitToolbarActiveSlotColor(
    EditorColor color, {
    bool commit = true,
  }) {
    final slot = _ref.read(toolbarControllerProvider).activeSlot;
    return commitToolbarSlotColor(slot, color, commit: commit);
  }

  Future<EditorColor?> pickGlobalPrimaryColor() async {
    _debugLog('primary pick start');
    final color = await _ref
        .read(globalColorPickerClientProvider)
        .pickGlobalColor();
    if (color == null) {
      _debugLog('primary pick returned null/cancelled');
      return null;
    }
    _debugLog(
      'primary pick returned argb=0x${color.argb.toRadixString(16).padLeft(8, '0')}',
    );
    await commitGlobalPickedPrimaryColor(color);
    _debugLog('primary pick committed toolbar/brush');
    return color;
  }

  Future<void> commitGlobalPickedPrimaryColor(EditorColor color) {
    return commitToolbarSlotColor(ColorSlot.primary, color, commit: true);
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
        .syncPrimaryColorRaw(nextPrimary);
    _ref
        .read(editorHistoryControllerProvider.notifier)
        .recordApplied(
          CallbackHistoryCommand(
            label: 'Swap Colors',
            undo: (ref) => ref
                .read(editorColorCoordinatorProvider)
                .applyToolbarColorSwap(),
            redo: (ref) => ref
                .read(editorColorCoordinatorProvider)
                .applyToolbarColorSwap(),
          ),
        );
  }

  Future<void> applyToolbarColorSwap() async {
    final toolbar = _ref.read(toolbarControllerProvider);
    if (toolbar.primary == toolbar.secondary) {
      return;
    }
    final nextPrimary = toolbar.secondary;
    _ref.read(toolbarControllerProvider.notifier).swapPrimarySecondary();
    await _ref
        .read(rightPanelBrushControllerProvider.notifier)
        .syncPrimaryColorRaw(nextPrimary);
  }

  Future<void> commitBrushColor(BrushColor color) async {
    final beforeBrush = _ref.read(rightPanelBrushControllerProvider).settings;
    final beforeToolbar = _ref.read(toolbarControllerProvider).primary;
    await applyBrushColor(color);
    _ref
        .read(editorHistoryControllerProvider.notifier)
        .recordApplied(
          CallbackHistoryCommand(
            label: 'Brush Color',
            undo: (ref) => ref
                .read(editorColorCoordinatorProvider)
                .applyBrushAndToolbarColor(beforeBrush, beforeToolbar),
            redo: (ref) =>
                ref.read(editorColorCoordinatorProvider).applyBrushColor(color),
          ),
        );
  }

  Future<void> applyBrushColor(BrushColor color) async {
    await _ref
        .read(rightPanelBrushControllerProvider.notifier)
        .applySettingsRaw(
          _ref
              .read(rightPanelBrushControllerProvider)
              .settings
              .copyWith(color: color),
        );
    _ref
        .read(toolbarControllerProvider.notifier)
        .setSlotColor(ColorSlot.primary, _toEditorColor(color), commit: true);
  }

  Future<void> applyBrushAndToolbarColor(
    BrushSettings brushSettings,
    EditorColor toolbarColor,
  ) async {
    await _ref
        .read(rightPanelBrushControllerProvider.notifier)
        .applySettingsRaw(brushSettings);
    _ref
        .read(toolbarControllerProvider.notifier)
        .setSlotColor(ColorSlot.primary, toolbarColor, commit: true);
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

  void _debugLog(String message) {
    BridgeTransportMetrics.instance.recordDebug(
      'global_color_picker.color $message',
    );
  }
}
