import 'package:animation_app/theme/app_colors.dart';
import 'package:animation_app/theme/icons.dart';
import 'package:flutter/material.dart';
import 'package:flutter_svg/flutter_svg.dart';

class Track {
  final int index;
  final String name;
  const Track(this.index, this.name);
}

const tracks = [Track(1, '[WhiteSolid]'), Track(2, '[BlackSolid]')];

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
            child: Row(
              children: [
                SvgPicture.asset(CustomIcon.eye, width: 20),
                const SizedBox(width: 10),
                SvgPicture.asset(CustomIcon.soundSpeaker, width: 19),
                const SizedBox(width: 10),
                SvgPicture.asset(CustomIcon.lock, width: 11),
                const SizedBox(width: 10),
                const Text(
                  '#',
                  style: TextStyle(color: Colors.white, fontSize: 11),
                ),
                const SizedBox(width: 12),
                const Expanded(
                  child: Text(
                    'Layer Name',
                    style: TextStyle(color: Colors.white, fontSize: 11),
                  ),
                ),
                SizedBox(
                  width: 23,
                  child: SvgPicture.asset(CustomIcon.eye, width: 19),
                ),
                const SizedBox(width: 6),
                const SizedBox(width: 18),
                const SizedBox(width: 8),
                const SizedBox(
                  width: 65,
                  child: Text(
                    'Mode',
                    style: TextStyle(color: Colors.white, fontSize: 11),
                    textAlign: TextAlign.center,
                  ),
                ),
              ],
            ),
          ),
          // Track items
          Padding(
            padding: const EdgeInsets.only(left: 1, right: 1),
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
      height: 18,
      color: kBgTrackItem,
      padding: const EdgeInsets.symmetric(horizontal: 5),
      child: Row(
        children: [
          _IconBox(
            width: 21,
            child: SvgPicture.asset(CustomIcon.eye, width: 15),
          ),
          const SizedBox(width: 8),
          _IconBox(
            width: 23,
            child: SvgPicture.asset(CustomIcon.soundSpeaker, width: 17),
          ),
          const SizedBox(width: 6),
          _IconBox(
            width: 15,
            child: SvgPicture.asset(CustomIcon.lock, width: 14),
          ),
          const SizedBox(width: 10),
          SizedBox(
            width: 10,
            child: Text(
              '${track.index}',
              textAlign: TextAlign.center,
              style: const TextStyle(color: Colors.white, fontSize: 9),
            ),
          ),
          const SizedBox(width: 14),
          Expanded(
            child: Text(
              track.name,
              style: const TextStyle(color: Colors.white, fontSize: 11),
              overflow: TextOverflow.ellipsis,
            ),
          ),
          _IconBox(
            width: 23,
            child: SvgPicture.asset(CustomIcon.fx, width: 14),
          ),
          const SizedBox(width: 6),
          _IconBox(width: 18, child: const SizedBox()),
          const SizedBox(width: 8),
          Container(
            width: 65,
            height: 13,
            color: Colors.black,
            padding: const EdgeInsets.symmetric(horizontal: 3),
            child: const Row(
              mainAxisAlignment: MainAxisAlignment.spaceBetween,
              children: [
                Text(
                  'Normal',
                  style: TextStyle(color: Colors.white, fontSize: 9),
                ),
                Icon(Icons.keyboard_arrow_down, color: Colors.white, size: 10),
              ],
            ),
          ),
        ],
      ),
    );
  }
}

class _IconBox extends StatelessWidget {
  final double width;
  final Widget child;
  const _IconBox({required this.width, required this.child});

  @override
  Widget build(BuildContext context) {
    return Container(
      width: width,
      height: 16,
      color: const Color(0xFF0F0F0F),
      alignment: Alignment.center,
      child: child,
    );
  }
}
