import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/theme/icons.dart';
import 'package:animation_app/shared/ui/editor_icon_slot.dart';
import 'package:flutter_svg/flutter_svg.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class Track {
  final int index;
  final String name;
  const Track(this.index, this.name);
}

const tracks = [Track(1, '[WhiteSolid]'), Track(2, '[BlackSolid]')];

const _blendModes = [
  'Normal',
  'Dissolve',
  'Darken',
  'Multiply',
  'Color Burn',
  'Lighten',
  'Screen',
  'Color Dodge',
  'Overlay',
  'Soft Light',
  'Hard Light',
  'Difference',
  'Exclusion',
  'Hue',
  'Saturation',
  'Color',
  'Luminosity',
];

class TrackNamesPanel extends StatelessWidget {
  const TrackNamesPanel({super.key});

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);

    return Container(
      decoration: BoxDecoration(
        color: colors.trackNames,
        border: Border(right: BorderSide(color: colors.border)),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          // Timecode
          Container(
            height: AppDims.timelineTimecodeHeight,
            alignment: Alignment.center,
            child: const Text('00:00:00:00').medium.small.foreground,
          ),
          // Track header icons row
          Container(
            height: AppDims.timelineTrackHeaderHeight,
            color: colors.tracksHeader,
            padding: const EdgeInsets.symmetric(horizontal: AppDims.panelPad),
            child: Row(
              children: [
                SvgPicture.asset(CustomIcon.eye, width: 20),
                const SizedBox(width: AppDims.gapXl),
                SvgPicture.asset(CustomIcon.soundSpeaker, width: 19),
                const SizedBox(width: AppDims.gapXl),
                SvgPicture.asset(CustomIcon.lock, width: 11),
                const SizedBox(width: AppDims.gapXl),
                const Text('#').xSmall.foreground,
                const SizedBox(width: AppDims.panelPadLg),
                Expanded(child: const Text('Layer Name').xSmall.foreground),
                SizedBox(
                  width: 23,
                  child: SvgPicture.asset(CustomIcon.fx, width: 19),
                ),
                const SizedBox(width: AppDims.gapMd),
                SizedBox(
                  width: AppDims.timelineBlendModeWidth,
                  child: const Text('Mode').xSmall.textCenter.foreground,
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

class TrackItem extends StatefulWidget {
  final Track track;
  const TrackItem({required this.track, super.key});

  @override
  State<TrackItem> createState() => _TrackItemState();
}

class _TrackItemState extends State<TrackItem> {
  String _blendMode = 'Normal';

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);

    return Container(
      height: AppDims.timelineTrackRowHeight,
      color: colors.trackItem,
      padding: const EdgeInsets.symmetric(horizontal: AppDims.panelPad),
      child: Row(
        children: [
          EditorIconSlot(
            width: 21,
            child: SvgPicture.asset(CustomIcon.eye, width: 15),
          ),
          const SizedBox(width: AppDims.gapLg),
          EditorIconSlot(
            width: 23,
            child: SvgPicture.asset(CustomIcon.soundSpeaker, width: 17),
          ),
          const SizedBox(width: AppDims.gapMd),
          EditorIconSlot(
            width: 15,
            child: SvgPicture.asset(CustomIcon.lock, width: 14),
          ),
          const SizedBox(width: AppDims.gapXl),
          SizedBox(
            width: 10,
            child: (Text(
              '${widget.track.index}',
              textAlign: TextAlign.center,
            ).xSmall.foreground),
          ),
          const SizedBox(width: 14),
          Expanded(
            child: (Text(
              widget.track.name,
              overflow: TextOverflow.ellipsis,
            ).xSmall.singleLine.ellipsis.foreground),
          ),
          EditorIconSlot(
            width: 23,
            child: SvgPicture.asset(CustomIcon.fx, width: 14),
          ),
          const SizedBox(width: AppDims.gapMd),
          SizedBox(
            width: AppDims.timelineBlendModeWidth,
            height: 14,
            child: Select<String>(
              value: _blendMode,
              constraints: const BoxConstraints(maxHeight: 14),
              padding: const EdgeInsets.symmetric(horizontal: 3),
              onChanged: (v) {
                if (v != null) setState(() => _blendMode = v);
              },
              itemBuilder: (context, value) => Text(value).xSmall.foreground,
              popup: SelectPopup(
                items: SelectItemList(
                  children: [
                    for (final mode in _blendModes)
                      SelectItemButton(value: mode, child: Text(mode)),
                  ],
                ),
              ).call,
            ),
          ),
        ],
      ),
    );
  }
}
