import 'dart:async';

import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_command_controls.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter/services.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' hide IconButton;

const Object _timelineExposurePopoverRegion = Object();
const Object _timelineOnionPopoverRegion = Object();
const Object _timelineRangePopoverRegion = Object();

class TimelineLayerRangePopoverButton extends StatelessWidget {
  const TimelineLayerRangePopoverButton({
    required this.layer,
    required this.durationFrames,
    super.key,
  });

  final EngineLayerSnapshot layer;
  final int durationFrames;

  @override
  Widget build(BuildContext context) {
    return TimelineCommandGroup(
      label: 'Layer',
      children: [
        TimelineTinyButton(
          key: ValueKey('timeline-layer-range-popover-${layer.id}'),
          label: 'Range',
          enabled: true,
          selected: false,
          onTap: () {
            unawaited(
              showPopover<void>(
                context: context,
                alignment: Alignment.topLeft,
                anchorAlignment: Alignment.bottomLeft,
                widthConstraint: PopoverConstraint.intrinsic,
                heightConstraint: PopoverConstraint.flexible,
                modal: false,
                regionGroupId: _timelineRangePopoverRegion,
                builder: (_) => TimelinePopoverPanel(
                  title: 'Layer Range',
                  child: _LayerRangeControls(
                    layer: layer,
                    durationFrames: durationFrames,
                    enabled: true,
                  ),
                ),
              ).future,
            );
          },
        ),
      ],
    );
  }
}

class TimelineExposurePopoverButton extends StatelessWidget {
  const TimelineExposurePopoverButton({
    required this.enabled,
    required this.rasterTimeline,
    super.key,
  });

  final bool enabled;
  final EngineRasterLayerTimelineSnapshot rasterTimeline;

  @override
  Widget build(BuildContext context) {
    return TimelineCommandGroup(
      label: 'Options',
      children: [
        TimelineTinyButton(
          key: const ValueKey('timeline-exposure-popover'),
          label: 'Exposure',
          enabled: enabled,
          selected: false,
          onTap: () {
            unawaited(
              showPopover<void>(
                context: context,
                alignment: Alignment.topLeft,
                anchorAlignment: Alignment.bottomLeft,
                widthConstraint: PopoverConstraint.intrinsic,
                heightConstraint: PopoverConstraint.flexible,
                modal: false,
                regionGroupId: _timelineExposurePopoverRegion,
                builder: (_) => _ExposureSettingsPopover(
                  layerId: rasterTimeline.layerId,
                  initialEnabled: enabled,
                  initialRasterTimeline: rasterTimeline,
                ),
              ).future,
            );
          },
        ),
      ],
    );
  }
}

class _ExposureSettingsPopover extends ConsumerWidget {
  const _ExposureSettingsPopover({
    required this.layerId,
    required this.initialEnabled,
    required this.initialRasterTimeline,
  });

  final int layerId;
  final bool initialEnabled;
  final EngineRasterLayerTimelineSnapshot initialRasterTimeline;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final timeline = ref.watch(
      timelinePanelControllerProvider.select((state) {
        final activeLayer = state.layers.where((layer) => layer.id == layerId);
        final activeRasterLayer =
            state.activeLayerId == layerId &&
            activeLayer.isNotEmpty &&
            activeLayer.first.kind == EngineLayerKind.raster;
        return (
          activeRasterLayer,
          state.rasterLayerTimelinesByLayerId[layerId],
        );
      }),
    );
    final rasterTimeline = timeline.$2 ?? initialRasterTimeline;
    final enabled = initialEnabled && timeline.$1 && timeline.$2 != null;
    final controller = ref.read(timelinePanelControllerProvider.notifier);
    return TimelinePopoverPanel(
      title: 'Exposure',
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        mainAxisSize: MainAxisSize.min,
        children: [
          const Text('New Drawing Behavior').xSmall.muted,
          const SizedBox(height: 4),
          Row(
            mainAxisSize: MainAxisSize.min,
            children: [
              TimelineModeButton(
                key: const ValueKey('timeline-creation-hold'),
                label: 'Hold Until Next',
                selected:
                    rasterTimeline.creationMode ==
                    EngineExposureCreationMode.holdUntilNext,
                enabled: enabled,
                onTap: () => controller.setExposureCreationMode(
                  EngineExposureCreationMode.holdUntilNext,
                ),
              ),
              TimelineModeButton(
                key: const ValueKey('timeline-creation-one'),
                label: 'One Frame',
                selected:
                    rasterTimeline.creationMode ==
                    EngineExposureCreationMode.singleFrame,
                enabled: enabled,
                onTap: () => controller.setExposureCreationMode(
                  EngineExposureCreationMode.singleFrame,
                ),
              ),
              TimelineModeButton(
                key: const ValueKey('timeline-creation-fixed'),
                label: 'Fixed N',
                selected:
                    rasterTimeline.creationMode ==
                    EngineExposureCreationMode.fixedExposure,
                enabled: enabled,
                onTap: () => controller.setExposureCreationMode(
                  EngineExposureCreationMode.fixedExposure,
                ),
              ),
              _FixedExposureLengthControl(
                key: const ValueKey('timeline-fixed-exposure-length'),
                value: rasterTimeline.fixedExposureLength,
                enabled: enabled,
              ),
            ],
          ),
          const SizedBox(height: 8),
          const Text('Before Start').xSmall.muted,
          const SizedBox(height: 4),
          _PrePostButtons(
            prefix: 'pre',
            selected: rasterTimeline.preBehavior,
            enabled: enabled,
            onSelected: controller.setPreBehavior,
          ),
          const SizedBox(height: 8),
          const Text('After End').xSmall.muted,
          const SizedBox(height: 4),
          _PrePostButtons(
            prefix: 'post',
            selected: rasterTimeline.postBehavior,
            enabled: enabled,
            onSelected: controller.setPostBehavior,
          ),
        ],
      ),
    );
  }
}

class _PrePostButtons extends StatelessWidget {
  const _PrePostButtons({
    required this.prefix,
    required this.selected,
    required this.enabled,
    required this.onSelected,
  });

  final String prefix;
  final EnginePrePostBehavior selected;
  final bool enabled;
  final Future<void> Function(EnginePrePostBehavior behavior) onSelected;

  @override
  Widget build(BuildContext context) {
    return Row(
      mainAxisSize: MainAxisSize.min,
      children: [
        _prePostButton('none', 'None', EnginePrePostBehavior.none),
        _prePostButton('hold', 'Hold', EnginePrePostBehavior.hold),
        _prePostButton('loop', 'Loop', EnginePrePostBehavior.loop),
        _prePostButton('pingpong', 'Ping-Pong', EnginePrePostBehavior.pingPong),
      ],
    );
  }

  Widget _prePostButton(
    String keySuffix,
    String label,
    EnginePrePostBehavior behavior,
  ) {
    return TimelineModeButton(
      key: ValueKey('timeline-$prefix-$keySuffix'),
      label: label,
      selected: selected == behavior,
      enabled: enabled,
      onTap: () => onSelected(behavior),
    );
  }
}

class TimelineOnionSkinHeaderControls extends ConsumerWidget {
  const TimelineOnionSkinHeaderControls({required this.onionSkin, super.key});

  final EngineOnionSkinSettingsSnapshot onionSkin;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final controller = ref.read(timelinePanelControllerProvider.notifier);
    return TimelineCommandGroup(
      label: 'Onion',
      children: [
        TimelineModeButton(
          key: const ValueKey('timeline-onion-toggle'),
          label: 'On',
          selected: onionSkin.enabled,
          enabled: true,
          onTap: () => controller.setOnionSkinEnabled(!onionSkin.enabled),
        ),
        TimelineTinyButton(
          key: const ValueKey('timeline-onion-popover'),
          label: 'P${onionSkin.previousCount} N${onionSkin.nextCount}',
          enabled: true,
          selected: false,
          onTap: () {
            unawaited(
              showPopover<void>(
                context: context,
                alignment: Alignment.topRight,
                anchorAlignment: Alignment.bottomRight,
                widthConstraint: PopoverConstraint.intrinsic,
                heightConstraint: PopoverConstraint.flexible,
                modal: false,
                regionGroupId: _timelineOnionPopoverRegion,
                builder: (_) => TimelinePopoverPanel(
                  title: 'Onion Skin',
                  child: const _OnionSkinControls(),
                ),
              ).future,
            );
          },
        ),
      ],
    );
  }
}

class TimelinePopoverPanel extends StatelessWidget {
  const TimelinePopoverPanel({
    required this.title,
    required this.child,
    super.key,
  });

  final String title;
  final Widget child;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return DecoratedBox(
      decoration: BoxDecoration(
        color: colors.panel,
        border: Border.all(color: colors.border),
        borderRadius: BorderRadius.circular(AppDims.radius),
      ),
      child: Padding(
        padding: const EdgeInsets.all(8),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          mainAxisSize: MainAxisSize.min,
          children: [
            Text(title).xSmall.foreground,
            const SizedBox(height: 7),
            child,
          ],
        ),
      ),
    );
  }
}

class _FixedExposureLengthControl extends ConsumerStatefulWidget {
  const _FixedExposureLengthControl({
    required this.value,
    required this.enabled,
    super.key,
  });

  final int value;
  final bool enabled;

  @override
  ConsumerState<_FixedExposureLengthControl> createState() =>
      _FixedExposureLengthControlState();
}

class _FixedExposureLengthControlState
    extends ConsumerState<_FixedExposureLengthControl> {
  late final TextEditingController _controller;

  @override
  void initState() {
    super.initState();
    _controller = TextEditingController(text: widget.value.toString());
  }

  @override
  void didUpdateWidget(covariant _FixedExposureLengthControl oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (widget.value != oldWidget.value &&
        _controller.text != widget.value.toString()) {
      _controller.text = widget.value.toString();
    }
  }

  @override
  void dispose() {
    _controller.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Padding(
      padding: const EdgeInsets.only(right: 2),
      child: SizedBox(
        width: 38,
        height: 20,
        child: TextField(
          key: const ValueKey('timeline-fixed-exposure-length-input'),
          controller: _controller,
          enabled: widget.enabled,
          filled: true,
          padding: const EdgeInsets.symmetric(horizontal: 5, vertical: 0),
          style: TextStyle(color: colors.foreground, fontSize: 10),
          keyboardType: TextInputType.number,
          inputFormatters: [FilteringTextInputFormatter.digitsOnly],
          onChanged: _commit,
        ),
      ),
    );
  }

  void _commit(String text) {
    final parsed = int.tryParse(text);
    if (parsed == null) {
      return;
    }
    final next = parsed.clamp(1, 999).toInt();
    unawaited(
      ref
          .read(timelinePanelControllerProvider.notifier)
          .setFixedExposureLength(next),
    );
  }
}

class _LayerRangeControls extends StatelessWidget {
  const _LayerRangeControls({
    required this.layer,
    required this.durationFrames,
    required this.enabled,
  });

  final EngineLayerSnapshot layer;
  final int durationFrames;
  final bool enabled;

  @override
  Widget build(BuildContext context) {
    final inFrame = layer.startFrame + 1;
    final outFrame = layer.endFrameExclusive;
    final length = layer.durationFrames;
    return Row(
      mainAxisSize: MainAxisSize.min,
      children: [
        _LayerRangeField(
          key: ValueKey('timeline-layer-range-in-${layer.id}'),
          label: 'Start',
          value: inFrame,
          enabled: enabled,
          onCommit: (value) {
            final nextStart = (value - 1).clamp(0, durationFrames - 1).toInt();
            final nextEnd = (nextStart + length).clamp(
              nextStart + 1,
              durationFrames,
            );
            return _setRange(context, nextStart, nextEnd.toInt());
          },
        ),
        _LayerRangeField(
          key: ValueKey('timeline-layer-range-out-${layer.id}'),
          label: 'End',
          value: outFrame,
          enabled: enabled,
          onCommit: (value) {
            final nextEnd = value
                .clamp(layer.startFrame + 1, durationFrames)
                .toInt();
            return _setRange(context, layer.startFrame, nextEnd);
          },
        ),
        _LayerRangeField(
          key: ValueKey('timeline-layer-range-len-${layer.id}'),
          label: 'Duration',
          value: length,
          enabled: enabled,
          onCommit: (value) {
            final nextLength = value
                .clamp(1, durationFrames - layer.startFrame)
                .toInt();
            return _setRange(
              context,
              layer.startFrame,
              layer.startFrame + nextLength,
            );
          },
        ),
      ],
    );
  }

  Future<void> _setRange(
    BuildContext context,
    int startFrame,
    int endFrameExclusive,
  ) {
    final container = ProviderScope.containerOf(context, listen: false);
    return container
        .read(timelinePanelControllerProvider.notifier)
        .setLayerFrameRange(
          layer,
          startFrame: startFrame,
          endFrameExclusive: endFrameExclusive,
        );
  }
}

class _LayerRangeField extends StatefulWidget {
  const _LayerRangeField({
    required this.label,
    required this.value,
    required this.enabled,
    required this.onCommit,
    super.key,
  });

  final String label;
  final int value;
  final bool enabled;
  final Future<void> Function(int value) onCommit;

  @override
  State<_LayerRangeField> createState() => _LayerRangeFieldState();
}

class _LayerRangeFieldState extends State<_LayerRangeField> {
  late final TextEditingController _controller;
  late final FocusNode _focusNode;
  bool _committing = false;

  @override
  void initState() {
    super.initState();
    _controller = TextEditingController(text: widget.value.toString());
    _focusNode = FocusNode(debugLabel: 'timeline_${widget.label}_field');
  }

  @override
  void didUpdateWidget(covariant _LayerRangeField oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (!_focusNode.hasFocus &&
        widget.value != oldWidget.value &&
        _controller.text != widget.value.toString()) {
      _controller.text = widget.value.toString();
    }
  }

  @override
  void dispose() {
    _controller.dispose();
    _focusNode.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Padding(
      padding: const EdgeInsets.only(right: 3),
      child: Row(
        mainAxisSize: MainAxisSize.min,
        children: [
          Padding(
            padding: const EdgeInsets.only(right: 2),
            child: Text(widget.label).xSmall.muted,
          ),
          SizedBox(
            width: 34,
            height: 20,
            child: Focus(
              focusNode: _focusNode,
              onFocusChange: (focused) {
                if (!focused) {
                  unawaited(_commit());
                }
              },
              child: TextField(
                controller: _controller,
                enabled: widget.enabled,
                filled: true,
                padding: const EdgeInsets.symmetric(horizontal: 5, vertical: 0),
                style: TextStyle(color: colors.foreground, fontSize: 10),
                keyboardType: TextInputType.number,
                inputFormatters: [FilteringTextInputFormatter.digitsOnly],
                onSubmitted: (_) => unawaited(_commit()),
              ),
            ),
          ),
        ],
      ),
    );
  }

  Future<void> _commit() async {
    if (_committing) {
      return;
    }
    final parsed = int.tryParse(_controller.text);
    if (parsed == null) {
      _controller.text = widget.value.toString();
      return;
    }
    if (parsed == widget.value) {
      return;
    }
    _committing = true;
    await widget.onCommit(parsed);
    _committing = false;
  }
}

class _OnionSkinControls extends ConsumerWidget {
  const _OnionSkinControls();

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final onionSkin = ref.watch(
      timelinePanelControllerProvider.select((state) => state.onionSkin),
    );
    final controller = ref.read(timelinePanelControllerProvider.notifier);
    return Row(
      mainAxisSize: MainAxisSize.min,
      children: [
        TimelineModeButton(
          key: const ValueKey('timeline-onion-toggle'),
          label: 'Onion',
          selected: onionSkin.enabled,
          enabled: true,
          onTap: () => controller.setOnionSkinEnabled(!onionSkin.enabled),
        ),
        TimelineModeButton(
          key: const ValueKey('timeline-onion-prev-count'),
          label: 'P${onionSkin.previousCount}',
          selected: false,
          enabled: true,
          onTap: () => controller.setOnionSkinPreviousCount(
            (onionSkin.previousCount + 1) % 5,
          ),
        ),
        TimelineModeButton(
          key: const ValueKey('timeline-onion-next-count'),
          label: 'N${onionSkin.nextCount}',
          selected: false,
          enabled: true,
          onTap: () =>
              controller.setOnionSkinNextCount((onionSkin.nextCount + 1) % 5),
        ),
        TimelineModeButton(
          key: const ValueKey('timeline-onion-sampling'),
          label: onionSkin.sampling == EngineOnionSkinSampling.byDistinctDrawing
              ? 'Distinct'
              : 'Frames',
          selected:
              onionSkin.sampling == EngineOnionSkinSampling.byDistinctDrawing,
          enabled: true,
          onTap: () => controller.setOnionSkinSampling(
            onionSkin.sampling == EngineOnionSkinSampling.byDistinctDrawing
                ? EngineOnionSkinSampling.byTimelineFrame
                : EngineOnionSkinSampling.byDistinctDrawing,
          ),
        ),
      ],
    );
  }
}
