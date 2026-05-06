import 'package:animation_app/features/viewport/application/viewport_panel_state.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

final viewportPanelControllerProvider =
    NotifierProvider<ViewportPanelController, ViewportPanelState>(
      ViewportPanelController.new,
    );

class ViewportPanelController extends Notifier<ViewportPanelState> {
  @override
  ViewportPanelState build() => ViewportPanelState.initial();

  void setActiveTab(ViewportTabId tab) {
    if (state.activeTab == tab) {
      return;
    }
    state = state.copyWith(activeTab: tab);
  }
}
