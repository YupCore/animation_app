import 'package:animation_app/features/toolbar/domain/color_state.dart';
import 'package:animation_app/features/toolbar/domain/editor_color.dart';
import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:animation_app/features/toolbar/domain/toolbar_state.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'toolbar_controller.g.dart';

@Riverpod(keepAlive: true)
class ToolbarController extends _$ToolbarController {
  static const _historyCapacity = 12;

  @override
  ToolbarState build() => ToolbarState.initial();

  void selectTool(ToolId tool) {
    if (state.selectedTool == tool) {
      return;
    }
    state = state.copyWith(selectedTool: tool);
  }

  void setActiveSlot(ColorSlot slot) {
    if (state.activeSlot == slot) {
      return;
    }
    state = state.copyWith(activeSlot: slot);
  }

  void setSlotColor(
    ColorSlot slot,
    EditorColor color, {
    bool commit = false,
  }) {
    final previous = slot == ColorSlot.primary ? state.primary : state.secondary;
    if (previous == color) {
      if (!commit) {
        return;
      }
      final updatedHistory = _pushHistory(state.lastUsed, color);
      if (!identical(updatedHistory, state.lastUsed)) {
        state = state.copyWith(lastUsed: updatedHistory);
      }
      return;
    }

    final nextState = state.copyWith(
      primary: slot == ColorSlot.primary ? color : state.primary,
      secondary: slot == ColorSlot.secondary ? color : state.secondary,
    );

    if (!commit) {
      state = nextState;
      return;
    }

    state = nextState.copyWith(lastUsed: _pushHistory(nextState.lastUsed, color));
  }

  void applyToActiveSlot(EditorColor color, {bool commit = true}) {
    setSlotColor(state.activeSlot, color, commit: commit);
  }

  void swapPrimarySecondary() {
    if (state.primary == state.secondary) {
      return;
    }
    state = state.copyWith(primary: state.secondary, secondary: state.primary);
  }

  List<EditorColor> _pushHistory(
    List<EditorColor> current,
    EditorColor color,
  ) {
    final colorArgb = color.argb;

    if (current.isNotEmpty && current.first.argb == colorArgb) {
      return current;
    }

    final next = List<EditorColor>.from(current)
      ..removeWhere((c) => c.argb == colorArgb)
      ..insert(0, color);

    if (next.length > _historyCapacity) {
      next.removeRange(_historyCapacity, next.length);
    }
    return List.unmodifiable(next);
  }
}
