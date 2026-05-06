import 'package:animation_app/features/media/application/media_panel_state.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

final mediaPanelControllerProvider =
    NotifierProvider<MediaPanelController, MediaPanelState>(
      MediaPanelController.new,
    );

class MediaPanelController extends Notifier<MediaPanelState> {
  @override
  MediaPanelState build() => MediaPanelState.initial();

  void setActiveTab(MediaPanelTab tab) {
    if (state.activeTab == tab) {
      return;
    }
    state = state.copyWith(activeTab: tab);
  }
}
