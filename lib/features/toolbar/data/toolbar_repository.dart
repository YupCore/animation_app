import 'package:animation_app/features/toolbar/domain/color_state.dart';
import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:animation_app/features/toolbar/domain/toolbar_state.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

part 'toolbar_repository.g.dart';

@Riverpod(keepAlive: true)
ToolbarRepository toolbarRepository(Ref ref) =>
    const InMemoryToolbarRepository();

abstract interface class ToolbarRepository {
  ToolbarState initialState();

  ToolbarState selectTool(ToolbarState current, ToolId tool);

  ToolbarState setActiveSlot(ToolbarState current, ColorSlot slot);

  ToolbarState setSlotColor(
    ToolbarState current,
    ColorSlot slot,
    ColorDerivative color, {
    bool commit = false,
  });

  ToolbarState applyToActiveSlot(
    ToolbarState current,
    ColorDerivative color, {
    bool commit = true,
  });

  ToolbarState swapPrimarySecondary(ToolbarState current);
}

class InMemoryToolbarRepository implements ToolbarRepository {
  const InMemoryToolbarRepository();

  static const _historyCapacity = 12;

  @override
  ToolbarState initialState() => ToolbarState.initial();

  @override
  ToolbarState selectTool(ToolbarState current, ToolId tool) {
    if (current.selectedTool == tool) {
      return current;
    }
    return current.copyWith(selectedTool: tool);
  }

  @override
  ToolbarState setActiveSlot(ToolbarState current, ColorSlot slot) {
    if (current.activeSlot == slot) {
      return current;
    }
    return current.copyWith(activeSlot: slot);
  }

  @override
  ToolbarState setSlotColor(
    ToolbarState current,
    ColorSlot slot,
    ColorDerivative color, {
    bool commit = false,
  }) {
    final previous = slot == ColorSlot.primary
        ? current.primary
        : current.secondary;
    if (previous == color) {
      if (!commit) {
        return current;
      }

      final updatedHistory = _pushHistory(current.lastUsed, color);
      if (identical(updatedHistory, current.lastUsed)) {
        return current;
      }
      return current.copyWith(lastUsed: updatedHistory);
    }

    final nextState = current.copyWith(
      primary: slot == ColorSlot.primary ? color : current.primary,
      secondary: slot == ColorSlot.secondary ? color : current.secondary,
    );

    if (!commit) {
      return nextState;
    }

    return nextState.copyWith(
      lastUsed: _pushHistory(nextState.lastUsed, color),
    );
  }

  @override
  ToolbarState applyToActiveSlot(
    ToolbarState current,
    ColorDerivative color, {
    bool commit = true,
  }) {
    return setSlotColor(current, current.activeSlot, color, commit: commit);
  }

  @override
  ToolbarState swapPrimarySecondary(ToolbarState current) {
    if (current.primary == current.secondary) {
      return current;
    }

    return current.copyWith(
      primary: current.secondary,
      secondary: current.primary,
    );
  }

  List<ColorDerivative> _pushHistory(
    List<ColorDerivative> current,
    ColorDerivative color,
  ) {
    final colorArgb = color.toColor().toARGB32();

    if (current.isNotEmpty && current.first.toColor().toARGB32() == colorArgb) {
      return current;
    }

    final next = List<ColorDerivative>.from(current)
      ..removeWhere((c) => c.toColor().toARGB32() == colorArgb)
      ..insert(0, color);

    if (next.length > _historyCapacity) {
      next.removeRange(_historyCapacity, next.length);
    }
    return List.unmodifiable(next);
  }
}
