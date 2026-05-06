import 'package:animation_app/features/timeline/presentation/timeline_area.dart';
import 'package:animation_app/features/timeline/presentation/track_names_panel.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class TimelinePanel extends StatelessWidget {
  const TimelinePanel({super.key});

  @override
  Widget build(BuildContext context) {
    return const SizedBox(
      height: AppDims.timelinePanelHeight,
      child: Row(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          SizedBox(
            width: AppDims.timelineTrackNamesWidth,
            child: TrackNamesPanel(),
          ),
          Expanded(child: TimelineArea()),
        ],
      ),
    );
  }
}
