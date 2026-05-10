import 'package:animation_app/features/viewport/domain/viewport_panel_state.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'viewport_panel_controller.g.dart';

@Riverpod(keepAlive: true)
class ViewportPanelController extends _$ViewportPanelController {
  @override
  ViewportPanelState build() => ViewportPanelState.initial();

  void setActiveComposition(String compositionId) {
    if (state.activeCompositionId == compositionId) {
      return;
    }
    if (!state.compositions.any(
      (composition) => composition.id == compositionId,
    )) {
      return;
    }
    final next = state.copyWith(activeCompositionId: compositionId);
    if (identical(next, state)) {
      return;
    }
    state = next;
  }

  void addComposition(String title) {
    final trimmedTitle = title.trim();
    if (trimmedTitle.isEmpty) {
      return;
    }
    final nextId = 'comp-${state.compositions.length + 1}';
    final nextCompositions = [
      ...state.compositions,
      ViewportComposition(id: nextId, title: trimmedTitle),
    ];
    state = state.copyWith(
      compositions: nextCompositions,
      activeCompositionId: nextId,
    );
  }
}
