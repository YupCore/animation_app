import 'package:animation_app/widgets/timeline/timeline_area.dart';
import 'package:animation_app/widgets/timeline/track_names_panel.dart';
import 'package:flutter/material.dart';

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
