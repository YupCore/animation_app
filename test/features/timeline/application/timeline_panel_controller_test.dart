import 'package:animation_app/features/timeline/application/timeline_models.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('TimelinePanelController updates blend mode per track id', () {
    final container = ProviderContainer();
    addTearDown(container.dispose);

    final controller = container.read(timelinePanelControllerProvider.notifier);
    const trackId = TrackId(1);

    controller.setBlendMode(trackId, BlendModeId.overlay);

    final state = container.read(timelinePanelControllerProvider);
    expect(state.blendModesByTrackId[trackId], BlendModeId.overlay);
  });
}
