import 'package:animation_app/theme/app_colors.dart';
import 'package:flutter/material.dart';

class Track {
  final int index;
  final String name;
  const Track(this.index, this.name);
}

const tracks = [
  Track(1, '[WhiteSolid]'),
  Track(2, '[BlackSolid]'),
];

class TrackNamesPanel extends StatelessWidget {
  const TrackNamesPanel({super.key});

  @override
  Widget build(BuildContext context) {
    return Container(
      decoration: const BoxDecoration(
        color: kBgTrackNames,
        border: Border(right: BorderSide(color: Colors.black)),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          // Timecode
          Container(
            height: 30,
            alignment: Alignment.center,
            child: const Text(
              '00:00:00:00',
              style: TextStyle(color: Colors.white, fontSize: 15),
            ),
          ),
          // Track header icons row
          Container(
            height: 20,
            color: kBgTracksHeader,
            padding: const EdgeInsets.symmetric(horizontal: 5),
            child: const Row(
              children: [
                Icon(Icons.visibility, size: 12, color: Colors.white),
                SizedBox(width: 4),
                Icon(Icons.headphones, size: 12, color: Colors.white),
                SizedBox(width: 4),
                Icon(Icons.lock_outline, size: 12, color: Colors.white),
                SizedBox(width: 6),
                Text('#', style: TextStyle(color: Colors.white, fontSize: 11)),
                SizedBox(width: 6),
                Expanded(
                  child: Text(
                    'Layer Name',
                    style: TextStyle(color: Colors.white, fontSize: 11),
                  ),
                ),
                Text(
                  'Mode',
                  style: TextStyle(color: Colors.white, fontSize: 11),
                ),
              ],
            ),
          ),
          // Track items
          Padding(
            padding: const EdgeInsets.only(top: 4, left: 1, right: 1),
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.stretch,
              children: tracks
                  .map(
                    (t) => Padding(
                      padding: const EdgeInsets.only(bottom: 4),
                      child: TrackItem(track: t),
                    ),
                  )
                  .toList(),
            ),
          ),
        ],
      ),
    );
  }
}

class TrackItem extends StatelessWidget {
  final Track track;
  const TrackItem({required this.track, super.key});

  @override
  Widget build(BuildContext context) {
    return Container(
      height: 22,
      color: kBgTrackItem,
      padding: const EdgeInsets.symmetric(horizontal: 5),
      child: Row(
        children: [
          const Icon(Icons.visibility, size: 12, color: Colors.white),
          const SizedBox(width: 3),
          const Icon(Icons.headphones, size: 12, color: Colors.white),
          const SizedBox(width: 3),
          const Icon(Icons.lock_outline, size: 12, color: Colors.white),
          const SizedBox(width: 5),
          SizedBox(
            width: 12,
            child: Text(
              '${track.index}',
              textAlign: TextAlign.center,
              style: const TextStyle(color: Colors.white, fontSize: 11),
            ),
          ),
          const SizedBox(width: 5),
          Expanded(
            child: Text(
              track.name,
              style: const TextStyle(color: Colors.white, fontSize: 11),
              overflow: TextOverflow.ellipsis,
            ),
          ),
          const Text(
            'fx',
            style: TextStyle(color: Colors.white, fontSize: 10),
          ),
          const SizedBox(width: 4),
          Container(
            width: 65,
            height: 14,
            color: Colors.black,
            padding: const EdgeInsets.symmetric(horizontal: 3),
            child: const Row(
              mainAxisAlignment: MainAxisAlignment.spaceBetween,
              children: [
                Text(
                  'Normal',
                  style: TextStyle(color: Colors.white, fontSize: 10),
                ),
                Icon(
                  Icons.keyboard_arrow_down,
                  color: Colors.white,
                  size: 12,
                ),
              ],
            ),
          ),
        ],
      ),
    );
  }
}
