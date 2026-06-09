import 'dart:async';

import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart'
    hide Column, Expanded, IconButton, Row;

const double _graphPanelHeaderHeight = 28;

class TimelineGraphInspectorPanel extends ConsumerWidget {
  const TimelineGraphInspectorPanel({super.key});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final graphState = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => (
          state.layers,
          state.selectedProperty,
          state.selectedGraphChannel,
          state.selectedKeyframes,
          state.keyframeSelectionAnchor,
          state.animatedPropertyGroupsByLayerId,
        ),
      ),
    );
    final activeChannel = _resolveActiveChannel(
      layers: graphState.$1,
      selectedProperty: graphState.$2,
      selectedGraphChannel: graphState.$3,
      selectedKeyframes: graphState.$4,
      groupsByLayerId: graphState.$6,
    );
    final activeLayer = activeChannel == null
        ? null
        : _layerById(graphState.$1, activeChannel.layerId);
    final activeKeyframe = activeChannel == null
        ? null
        : _activeKeyframeForChannel(
            address: activeChannel,
            selectedKeyframes: graphState.$4,
            anchor: graphState.$5,
            groupsByLayerId: graphState.$6,
          );
    final colors = ColorScheme.of(context);
    return DecoratedBox(
      key: const ValueKey('timeline-graph-inspector-panel'),
      decoration: BoxDecoration(
        color: colors.panel,
        border: Border(left: BorderSide(color: colors.border)),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          const _TimelineGraphPanelHeader(label: 'Graph Inspector'),
          Expanded(
            child: SingleChildScrollView(
              padding: const EdgeInsets.fromLTRB(8, 8, 8, 12),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.stretch,
                children: [
                  _TimelineGraphInspectorSection(
                    title: 'Active Curve',
                    child: activeChannel == null || activeLayer == null
                        ? const _TimelineGraphInspectorEmpty(
                            message: 'Select a channel to inspect.',
                          )
                        : Column(
                            children: [
                              _TimelineGraphInspectorReadout(
                                label: 'Layer',
                                value: activeLayer.name,
                              ),
                              _TimelineGraphInspectorReadout(
                                label: 'Property',
                                value: activeChannel.propertyId.label,
                              ),
                              _TimelineGraphInspectorReadout(
                                label: 'Channel',
                                value: activeChannel.shortLabel,
                              ),
                              _TimelineGraphInspectorReadout(
                                label: 'Key Count',
                                value:
                                    '${_keyframesForChannel(activeChannel, graphState.$6).length}',
                              ),
                            ],
                          ),
                  ),
                  const SizedBox(height: 8),
                  _TimelineGraphInspectorSection(
                    title: 'Active Keyframe',
                    child: activeChannel == null || activeKeyframe == null
                        ? const _TimelineGraphInspectorEmpty(
                            message: 'No active keyframe on selected curve.',
                          )
                        : _TimelineGraphKeyframeEditor(
                            channelAddress: activeChannel,
                            keyframe: activeKeyframe,
                          ),
                  ),
                ],
              ),
            ),
          ),
        ],
      ),
    );
  }
}

class _TimelineGraphKeyframeEditor extends ConsumerWidget {
  const _TimelineGraphKeyframeEditor({
    required this.channelAddress,
    required this.keyframe,
  });

  final TimelineGraphChannelAddress channelAddress;
  final EngineAnimationKeyframeSnapshot keyframe;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final controller = ref.read(timelinePanelControllerProvider.notifier);
    final supportsTangents = _supportsTangents(keyframe.interpolation);
    return Column(
      children: [
        _TimelineGraphInspectorFieldRow(
          label: 'Interpolation',
          child: Select<EngineAnimationInterpolationMode>(
            key: const ValueKey('timeline-graph-keyframe-interpolation'),
            value: keyframe.interpolation,
            itemBuilder: (context, item) =>
                Text(_interpolationLabel(item)).small,
            onChanged: (next) {
              if (next == null) {
                return;
              }
              unawaited(
                controller.setInterpolationModeForSelectedKeyframes(next),
              );
            },
            popup: SelectPopup(
              items: SelectItemList(
                children: [
                  for (final item in EngineAnimationInterpolationMode.values)
                    SelectItemButton(
                      value: item,
                      child: Text(_interpolationLabel(item)).small,
                    ),
                ],
              ),
            ).call,
          ),
        ),
        _TimelineGraphInspectorFieldRow(
          label: 'Frame',
          child: _TimelineGraphNumberField(
            fieldKey: const ValueKey('timeline-graph-keyframe-frame-input'),
            enabled: true,
            value: keyframe.frameIndex.toDouble(),
            decimals: 0,
            onSubmitted: (next) {
              final nextFrame = next.round();
              final delta = nextFrame - keyframe.frameIndex;
              if (delta == 0) {
                return;
              }
              unawaited(
                controller.moveSelectedKeyframesByTimeUnits(
                  delta * engineAnimationTimeUnitsPerFrame,
                ),
              );
            },
          ),
        ),
        _TimelineGraphInspectorFieldRow(
          label: 'Value',
          child: _TimelineGraphNumberField(
            fieldKey: const ValueKey('timeline-graph-keyframe-value-input'),
            enabled: true,
            value: keyframe.value,
            decimals: 3,
            onSubmitted: (next) {
              final delta = next - keyframe.value;
              if (delta.abs() < 0.000001) {
                return;
              }
              unawaited(
                controller.transformSelectedGraphKeyframes(
                  valueDeltaByChannel: {channelAddress: delta},
                  timeDeltaUnits: 0,
                ),
              );
            },
          ),
        ),
        _TimelineGraphInspectorFieldRow(
          label: 'Left Handle',
          child: Select<EngineAnimationTangentMode>(
            key: const ValueKey('timeline-graph-left-tangent-mode'),
            value: keyframe.inTangentMode,
            itemBuilder: (context, item) => Text(_tangentModeLabel(item)).small,
            onChanged: !supportsTangents
                ? null
                : (next) {
                    if (next == null) {
                      return;
                    }
                    unawaited(
                      controller.setGraphKeyframeTangents(
                        channelAddress: channelAddress,
                        timeUnits: keyframe.timeUnits,
                        inTangentMode: next,
                        outTangentMode: keyframe.outTangentMode,
                        inTangentSlope: keyframe.inTangentSlope,
                        outTangentSlope: keyframe.outTangentSlope,
                      ),
                    );
                  },
            popup: SelectPopup(
              items: SelectItemList(
                children: [
                  for (final item in EngineAnimationTangentMode.values)
                    SelectItemButton(
                      value: item,
                      child: Text(_tangentModeLabel(item)).small,
                    ),
                ],
              ),
            ).call,
          ),
        ),
        _TimelineGraphInspectorFieldRow(
          label: 'Left Slope',
          child: _TimelineGraphNumberField(
            fieldKey: const ValueKey('timeline-graph-left-slope-input'),
            enabled: supportsTangents,
            value: keyframe.inTangentSlope,
            decimals: 3,
            onSubmitted: (next) => unawaited(
              controller.setGraphKeyframeTangents(
                channelAddress: channelAddress,
                timeUnits: keyframe.timeUnits,
                inTangentMode: keyframe.inTangentMode,
                outTangentMode: keyframe.outTangentMode,
                inTangentSlope: next,
                outTangentSlope: keyframe.outTangentSlope,
              ),
            ),
          ),
        ),
        _TimelineGraphInspectorFieldRow(
          label: 'Right Handle',
          child: Select<EngineAnimationTangentMode>(
            key: const ValueKey('timeline-graph-right-tangent-mode'),
            value: keyframe.outTangentMode,
            itemBuilder: (context, item) => Text(_tangentModeLabel(item)).small,
            onChanged: !supportsTangents
                ? null
                : (next) {
                    if (next == null) {
                      return;
                    }
                    unawaited(
                      controller.setGraphKeyframeTangents(
                        channelAddress: channelAddress,
                        timeUnits: keyframe.timeUnits,
                        inTangentMode: keyframe.inTangentMode,
                        outTangentMode: next,
                        inTangentSlope: keyframe.inTangentSlope,
                        outTangentSlope: keyframe.outTangentSlope,
                      ),
                    );
                  },
            popup: SelectPopup(
              items: SelectItemList(
                children: [
                  for (final item in EngineAnimationTangentMode.values)
                    SelectItemButton(
                      value: item,
                      child: Text(_tangentModeLabel(item)).small,
                    ),
                ],
              ),
            ).call,
          ),
        ),
        _TimelineGraphInspectorFieldRow(
          label: 'Right Slope',
          child: _TimelineGraphNumberField(
            fieldKey: const ValueKey('timeline-graph-right-slope-input'),
            enabled: supportsTangents,
            value: keyframe.outTangentSlope,
            decimals: 3,
            onSubmitted: (next) => unawaited(
              controller.setGraphKeyframeTangents(
                channelAddress: channelAddress,
                timeUnits: keyframe.timeUnits,
                inTangentMode: keyframe.inTangentMode,
                outTangentMode: keyframe.outTangentMode,
                inTangentSlope: keyframe.inTangentSlope,
                outTangentSlope: next,
              ),
            ),
          ),
        ),
      ],
    );
  }
}

class _TimelineGraphPanelHeader extends StatelessWidget {
  const _TimelineGraphPanelHeader({required this.label});

  final String label;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return DecoratedBox(
      decoration: BoxDecoration(
        color: colors.tracksHeader,
        border: Border(bottom: BorderSide(color: colors.border)),
      ),
      child: SizedBox(
        height: _graphPanelHeaderHeight,
        child: Padding(
          padding: const EdgeInsets.symmetric(horizontal: 8),
          child: Align(
            alignment: Alignment.centerLeft,
            child: Text(label).small.medium.foreground,
          ),
        ),
      ),
    );
  }
}

class _TimelineGraphInspectorSection extends StatelessWidget {
  const _TimelineGraphInspectorSection({
    required this.title,
    required this.child,
  });

  final String title;
  final Widget child;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return DecoratedBox(
      decoration: BoxDecoration(
        color: colors.editorControlSurface.withValues(alpha: 0.42),
        border: Border.all(color: colors.border),
        borderRadius: BorderRadius.circular(AppDims.radius),
      ),
      child: Padding(
        padding: const EdgeInsets.fromLTRB(8, 7, 8, 8),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            Text(title).xSmall.medium.foreground,
            const SizedBox(height: 7),
            child,
          ],
        ),
      ),
    );
  }
}

class _TimelineGraphInspectorReadout extends StatelessWidget {
  const _TimelineGraphInspectorReadout({
    required this.label,
    required this.value,
  });

  final String label;
  final String value;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Padding(
      padding: const EdgeInsets.only(bottom: 6),
      child: Row(
        children: [
          SizedBox(width: 62, child: Text(label).xSmall.muted),
          Expanded(
            child: Text(
              value,
              overflow: TextOverflow.ellipsis,
              style: TextStyle(color: colors.foreground, fontSize: 11),
            ),
          ),
        ],
      ),
    );
  }
}

class _TimelineGraphInspectorFieldRow extends StatelessWidget {
  const _TimelineGraphInspectorFieldRow({
    required this.label,
    required this.child,
  });

  final String label;
  final Widget child;

  @override
  Widget build(BuildContext context) {
    return Padding(
      padding: const EdgeInsets.only(bottom: 6),
      child: Row(
        crossAxisAlignment: CrossAxisAlignment.center,
        children: [
          SizedBox(width: 76, child: Text(label).xSmall.muted),
          Expanded(child: child),
        ],
      ),
    );
  }
}

class _TimelineGraphInspectorEmpty extends StatelessWidget {
  const _TimelineGraphInspectorEmpty({required this.message});

  final String message;

  @override
  Widget build(BuildContext context) {
    return Align(
      alignment: Alignment.centerLeft,
      child: Text(message).xSmall.muted,
    );
  }
}

class _TimelineGraphNumberField extends StatefulWidget {
  const _TimelineGraphNumberField({
    required this.value,
    required this.decimals,
    required this.enabled,
    required this.onSubmitted,
    this.fieldKey,
  });

  final double value;
  final int decimals;
  final bool enabled;
  final ValueChanged<double> onSubmitted;
  final Key? fieldKey;

  @override
  State<_TimelineGraphNumberField> createState() =>
      _TimelineGraphNumberFieldState();
}

class _TimelineGraphNumberFieldState extends State<_TimelineGraphNumberField> {
  late final TextEditingController _controller;
  late final FocusNode _focusNode;

  @override
  void initState() {
    super.initState();
    _controller = TextEditingController(text: _format(widget.value));
    _focusNode = FocusNode();
    _focusNode.addListener(_handleFocusChange);
  }

  @override
  void didUpdateWidget(covariant _TimelineGraphNumberField oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (!_focusNode.hasFocus && oldWidget.value != widget.value) {
      _controller.text = _format(widget.value);
    }
  }

  @override
  void dispose() {
    _focusNode
      ..removeListener(_handleFocusChange)
      ..dispose();
    _controller.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return TextField(
      key: widget.fieldKey,
      controller: _controller,
      focusNode: _focusNode,
      enabled: widget.enabled,
      filled: true,
      border: Border.all(color: colors.editorControlBorder),
      borderRadius: BorderRadius.circular(AppDims.radiusSm),
      padding: const EdgeInsets.fromLTRB(6, 3, 6, 3),
      style: TextStyle(color: colors.foreground, fontSize: 11),
      cursorColor: colors.primary,
      maxLines: 1,
      onSubmitted: (_) => _commit(),
    );
  }

  void _handleFocusChange() {
    if (_focusNode.hasFocus) {
      return;
    }
    _commit();
  }

  void _commit() {
    final parsed = double.tryParse(_controller.text.trim());
    if (parsed == null) {
      _controller.text = _format(widget.value);
      return;
    }
    widget.onSubmitted(parsed);
    _controller.text = _format(parsed);
  }

  String _format(double value) => value.toStringAsFixed(widget.decimals);
}

TimelineGraphChannelAddress? _resolveActiveChannel({
  required List<EngineLayerSnapshot> layers,
  required TimelineAnimatedPropertySelection? selectedProperty,
  required TimelineGraphChannelAddress? selectedGraphChannel,
  required Set<TimelineKeyframeSelection> selectedKeyframes,
  required Map<int, List<EngineAnimatedPropertyGroupSnapshot>> groupsByLayerId,
}) {
  if (selectedGraphChannel != null &&
      timelineGraphChannelExists(
        address: selectedGraphChannel,
        groupsByLayerId: groupsByLayerId,
      )) {
    return selectedGraphChannel;
  }
  if (selectedProperty != null) {
    final groups = groupsByLayerId[selectedProperty.layerId] ?? const [];
    final first = timelineFirstGraphChannelForProperty(
      layerId: selectedProperty.layerId,
      groups: groups,
      propertyId: selectedProperty.propertyId,
    );
    if (first != null) {
      return first;
    }
  }
  if (selectedKeyframes.isNotEmpty) {
    final firstSelection = selectedKeyframes.toList()
      ..sort((left, right) => left.timeUnits.compareTo(right.timeUnits));
    final selection = firstSelection.first;
    final groups = groupsByLayerId[selection.layerId] ?? const [];
    final first = timelineFirstGraphChannelForProperty(
      layerId: selection.layerId,
      groups: groups,
      propertyId: selection.propertyId,
    );
    if (first != null) {
      return first;
    }
  }
  for (final layer in layers) {
    final groups = groupsByLayerId[layer.id] ?? const [];
    for (final address in timelineGraphChannelAddresses(
      layerId: layer.id,
      groups: groups,
    )) {
      return address;
    }
  }
  return null;
}

EngineLayerSnapshot? _layerById(List<EngineLayerSnapshot> layers, int layerId) {
  for (final layer in layers) {
    if (layer.id == layerId) {
      return layer;
    }
  }
  return null;
}

List<EngineAnimationKeyframeSnapshot> _keyframesForChannel(
  TimelineGraphChannelAddress address,
  Map<int, List<EngineAnimatedPropertyGroupSnapshot>> groupsByLayerId,
) {
  final groups = groupsByLayerId[address.layerId] ?? const [];
  for (final channel in timelineChannelsForProperty(
    groups: groups,
    propertyId: address.propertyId,
  )) {
    if (channel.componentIndex == address.componentIndex) {
      return channel.keyframes;
    }
  }
  return const [];
}

EngineAnimationKeyframeSnapshot? _activeKeyframeForChannel({
  required TimelineGraphChannelAddress address,
  required Set<TimelineKeyframeSelection> selectedKeyframes,
  required TimelineKeyframeSelection? anchor,
  required Map<int, List<EngineAnimatedPropertyGroupSnapshot>> groupsByLayerId,
}) {
  final keyframes = _keyframesForChannel(address, groupsByLayerId);
  if (keyframes.isEmpty) {
    return null;
  }
  final orderedSelections = [
    ?anchor,
    ...selectedKeyframes.where((selection) => selection != anchor),
  ];
  for (final selection in orderedSelections) {
    if (selection.layerId != address.layerId ||
        selection.propertyId != address.propertyId) {
      continue;
    }
    for (final keyframe in keyframes) {
      if (keyframe.timeUnits == selection.timeUnits) {
        return keyframe;
      }
    }
  }
  return null;
}

bool _supportsTangents(EngineAnimationInterpolationMode interpolation) {
  return interpolation != EngineAnimationInterpolationMode.hold &&
      interpolation != EngineAnimationInterpolationMode.linear;
}

String _interpolationLabel(EngineAnimationInterpolationMode interpolation) {
  return switch (interpolation) {
    EngineAnimationInterpolationMode.hold => 'Hold',
    EngineAnimationInterpolationMode.linear => 'Linear',
    EngineAnimationInterpolationMode.autoBezier => 'Auto Bezier',
    EngineAnimationInterpolationMode.continuousBezier => 'Continuous Bezier',
    EngineAnimationInterpolationMode.manualBezier => 'Manual Bezier',
  };
}

String _tangentModeLabel(EngineAnimationTangentMode mode) {
  return switch (mode) {
    EngineAnimationTangentMode.auto => 'Auto',
    EngineAnimationTangentMode.continuous => 'Continuous',
    EngineAnimationTangentMode.manual => 'Manual',
  };
}
