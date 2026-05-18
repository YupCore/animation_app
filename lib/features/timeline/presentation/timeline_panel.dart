import 'dart:async';

import 'package:animation_app/features/timeline/presentation/timeline_area.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/presentation/track_names_panel.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter/widgets.dart';

class TimelinePanel extends StatelessWidget {
  const TimelinePanel({super.key});

  @override
  Widget build(BuildContext context) {
    return const Stack(
      children: [
        Row(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            SizedBox(
              width: AppDims.timelineTrackNamesWidth,
              child: TrackNamesPanel(),
            ),
            Expanded(child: TimelineArea()),
          ],
        ),
        _TimelineRowsBootstrap(),
      ],
    );
  }
}

class _TimelineRowsBootstrap extends ConsumerStatefulWidget {
  const _TimelineRowsBootstrap();

  @override
  ConsumerState<_TimelineRowsBootstrap> createState() =>
      _TimelineRowsBootstrapState();
}

class _TimelineRowsBootstrapState
    extends ConsumerState<_TimelineRowsBootstrap> {
  bool _initialRefreshScheduled = false;

  @override
  Widget build(BuildContext context) {
    ref.listen<int>(
      viewportPanelControllerProvider.select(
        (state) => state.activeCompositionId,
      ),
      (previous, next) {
        if (previous != next) {
          _refreshForActiveComposition();
        }
      },
    );
    ref.listen<bool>(
      engineServiceProvider.select(
        (state) => state.initialized && state.projectReady,
      ),
      (previous, next) {
        if (next) {
          _refreshForActiveComposition();
        } else {
          ref.read(timelinePanelControllerProvider.notifier).clearLayers();
        }
      },
    );

    if (!_initialRefreshScheduled) {
      _initialRefreshScheduled = true;
      WidgetsBinding.instance.addPostFrameCallback((_) {
        if (!mounted) {
          return;
        }
        _refreshForActiveComposition();
      });
    }

    return const SizedBox.shrink();
  }

  void _refreshForActiveComposition() {
    unawaited(
      ref
          .read(timelinePanelControllerProvider.notifier)
          .refreshActiveCompositionLayers(),
    );
  }
}
