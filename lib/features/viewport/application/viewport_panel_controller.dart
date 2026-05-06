import 'package:animation_app/features/viewport/domain/viewport_panel_state.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'viewport_panel_controller.g.dart';

@Riverpod(keepAlive: true)
class ViewportPanelController extends _$ViewportPanelController {
  @override
  ViewportPanelState build() => ViewportPanelState.initial();

  void setActiveTab(ViewportTabId tab) {
    if (state.activeTab == tab) {
      return;
    }
    final next = state.copyWith(activeTab: tab);
    if (identical(next, state)) {
      return;
    }
    state = next;
  }
}
