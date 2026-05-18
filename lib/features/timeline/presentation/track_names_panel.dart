import 'dart:async';

import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/theme/icons.dart';
import 'package:animation_app/shared/ui/editor_icon_slot.dart';
import 'package:flutter_svg/flutter_svg.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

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
                Expanded(child: const Text('Layers').xSmall.foreground),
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
          const _TrackRowsColumn(),
        ],
      ),
    );
  }
}

class _TrackRowsColumn extends ConsumerWidget {
  const _TrackRowsColumn();

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final layers = ref.watch(
      timelinePanelControllerProvider.select((state) => state.layers),
    );
    if (layers.isEmpty) {
      return const Expanded(
        child: SizedBox(
          key: ValueKey('timeline-empty-layer-area'),
          width: double.infinity,
        ),
      );
    }

    return Padding(
      padding: const EdgeInsets.only(left: 1, right: 1),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          for (var index = 0; index < layers.length; index += 1)
            Padding(
              padding: EdgeInsets.only(
                bottom: index == layers.length - 1 ? 0 : 4,
              ),
              child: _TimelineLayerRow(layer: layers[index]),
            ),
        ],
      ),
    );
  }
}

class _TimelineLayerRow extends ConsumerStatefulWidget {
  const _TimelineLayerRow({required this.layer});

  final EngineLayerSnapshot layer;

  @override
  ConsumerState<_TimelineLayerRow> createState() => _TimelineLayerRowState();
}

class _TimelineLayerRowState extends ConsumerState<_TimelineLayerRow> {
  bool _hovered = false;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final active = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.activeLayerId == widget.layer.id,
      ),
    );
    final rowColor = active
        ? Color.lerp(colors.trackItem, colors.primary, 0.28)!
        : _hovered
        ? Color.lerp(colors.trackItem, colors.foreground, 0.06)!
        : colors.trackItem;

    return MouseRegion(
      onEnter: (_) => setState(() => _hovered = true),
      onExit: (_) => setState(() => _hovered = false),
      child: GestureDetector(
        key: ValueKey('timeline-layer-row-${widget.layer.id}'),
        behavior: HitTestBehavior.opaque,
        onTap: () {
          unawaited(
            ref
                .read(timelinePanelControllerProvider.notifier)
                .selectLayer(widget.layer),
          );
        },
        child: Container(
          height: AppDims.timelineTrackRowHeight,
          color: rowColor,
          padding: const EdgeInsets.symmetric(horizontal: AppDims.panelPad),
          child: Row(
            children: [
              _TimelineIconButton(
                key: ValueKey('timeline-layer-visibility-${widget.layer.id}'),
                width: 21,
                enabled: true,
                onTap: () {
                  unawaited(
                    ref
                        .read(timelinePanelControllerProvider.notifier)
                        .toggleLayerVisibility(widget.layer),
                  );
                },
                child: SvgPicture.asset(
                  widget.layer.visible
                      ? CustomIcon.eye
                      : CustomIcon.eyeHalfObscured,
                  width: 15,
                ),
              ),
              const SizedBox(width: AppDims.gapLg),
              _TimelineIconButton(
                width: 23,
                child: SvgPicture.asset(CustomIcon.soundSpeaker, width: 17),
              ),
              const SizedBox(width: AppDims.gapMd),
              _TimelineIconButton(
                width: 15,
                child: SvgPicture.asset(CustomIcon.lock, width: 14),
              ),
              const SizedBox(width: AppDims.gapXl),
              SizedBox(
                width: 10,
                child: (Text(
                  '${widget.layer.order + 1}',
                  textAlign: TextAlign.center,
                ).xSmall.foreground),
              ),
              const SizedBox(width: 14),
              Expanded(
                child: (Text(
                  widget.layer.name,
                  overflow: TextOverflow.ellipsis,
                ).xSmall.singleLine.ellipsis.foreground),
              ),
              _TimelineIconButton(
                key: ValueKey('timeline-layer-fx-${widget.layer.id}'),
                width: 23,
                child: SvgPicture.asset(
                  CustomIcon.fx,
                  width: 14,
                  colorFilter: ColorFilter.mode(
                    colors.mutedForeground.withValues(alpha: 0.5),
                    BlendMode.srcIn,
                  ),
                ),
              ),
              const SizedBox(width: AppDims.gapMd),
              SizedBox(
                width: AppDims.timelineBlendModeWidth,
                child: Text(
                  _layerKindLabel(widget.layer.kind),
                  overflow: TextOverflow.ellipsis,
                ).xSmall.singleLine.ellipsis.muted,
              ),
            ],
          ),
        ),
      ),
    );
  }
}

class _TimelineIconButton extends StatelessWidget {
  const _TimelineIconButton({
    required this.width,
    required this.child,
    this.enabled = false,
    this.onTap,
    super.key,
  });

  final double width;
  final Widget child;
  final bool enabled;
  final VoidCallback? onTap;

  @override
  Widget build(BuildContext context) {
    return GestureDetector(
      behavior: HitTestBehavior.opaque,
      onTap: enabled ? onTap : () {},
      child: EditorIconSlot(
        width: width,
        child: enabled ? child : Opacity(opacity: 0.55, child: child),
      ),
    );
  }
}

String _layerKindLabel(EngineLayerKind kind) {
  return switch (kind) {
    EngineLayerKind.raster => 'Normal',
    EngineLayerKind.composition => 'Comp',
  };
}
