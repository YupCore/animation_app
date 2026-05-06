import 'package:animation_app/features/media/data/media_panel_repository.dart';
import 'package:animation_app/features/media/domain/media_panel_state.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'media_panel_controller.g.dart';

@Riverpod(keepAlive: true)
class MediaPanelController extends _$MediaPanelController {
  MediaPanelRepository get _repository => ref.watch(mediaPanelRepositoryProvider);

  @override
  MediaPanelState build() => _repository.initialState();

  void setActiveTab(MediaPanelTab tab) {
    final next = _repository.setActiveTab(state, tab);
    if (identical(next, state)) {
      return;
    }
    state = next;
  }
}
