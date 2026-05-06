import 'package:animation_app/features/timeline/application/timeline_models.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/theme/icons.dart';
import 'package:animation_app/shared/ui/editor_icon_slot.dart';
import 'package:flutter_svg/flutter_svg.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class TrackNamesPanel extends ConsumerWidget {
  const TrackNamesPanel({super.key});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    final tracks = ref.watch(
      timelinePanelControllerProvider.select((state) => state.tracks),
    );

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

class TrackItem extends ConsumerWidget {
  final TimelineTrack track;
  const TrackItem({required this.track, super.key});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    final blendMode = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.blendModesByTrackId[track.id] ?? BlendModeId.normal,
      ),
    );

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
              '${track.index}',
              textAlign: TextAlign.center,
            ).xSmall.foreground),
          ),
          const SizedBox(width: 14),
          Expanded(
            child: (Text(
              track.name,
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
            child: Select<BlendModeId>(
              value: blendMode,
              constraints: const BoxConstraints(maxHeight: 14),
              padding: const EdgeInsets.symmetric(horizontal: 3),
              onChanged: (v) {
                if (v != null) {
                  ref
                      .read(timelinePanelControllerProvider.notifier)
                      .setBlendMode(track.id, v);
                }
              },
              itemBuilder: (context, value) =>
                  Text(value.label).xSmall.foreground,
              popup: SelectPopup(
                items: SelectItemList(
                  children: [
                    for (final mode in BlendModeId.values)
                      SelectItemButton(value: mode, child: Text(mode.label)),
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
