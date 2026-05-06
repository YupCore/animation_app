import 'package:animation_app/features/media/domain/media_panel_state.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'media_panel_repository.g.dart';

@Riverpod(keepAlive: true)
MediaPanelRepository mediaPanelRepository(Ref ref) =>
    const InMemoryMediaPanelRepository();

abstract interface class MediaPanelRepository {
  MediaPanelState initialState();

  MediaPanelState setActiveTab(MediaPanelState current, MediaPanelTab tab);
}

class InMemoryMediaPanelRepository implements MediaPanelRepository {
  const InMemoryMediaPanelRepository();

  @override
  MediaPanelState initialState() => MediaPanelState.initial();

  @override
  MediaPanelState setActiveTab(MediaPanelState current, MediaPanelTab tab) {
    if (current.activeTab == tab) {
      return current;
    }
    return current.copyWith(activeTab: tab);
  }
}

