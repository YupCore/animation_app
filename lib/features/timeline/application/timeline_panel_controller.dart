import 'package:animation_app/features/timeline/data/timeline_repository.dart';
import 'package:animation_app/features/timeline/domain/timeline_models.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'timeline_panel_controller.g.dart';

@Riverpod(keepAlive: true)
class TimelinePanelController extends _$TimelinePanelController {
  TimelineRepository get _repository => ref.watch(timelineRepositoryProvider);

  @override
  TimelinePanelState build() => _repository.initialState();

  void setBlendMode(TrackId trackId, BlendModeId blendMode) {
    final next = _repository.setBlendMode(state, trackId, blendMode);
    if (identical(next, state)) {
      return;
    }
    state = next;
  }
}
