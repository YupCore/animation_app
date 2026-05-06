import 'package:animation_app/features/timeline/domain/timeline_models.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'timeline_panel_controller.g.dart';

@Riverpod(keepAlive: true)
class TimelinePanelController extends _$TimelinePanelController {
  @override
  TimelinePanelState build() => TimelinePanelState.initial();

  void setBlendMode(TrackId trackId, BlendModeId blendMode) {
    final existing = state.blendModesByTrackId[trackId];
    if (existing == blendMode) {
      return;
    }

    final updated = Map<TrackId, BlendModeId>.from(state.blendModesByTrackId)
      ..[trackId] = blendMode;
    final next = state.copyWith(blendModesByTrackId: Map.unmodifiable(updated));
    if (identical(next, state)) {
      return;
    }
    state = next;
  }
}
