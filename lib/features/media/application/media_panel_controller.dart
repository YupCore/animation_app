import 'package:animation_app/features/media/domain/media_panel_state.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'media_panel_controller.g.dart';

@Riverpod(keepAlive: true)
class MediaPanelController extends _$MediaPanelController {
  @override
  MediaPanelState build() => MediaPanelState.initial();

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
