import 'package:animation_app/features/toolbar/data/toolbar_repository.dart';
import 'package:animation_app/features/toolbar/domain/color_state.dart';
import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:animation_app/features/toolbar/domain/toolbar_state.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

part 'toolbar_controller.g.dart';

@Riverpod(keepAlive: true)
class ToolbarController extends _$ToolbarController {
  ToolbarRepository get _repository => ref.watch(toolbarRepositoryProvider);

  @override
  ToolbarState build() => _repository.initialState();

  void selectTool(ToolId tool) {
    _update(_repository.selectTool(state, tool));
  }

  void setActiveSlot(ColorSlot slot) {
    _update(_repository.setActiveSlot(state, slot));
  }

  void setSlotColor(
    ColorSlot slot,
    ColorDerivative color, {
    bool commit = false,
  }) {
    _update(_repository.setSlotColor(state, slot, color, commit: commit));
  }

  void applyToActiveSlot(ColorDerivative color, {bool commit = true}) {
    _update(_repository.applyToActiveSlot(state, color, commit: commit));
  }

  void swapPrimarySecondary() {
    _update(_repository.swapPrimarySecondary(state));
  }

  void _update(ToolbarState next) {
    if (identical(next, state)) {
      return;
    }
    state = next;
  }
}
