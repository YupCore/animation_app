import 'package:animation_app/features/timeline/presentation/timeline_area.dart';
import 'package:animation_app/features/timeline/presentation/track_names_panel.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class TimelinePanel extends StatelessWidget {
  const TimelinePanel({super.key});

  @override
  Widget build(BuildContext context) {
    return const SizedBox(
      height: 256,
      child: Row(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          SizedBox(width: 280, child: TrackNamesPanel()),
          Expanded(child: TimelineArea()),
        ],
      ),
    );
  }
}

