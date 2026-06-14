import 'dart:async';

import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/application/timeline_selection_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_selection_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/theme/icons.dart';
import 'package:animation_app/shared/ui/app_icon_button.dart';
import 'package:animation_app/shared/ui/drag_input_field.dart';
import 'package:animation_app/shared/ui/editor_switch.dart';
import 'package:animation_app/shared/ui/layer_transform_editor.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_svg/flutter_svg.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart'
    hide Column, Expanded, Row, Stack;

class AudioLayerPropertiesPanel extends ConsumerWidget {
  const AudioLayerPropertiesPanel({super.key, required this.layer});

  final EngineLayerSnapshot layer;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    final timelineState = ref.watch(timelinePanelControllerProvider);
    final selectionState = ref.watch(timelineSelectionControllerProvider);
    final projectSnapshot = ref.watch(
      engineServiceProvider.select((state) => state.projectSnapshot),
    );
    final groups =
        timelineState.animatedPropertyGroupsByLayerId[layer.id] ?? const [];
    final sampled = timelineSampleAudioLayerProperties(
      layer: layer,
      groups: groups,
      frameIndex: timelineState.activeFrame,
    );
    EngineImportedMediaSource? source;
    if (projectSnapshot != null) {
      for (final imported in projectSnapshot.importedMedia) {
        if (imported.sourceId == layer.audioSourceId) {
          source = imported;
          break;
        }
      }
    }
    final readOnly = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => timelineLayerIsEditLocked(state, layer),
      ),
    );

    return ColoredBox(
      color: colors.panel,
      child: SingleChildScrollView(
        key: const Key('audio-layer-properties-scroll'),
        padding: const EdgeInsets.all(AppDims.gapXl),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            _AudioLayerSummaryCard(layer: layer, source: source),
            const SizedBox(height: AppDims.gapLg),
            _AudioPropertyRow(
              key: ValueKey('audio-layer-gain-row-${layer.id}'),
              fieldKey: const Key('audio-layer-gain-field'),
              label: 'Gain',
              value: sampled.gain,
              min: 0,
              max: 4,
              step: 0.01,
              decimalPlaces: 2,
              suffix: 'x',
              readOnly: readOnly,
              propertyState: _audioPropertyState(
                groups: groups,
                selectionState: selectionState,
                layerId: layer.id,
                propertyId: TimelineAnimatedPropertyId.fromAudio(slotIndex: 0),
                activeFrame: timelineState.activeFrame,
              ),
              onSelectProperty: () => ref
                  .read(timelineSelectionControllerProvider.notifier)
                  .selectProperty(
                    layerId: layer.id,
                    propertyId: TimelineAnimatedPropertyId.fromAudio(
                      slotIndex: 0,
                    ),
                  ),
              onToggleAnimation: () {
                unawaited(
                  ref
                      .read(timelinePanelControllerProvider.notifier)
                      .toggleAnimatedPropertyForLayer(
                        layer: layer,
                        propertyId: TimelineAnimatedPropertyId.fromAudio(
                          slotIndex: 0,
                        ),
                      ),
                );
              },
              onToggleKeyframe: () {
                unawaited(
                  ref
                      .read(timelinePanelControllerProvider.notifier)
                      .togglePropertyKeyAtCurrentFrame(
                        layer: layer,
                        propertyId: TimelineAnimatedPropertyId.fromAudio(
                          slotIndex: 0,
                        ),
                      ),
                );
              },
              onPreviousKey: () {
                unawaited(
                  ref
                      .read(timelinePanelControllerProvider.notifier)
                      .jumpToPropertyKeyframe(
                        layerId: layer.id,
                        propertyId: TimelineAnimatedPropertyId.fromAudio(
                          slotIndex: 0,
                        ),
                        direction: -1,
                      ),
                );
              },
              onNextKey: () {
                unawaited(
                  ref
                      .read(timelinePanelControllerProvider.notifier)
                      .jumpToPropertyKeyframe(
                        layerId: layer.id,
                        propertyId: TimelineAnimatedPropertyId.fromAudio(
                          slotIndex: 0,
                        ),
                        direction: 1,
                      ),
                );
              },
              onCommit: (value) {
                return ref
                    .read(timelinePanelControllerProvider.notifier)
                    .setAudioLayerProperties(
                      layer,
                      properties: sampled.copyWith(gain: value),
                    );
              },
            ),
            const SizedBox(height: AppDims.gapMd),
            _AudioPropertyRow(
              key: ValueKey('audio-layer-pan-row-${layer.id}'),
              fieldKey: const Key('audio-layer-pan-field'),
              label: 'Pan',
              value: sampled.pan,
              min: -1,
              max: 1,
              step: 0.01,
              decimalPlaces: 2,
              readOnly: readOnly,
              propertyState: _audioPropertyState(
                groups: groups,
                selectionState: selectionState,
                layerId: layer.id,
                propertyId: TimelineAnimatedPropertyId.fromAudio(slotIndex: 1),
                activeFrame: timelineState.activeFrame,
              ),
              onSelectProperty: () => ref
                  .read(timelineSelectionControllerProvider.notifier)
                  .selectProperty(
                    layerId: layer.id,
                    propertyId: TimelineAnimatedPropertyId.fromAudio(
                      slotIndex: 1,
                    ),
                  ),
              onToggleAnimation: () {
                unawaited(
                  ref
                      .read(timelinePanelControllerProvider.notifier)
                      .toggleAnimatedPropertyForLayer(
                        layer: layer,
                        propertyId: TimelineAnimatedPropertyId.fromAudio(
                          slotIndex: 1,
                        ),
                      ),
                );
              },
              onToggleKeyframe: () {
                unawaited(
                  ref
                      .read(timelinePanelControllerProvider.notifier)
                      .togglePropertyKeyAtCurrentFrame(
                        layer: layer,
                        propertyId: TimelineAnimatedPropertyId.fromAudio(
                          slotIndex: 1,
                        ),
                      ),
                );
              },
              onPreviousKey: () {
                unawaited(
                  ref
                      .read(timelinePanelControllerProvider.notifier)
                      .jumpToPropertyKeyframe(
                        layerId: layer.id,
                        propertyId: TimelineAnimatedPropertyId.fromAudio(
                          slotIndex: 1,
                        ),
                        direction: -1,
                      ),
                );
              },
              onNextKey: () {
                unawaited(
                  ref
                      .read(timelinePanelControllerProvider.notifier)
                      .jumpToPropertyKeyframe(
                        layerId: layer.id,
                        propertyId: TimelineAnimatedPropertyId.fromAudio(
                          slotIndex: 1,
                        ),
                        direction: 1,
                      ),
                );
              },
              onCommit: (value) {
                return ref
                    .read(timelinePanelControllerProvider.notifier)
                    .setAudioLayerProperties(
                      layer,
                      properties: sampled.copyWith(pan: value),
                    );
              },
            ),
            const SizedBox(height: AppDims.gapLg),
            _AudioToggleRow(
              label: 'Muted',
              value: sampled.muted,
              enabled: !readOnly,
              onChanged: (value) {
                unawaited(
                  ref
                      .read(timelinePanelControllerProvider.notifier)
                      .setAudioLayerProperties(
                        layer,
                        properties: sampled.copyWith(muted: value),
                      ),
                );
              },
            ),
            const SizedBox(height: AppDims.gapSm),
            _AudioToggleRow(
              label: 'Solo',
              value: sampled.solo,
              enabled: !readOnly,
              onChanged: (value) {
                unawaited(
                  ref
                      .read(timelinePanelControllerProvider.notifier)
                      .setAudioLayerProperties(
                        layer,
                        properties: sampled.copyWith(solo: value),
                      ),
                );
              },
            ),
          ],
        ),
      ),
    );
  }
}

LayerTransformEditorPropertyState _audioPropertyState({
  required List<EngineAnimatedPropertyGroupSnapshot> groups,
  required TimelineSelectionState selectionState,
  required int layerId,
  required TimelineAnimatedPropertyId propertyId,
  required int activeFrame,
}) {
  final selected =
      selectionState.primaryProperty?.layerId == layerId &&
          selectionState.primaryProperty?.propertyId == propertyId ||
      selectionState.selectedProperties.contains(
        TimelineAnimatedPropertySelection(
          layerId: layerId,
          propertyId: propertyId,
        ),
      );
  return layerTransformEditorPropertyStateFromTimeline(
    groups: groups,
    propertyId: propertyId,
    activeFrame: activeFrame,
    selected: selected,
  );
}

class _AudioLayerSummaryCard extends StatelessWidget {
  const _AudioLayerSummaryCard({required this.layer, required this.source});

  final EngineLayerSnapshot layer;
  final EngineImportedMediaSource? source;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final sourceLabel = source?.displayName ?? layer.name;
    final durationText = source == null
        ? null
        : '${source!.audioSampleRate} Hz • ${source!.audioChannelCount} ch';
    return Container(
      key: const Key('audio-layer-summary-card'),
      padding: const EdgeInsets.all(AppDims.panelPadMd),
      decoration: BoxDecoration(
        color: colors.editorSectionSurface,
        borderRadius: BorderRadius.circular(AppDims.radius),
        border: Border.all(color: colors.editorControlBorder),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          Text('Audio Layer').small.foreground,
          const SizedBox(height: AppDims.gapSm),
          Text(sourceLabel).small.singleLine.ellipsis.foreground,
          if (durationText != null) ...[
            const SizedBox(height: 2),
            Text(durationText).xSmall.muted.singleLine.ellipsis,
          ],
          const SizedBox(height: AppDims.gapMd),
          Text(
            'Start ${layer.audioSourceStartSample} • Length ${layer.audioSourceLengthSamples == 0 ? 'Source' : layer.audioSourceLengthSamples}',
          ).xSmall.muted,
        ],
      ),
    );
  }
}

class _AudioPropertyRow extends StatefulWidget {
  const _AudioPropertyRow({
    required this.label,
    required this.value,
    required this.min,
    required this.max,
    required this.step,
    required this.decimalPlaces,
    required this.readOnly,
    required this.propertyState,
    required this.onSelectProperty,
    required this.onToggleAnimation,
    required this.onToggleKeyframe,
    required this.onPreviousKey,
    required this.onNextKey,
    required this.onCommit,
    this.fieldKey,
    this.suffix,
    super.key,
  });

  final String label;
  final double value;
  final double min;
  final double max;
  final double step;
  final int decimalPlaces;
  final bool readOnly;
  final LayerTransformEditorPropertyState propertyState;
  final VoidCallback onSelectProperty;
  final VoidCallback onToggleAnimation;
  final VoidCallback onToggleKeyframe;
  final VoidCallback onPreviousKey;
  final VoidCallback onNextKey;
  final Future<void> Function(double value) onCommit;
  final Key? fieldKey;
  final String? suffix;

  @override
  State<_AudioPropertyRow> createState() => _AudioPropertyRowState();
}

class _AudioPropertyRowState extends State<_AudioPropertyRow> {
  late final TextEditingController _controller;
  double? _draft;

  double get _effectiveValue => _draft ?? widget.value;

  @override
  void initState() {
    super.initState();
    _controller = TextEditingController(text: _format(widget.value));
  }

  @override
  void didUpdateWidget(covariant _AudioPropertyRow oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (_draft != null && (_draft! - widget.value).abs() < 0.000001) {
      _draft = null;
    }
    if (_draft == null && oldWidget.value != widget.value) {
      _controller.text = _format(widget.value);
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
    final selected = widget.propertyState.selected;
    return DecoratedBox(
      decoration: BoxDecoration(
        color: selected
            ? colors.primary.withValues(alpha: 0.08)
            : colors.editorSectionSurface,
        borderRadius: BorderRadius.circular(AppDims.radiusSm),
        border: Border.all(color: colors.editorControlBorder),
      ),
      child: Padding(
        padding: const EdgeInsets.all(AppDims.panelPad),
        child: Row(
          children: [
            AppSmallIconButton(
              key: Key('${widget.label}-toggle-animation'),
              selected: widget.propertyState.animated,
              enabled: !widget.readOnly,
              tooltip: widget.propertyState.animated
                  ? 'Disable animation'
                  : 'Enable animation',
              onPressed: widget.onToggleAnimation,
              background: AppSmallIconButtonBackground.filled,
              showBorder: true,
              iconSize: 11,
              child: SvgPicture.asset(
                CustomIcon.stopwatch,
                width: 11,
                height: 11,
                colorFilter: const ColorFilter.mode(
                  Color(0xFFFFFFFF),
                  BlendMode.srcIn,
                ),
              ),
            ),
            const SizedBox(width: 2),
            Visibility(
              visible: widget.propertyState.animated,
              maintainState: true,
              maintainAnimation: true,
              maintainSize: true,
              child: AppSmallIconButton(
                key: Key('${widget.label}-toggle-keyframe'),
                selected: widget.propertyState.keyAtCurrentFrame,
                enabled: !widget.readOnly,
                tooltip: widget.propertyState.keyAtCurrentFrame
                    ? 'Remove key at current frame'
                    : 'Add key at current frame',
                onPressed: widget.onToggleKeyframe,
                background: AppSmallIconButtonBackground.filled,
                showBorder: true,
                iconSize: 11,
                child: const Icon(LucideIcons.diamond, size: 11),
              ),
            ),
            const SizedBox(width: AppDims.gapMd),
            Expanded(
              child: GestureDetector(
                behavior: HitTestBehavior.opaque,
                onTap: widget.onSelectProperty,
                child: Text(widget.label).xSmall.foreground,
              ),
            ),
            SizedBox(
              width: 92,
              child: DragInputField(
                controller: _controller,
                fieldKey: widget.fieldKey,
                inlineEditing: true,
                enabled: !widget.readOnly,
                wholeNumbers: false,
                decimalPlaces: widget.decimalPlaces,
                min: widget.min,
                max: widget.max,
                step: widget.step,
                textAlign: TextAlign.right,
                onChanged: (text) {
                  final parsed = double.tryParse(text);
                  if (parsed == null) {
                    return;
                  }
                  _draft = parsed.clamp(widget.min, widget.max).toDouble();
                },
                onSubmitted: (text) async {
                  final parsed = double.tryParse(text);
                  if (parsed == null) {
                    _controller.text = _format(_effectiveValue);
                    return;
                  }
                  final value = parsed.clamp(widget.min, widget.max).toDouble();
                  _draft = value;
                  _controller.text = _format(value);
                  await widget.onCommit(value);
                },
              ),
            ),
            if (widget.suffix != null) ...[
              const SizedBox(width: 4),
              Text(widget.suffix!).xSmall.muted,
            ],
            const SizedBox(width: 6),
            AppSmallIconButton(
              enabled: widget.propertyState.canJumpToPreviousKey,
              onPressed: widget.onPreviousKey,
              iconSize: 12,
              child: const Icon(LucideIcons.chevronLeft, size: 12),
            ),
            const SizedBox(width: 2),
            AppSmallIconButton(
              enabled: widget.propertyState.canJumpToNextKey,
              onPressed: widget.onNextKey,
              iconSize: 12,
              child: const Icon(LucideIcons.chevronRight, size: 12),
            ),
          ],
        ),
      ),
    );
  }

  String _format(double value) {
    final fixed = value.toStringAsFixed(widget.decimalPlaces);
    return fixed.replaceFirst(RegExp(r'\.?0+$'), '');
  }
}

class _AudioToggleRow extends StatelessWidget {
  const _AudioToggleRow({
    required this.label,
    required this.value,
    required this.enabled,
    required this.onChanged,
  });

  final String label;
  final bool value;
  final bool enabled;
  final ValueChanged<bool> onChanged;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Container(
      padding: const EdgeInsets.symmetric(
        horizontal: AppDims.panelPad,
        vertical: AppDims.gapSm,
      ),
      decoration: BoxDecoration(
        color: colors.editorSectionSurface,
        borderRadius: BorderRadius.circular(AppDims.radiusSm),
        border: Border.all(color: colors.editorControlBorder),
      ),
      child: Row(
        children: [
          Expanded(child: Text(label).xSmall.foreground),
          EditorSwitch(value: value, enabled: enabled, onChanged: onChanged),
        ],
      ),
    );
  }
}
