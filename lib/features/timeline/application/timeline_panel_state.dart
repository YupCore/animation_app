import 'package:animation_app/features/timeline/application/timeline_models.dart';

class TimelinePanelState {
  final List<TimelineTrack> tracks;
  final Map<TrackId, BlendModeId> blendModesByTrackId;

  const TimelinePanelState({
    required this.tracks,
    required this.blendModesByTrackId,
  });

  factory TimelinePanelState.initial() {
    final blendModesByTrackId = <TrackId, BlendModeId>{
      for (final track in timelineTracks) track.id: BlendModeId.normal,
    };
    return TimelinePanelState(
      tracks: List.unmodifiable(timelineTracks),
      blendModesByTrackId: Map.unmodifiable(blendModesByTrackId),
    );
  }

  TimelinePanelState copyWith({
    List<TimelineTrack>? tracks,
    Map<TrackId, BlendModeId>? blendModesByTrackId,
  }) {
    return TimelinePanelState(
      tracks: tracks ?? this.tracks,
      blendModesByTrackId: blendModesByTrackId ?? this.blendModesByTrackId,
    );
  }
}
