import 'package:animation_app/features/viewport/data/viewport_panel_repository.dart';
import 'package:animation_app/features/viewport/domain/viewport_panel_state.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'viewport_panel_controller.g.dart';

@Riverpod(keepAlive: true)
class ViewportPanelController extends _$ViewportPanelController {
  ViewportPanelRepository get _repository => ref.watch(viewportPanelRepositoryProvider);

  @override
  ViewportPanelState build() => _repository.initialState();

  void setActiveTab(ViewportTabId tab) {
    final next = _repository.setActiveTab(state, tab);
    if (identical(next, state)) {
      return;
    }
    state = next;
  }
}
