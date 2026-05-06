import 'package:animation_app/features/timeline/data/timeline_repository.dart';
import 'package:animation_app/features/timeline/domain/timeline_models.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('InMemoryTimelineRepository updates blend mode for one track', () {
    const repository = InMemoryTimelineRepository();
    final state = repository.initialState();

    const trackId = TrackId(1);
    final next = repository.setBlendMode(state, trackId, BlendModeId.overlay);

    expect(next.blendModesByTrackId[trackId], BlendModeId.overlay);
    expect(next.blendModesByTrackId[const TrackId(2)], BlendModeId.normal);
  });
}

