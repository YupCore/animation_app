import 'package:flutter/foundation.dart' show ValueListenable;
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_area_drop_target.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_command_strip.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_graph_viewport_controller.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_scroller.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter/gestures.dart';
import 'package:flutter/widgets.dart' as widgets;
import 'package:shadcn_flutter/shadcn_flutter.dart' hide IconButton;

class TimelineArea extends StatelessWidget {
  const TimelineArea({
    required this.verticalScrollController,
    required this.horizontalScrollController,
    required this.searchQueryListenable,
    required this.graphViewportController,
    this.onPointerSignal,
    super.key,
  });

  final widgets.ScrollController verticalScrollController;
  final widgets.ScrollController horizontalScrollController;
  final ValueListenable<String> searchQueryListenable;
  final TimelineGraphViewportController graphViewportController;
  final void Function(PointerSignalEvent event)? onPointerSignal;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return TimelineAreaCompositionDropTarget(
      child: ColoredBox(
        color: colors.timeline,
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            SizedBox(
              height: AppDims.timelineCommandBarHeight,
              child: Padding(
                padding: EdgeInsets.fromLTRB(8, 4, 8, 4),
                child: TimelineCommandStrip(
                  graphViewportController: graphViewportController,
                ),
              ),
            ),
            Expanded(
              child: ValueListenableBuilder<String>(
                valueListenable: searchQueryListenable,
                builder: (context, searchQuery, _) => TimelineScroller(
                  verticalScrollController: verticalScrollController,
                  horizontalScrollController: horizontalScrollController,
                  searchQuery: searchQuery,
                  graphViewportController: graphViewportController,
                  onPointerSignal: onPointerSignal,
                ),
              ),
            ),
          ],
        ),
      ),
    );
  }
}
