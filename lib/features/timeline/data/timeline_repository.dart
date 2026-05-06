import 'package:animation_app/features/timeline/domain/timeline_models.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'timeline_repository.g.dart';

@Riverpod(keepAlive: true)
TimelineRepository timelineRepository(Ref ref) => const InMemoryTimelineRepository();

abstract interface class TimelineRepository {
  TimelinePanelState initialState();

  TimelinePanelState setBlendMode(
    TimelinePanelState current,
    TrackId trackId,
    BlendModeId blendMode,
  );
}

class InMemoryTimelineRepository implements TimelineRepository {
  const InMemoryTimelineRepository();

  @override
  TimelinePanelState initialState() => TimelinePanelState.initial();

  @override
  TimelinePanelState setBlendMode(
    TimelinePanelState current,
    TrackId trackId,
    BlendModeId blendMode,
  ) {
    final existing = current.blendModesByTrackId[trackId];
    if (existing == blendMode) {
      return current;
    }

    final updated = Map<TrackId, BlendModeId>.from(current.blendModesByTrackId)
      ..[trackId] = blendMode;

    return current.copyWith(blendModesByTrackId: Map.unmodifiable(updated));
  }
}

