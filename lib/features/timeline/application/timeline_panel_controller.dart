import 'package:animation_app/features/timeline/application/timeline_models.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_state.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

final timelinePanelControllerProvider =
    NotifierProvider<TimelinePanelController, TimelinePanelState>(
      TimelinePanelController.new,
    );

class TimelinePanelController extends Notifier<TimelinePanelState> {
  @override
  TimelinePanelState build() => TimelinePanelState.initial();

  void setBlendMode(TrackId trackId, BlendModeId blendMode) {
    final current = state.blendModesByTrackId[trackId];
    if (current == blendMode) {
      return;
    }

    final updated = Map<TrackId, BlendModeId>.from(state.blendModesByTrackId)
      ..[trackId] = blendMode;

    state = state.copyWith(blendModesByTrackId: Map.unmodifiable(updated));
  }
}
