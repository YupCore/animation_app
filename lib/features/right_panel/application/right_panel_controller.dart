import 'package:animation_app/features/right_panel/domain/right_panel_state.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'right_panel_controller.g.dart';

@Riverpod(keepAlive: true)
class RightPanelController extends _$RightPanelController {
  @override
  RightPanelState build() => RightPanelState.initial();

  void setActiveTab(RightPanelTab tab) {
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
