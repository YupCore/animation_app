import 'dart:async';

import 'package:animation_app/features/timeline/application/timeline_graph_controller.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/application/timeline_selection_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_curve_style.dart';
import 'package:animation_app/features/timeline/domain/timeline_graph_edit.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart'
    hide Column, Expanded, IconButton, Row;

const double _graphPanelHeaderHeight = 28;
const double _graphInspectorLabelWidth = 84;
const double _graphInspectorFieldGap = 8;
const double _graphInspectorFieldHeight = 24;

class TimelineGraphInspectorPanel extends ConsumerWidget {
  const TimelineGraphInspectorPanel({super.key});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final documentState = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => (
          state.layers,
          state.animatedPropertyGroupsByLayerId,
          state.softLockedLayerIds,
        ),
      ),
    );
    final selectionState = ref.watch(
      timelineSelectionControllerProvider.select(
        (state) => (
          state.primaryProperty,
          state.selectedProperties,
          state.selectedKeyframes,
          state.keyframeAnchor,
        ),
      ),
    );
    final activeCurve = ref.watch(timelineActiveGraphCurveProvider);
    final styleResolver = ref.watch(timelineGraphCurveStyleResolverProvider);
    final activeChannel = _resolveActiveChannel(
      layers: documentState.$1,
      selectedProperty: selectionState.$1,
      selectedGraphChannel: activeCurve,
      selectedKeyframes: selectionState.$3,
      groupsByLayerId: documentState.$2,
    );
    final lockedLayerIds = {
      for (final layer in documentState.$1)
        if (layer.locked ||
            documentState.$3.contains(timelineLayerLockKeyForLayer(layer)))
          layer.id,
    };
    final summary = _buildInspectorSummary(
      layers: documentState.$1,
      selectedProperty: selectionState.$1,
      selectedGraphProperties: selectionState.$2,
      activeChannel: activeChannel,
      selectedKeyframes: selectionState.$3,
      anchor: selectionState.$4,
      groupsByLayerId: documentState.$2,
      curveStyleResolver: styleResolver,
      lockedLayerIds: lockedLayerIds,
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
              padding: const EdgeInsets.fromLTRB(10, 10, 10, 12),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.stretch,
                children: [
                  _TimelineGraphSelectionSection(summary: summary),
                  const SizedBox(height: 8),
                  switch (summary.mode) {
                    _TimelineGraphInspectorMode.empty =>
                      const _TimelineGraphInspectorSection(
                        title: 'Keyframe',
                        child: _TimelineGraphInspectorEmpty(
                          message:
                              'Select a curve in graph view or dope sheet to start editing.',
                        ),
                      ),
                    _TimelineGraphInspectorMode.curveOnly =>
                      _TimelineGraphCurveOnlySection(summary: summary),
                    _TimelineGraphInspectorMode.singleKey => Column(
                      crossAxisAlignment: CrossAxisAlignment.stretch,
                      children: [
                        _TimelineGraphSingleKeySection(summary: summary),
                        if (summary.supportsTangents) ...[
                          const SizedBox(height: 8),
                          _TimelineGraphTangentsSection(summary: summary),
                        ],
                      ],
                    ),
                    _TimelineGraphInspectorMode.multiKeySingleChannel =>
                      _TimelineGraphBatchEditSection(
                        summary: summary,
                        allowValueOffset: true,
                      ),
                    _TimelineGraphInspectorMode.multiKeyMixed =>
                      _TimelineGraphBatchEditSection(
                        summary: summary,
                        allowValueOffset: false,
                      ),
                  },
                ],
              ),
            ),
          ),
        ],
      ),
    );
  }
}

class _TimelineGraphSelectionSection extends StatelessWidget {
  const _TimelineGraphSelectionSection({required this.summary});

  final _TimelineGraphInspectorSummary summary;

  @override
  Widget build(BuildContext context) {
    final selectionLabel = switch (summary.mode) {
      _TimelineGraphInspectorMode.empty => 'No curve selected',
      _TimelineGraphInspectorMode.curveOnly => 'Curve focus',
      _TimelineGraphInspectorMode.singleKey => 'Single key',
      _TimelineGraphInspectorMode.multiKeySingleChannel => 'Batch on curve',
      _TimelineGraphInspectorMode.multiKeyMixed => 'Mixed batch',
    };
    return _TimelineGraphInspectorSection(
      title: 'Selection',
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          if (summary.activeChannel != null) ...[
            _TimelineGraphCurveBadge(summary: summary),
            const SizedBox(height: 8),
          ],
          Wrap(
            spacing: 6,
            runSpacing: 6,
            children: [
              _TimelineGraphBadge(label: selectionLabel),
              _TimelineGraphBadge(label: summary.selectionCountLabel),
              if (summary.activeKeyframe != null)
                _TimelineGraphBadge(
                  label: _interpolationLabel(
                    summary.activeKeyframe!.interpolation,
                  ),
                ),
            ],
          ),
          const SizedBox(height: 8),
          if (summary.activeLayer != null)
            _TimelineGraphInspectorReadout(
              label: 'Layer',
              value: summary.activeLayer!.name,
            ),
          if (summary.activeChannel != null ||
              summary.activePropertyLabel != null)
            _TimelineGraphInspectorReadout(
              label: 'Property',
              value:
                  summary.activeChannel?.propertyId.label ??
                  summary.activePropertyLabel!,
            ),
          if (summary.activeChannel != null)
            _TimelineGraphInspectorReadout(
              label: 'Channel',
              value: summary.activeChannel!.shortLabel,
            ),
          if (summary.mode == _TimelineGraphInspectorMode.multiKeyMixed)
            _TimelineGraphInspectorReadout(
              label: 'Scope',
              value:
                  '${summary.selectedKeyCount} keys / ${summary.selectedChannelCount} channels / ${summary.selectedLayerCount} layers',
            )
          else if (summary.activeChannel != null)
            _TimelineGraphInspectorReadout(
              label: 'Curve Span',
              value: summary.curveSpanLabel,
            ),
          if (summary.mode == _TimelineGraphInspectorMode.empty)
            const Padding(
              padding: EdgeInsets.only(top: 2),
              child: _TimelineGraphHint(
                message:
                    'Select a property row, keyframe, or graph point to inspect it here.',
              ),
            ),
        ],
      ),
    );
  }
}

class _TimelineGraphCurveOnlySection extends StatelessWidget {
  const _TimelineGraphCurveOnlySection({required this.summary});

  final _TimelineGraphInspectorSummary summary;

  @override
  Widget build(BuildContext context) {
    return _TimelineGraphInspectorSection(
      title: 'Keyframe',
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          _TimelineGraphInspectorReadout(
            label: 'Channel',
            value:
                summary.activeChannel?.shortLabel ??
                summary.activePropertyLabel ??
                'No curve',
          ),
          _TimelineGraphInspectorReadout(
            label: 'Key Count',
            value: '${summary.keyframeCount}',
          ),
          _TimelineGraphInspectorReadout(
            label: 'Frame Span',
            value: summary.curveSpanLabel,
          ),
          const SizedBox(height: 2),
          const _TimelineGraphHint(
            message:
                'Select a keyframe in graph view or dope sheet to edit tangents.',
          ),
        ],
      ),
    );
  }
}

class _TimelineGraphSingleKeySection extends ConsumerWidget {
  const _TimelineGraphSingleKeySection({required this.summary});

  final _TimelineGraphInspectorSummary summary;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final graphController = ref.read(timelineGraphControllerProvider.notifier);
    final keyframe = summary.activeKeyframe!;
    final channelAddress = summary.activeChannel!;
    return _TimelineGraphInspectorSection(
      title: 'Keyframe',
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          _TimelineGraphInspectorFieldRow(
            label: 'Interpolation',
            child: _TimelineGraphInterpolationSelect(
              fieldKey: const ValueKey('timeline-graph-keyframe-interpolation'),
              value: keyframe.interpolation,
              enabled: !summary.locked,
              onChanged: (next) => unawaited(
                graphController.applyGraphEdit(
                  TimelineGraphEditTransaction(
                    selection: ref.read(timelineSelectionControllerProvider),
                    operation: TimelineGraphInterpolationModeOperation(
                      interpolation: next,
                    ),
                  ),
                ),
              ),
            ),
          ),
          _TimelineGraphInspectorFieldRow(
            label: 'Frame',
            child: _TimelineGraphNumberField(
              fieldKey: const ValueKey('timeline-graph-keyframe-frame-input'),
              enabled: !summary.locked,
              value: keyframe.frameIndex.toDouble(),
              decimals: 0,
              suffix: 'frm',
              onSubmitted: (next) {
                final nextFrame = next.round();
                final delta = nextFrame - keyframe.frameIndex;
                if (delta == 0) {
                  return;
                }
                unawaited(
                  graphController.applyGraphEdit(
                    TimelineGraphEditTransaction(
                      selection: ref.read(timelineSelectionControllerProvider),
                      operation: TimelineGraphMoveOperation(
                        timeDeltaUnits:
                            delta * engineAnimationTimeUnitsPerFrame,
                      ),
                    ),
                  ),
                );
              },
            ),
          ),
          _TimelineGraphInspectorFieldRow(
            label: 'Value',
            child: _TimelineGraphNumberField(
              fieldKey: const ValueKey('timeline-graph-keyframe-value-input'),
              enabled: !summary.locked,
              value: keyframe.value,
              decimals: 3,
              onSubmitted: (next) {
                final delta = next - keyframe.value;
                if (delta.abs() < 0.000001) {
                  return;
                }
                unawaited(
                  graphController.applyGraphEdit(
                    TimelineGraphEditTransaction(
                      selection: ref.read(timelineSelectionControllerProvider),
                      operation: TimelineGraphMoveOperation(
                        valueDeltaByChannel: {channelAddress: delta},
                      ),
                    ),
                  ),
                );
              },
            ),
          ),
        ],
      ),
    );
  }
}

class _TimelineGraphTangentsSection extends ConsumerWidget {
  const _TimelineGraphTangentsSection({required this.summary});

  final _TimelineGraphInspectorSummary summary;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final graphController = ref.read(timelineGraphControllerProvider.notifier);
    final channelAddress = summary.activeChannel!;
    final keyframe = summary.activeKeyframe!;
    return _TimelineGraphInspectorSection(
      title: 'Tangents',
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          _TimelineGraphInspectorFieldRow(
            label: 'Left Handle',
            child: _TimelineGraphTangentModeSelect(
              fieldKey: const ValueKey('timeline-graph-left-tangent-mode'),
              value: keyframe.inTangentMode,
              enabled: !summary.locked,
              onChanged: (next) => unawaited(
                graphController.applyGraphEdit(
                  TimelineGraphEditTransaction(
                    selection: ref.read(timelineSelectionControllerProvider),
                    operation: TimelineGraphTangentWriteOperation(
                      channelAddress: channelAddress,
                      timeUnits: keyframe.timeUnits,
                      inTangentMode: next,
                      outTangentMode: keyframe.outTangentMode,
                      inTangentSlope: keyframe.inTangentSlope,
                      outTangentSlope: keyframe.outTangentSlope,
                    ),
                  ),
                ),
              ),
            ),
          ),
          _TimelineGraphInspectorFieldRow(
            label: 'Left Slope',
            child: _TimelineGraphNumberField(
              fieldKey: const ValueKey('timeline-graph-left-slope-input'),
              enabled: !summary.locked,
              value: keyframe.inTangentSlope,
              decimals: 3,
              suffix: 'slope',
              onSubmitted: (next) => unawaited(
                graphController.applyGraphEdit(
                  TimelineGraphEditTransaction(
                    selection: ref.read(timelineSelectionControllerProvider),
                    operation: TimelineGraphTangentWriteOperation(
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
            ),
          ),
          _TimelineGraphInspectorFieldRow(
            label: 'Right Handle',
            child: _TimelineGraphTangentModeSelect(
              fieldKey: const ValueKey('timeline-graph-right-tangent-mode'),
              value: keyframe.outTangentMode,
              enabled: !summary.locked,
              onChanged: (next) => unawaited(
                graphController.applyGraphEdit(
                  TimelineGraphEditTransaction(
                    selection: ref.read(timelineSelectionControllerProvider),
                    operation: TimelineGraphTangentWriteOperation(
                      channelAddress: channelAddress,
                      timeUnits: keyframe.timeUnits,
                      inTangentMode: keyframe.inTangentMode,
                      outTangentMode: next,
                      inTangentSlope: keyframe.inTangentSlope,
                      outTangentSlope: keyframe.outTangentSlope,
                    ),
                  ),
                ),
              ),
            ),
          ),
          _TimelineGraphInspectorFieldRow(
            label: 'Right Slope',
            child: _TimelineGraphNumberField(
              fieldKey: const ValueKey('timeline-graph-right-slope-input'),
              enabled: !summary.locked,
              value: keyframe.outTangentSlope,
              decimals: 3,
              suffix: 'slope',
              onSubmitted: (next) => unawaited(
                graphController.applyGraphEdit(
                  TimelineGraphEditTransaction(
                    selection: ref.read(timelineSelectionControllerProvider),
                    operation: TimelineGraphTangentWriteOperation(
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
            ),
          ),
        ],
      ),
    );
  }
}

class _TimelineGraphBatchEditSection extends ConsumerWidget {
  const _TimelineGraphBatchEditSection({
    required this.summary,
    required this.allowValueOffset,
  });

  final _TimelineGraphInspectorSummary summary;
  final bool allowValueOffset;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final graphController = ref.read(timelineGraphControllerProvider.notifier);
    return _TimelineGraphInspectorSection(
      title: 'Batch Edit',
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          _TimelineGraphInspectorFieldRow(
            label: 'Interpolation',
            child: _TimelineGraphInterpolationSelect(
              fieldKey: const ValueKey('timeline-graph-keyframe-interpolation'),
              value:
                  summary.activeKeyframe?.interpolation ??
                  EngineAnimationInterpolationMode.linear,
              enabled: !summary.locked,
              onChanged: (next) => unawaited(
                graphController.applyGraphEdit(
                  TimelineGraphEditTransaction(
                    selection: ref.read(timelineSelectionControllerProvider),
                    operation: TimelineGraphInterpolationModeOperation(
                      interpolation: next,
                    ),
                  ),
                ),
              ),
            ),
          ),
          _TimelineGraphInspectorFieldRow(
            label: 'Frame Offset',
            child: _TimelineGraphNumberField(
              fieldKey: const ValueKey(
                'timeline-graph-batch-frame-offset-input',
              ),
              enabled: !summary.locked,
              value: 0,
              decimals: 0,
              suffix: 'delta',
              resetToSourceAfterCommit: true,
              onSubmitted: (next) {
                final delta = next.round();
                if (delta == 0) {
                  return;
                }
                unawaited(
                  graphController.applyGraphEdit(
                    TimelineGraphEditTransaction(
                      selection: ref.read(timelineSelectionControllerProvider),
                      operation: TimelineGraphMoveOperation(
                        timeDeltaUnits:
                            delta * engineAnimationTimeUnitsPerFrame,
                      ),
                    ),
                  ),
                );
              },
            ),
          ),
          _TimelineGraphInspectorFieldRow(
            label: 'Value Offset',
            child: _TimelineGraphNumberField(
              fieldKey: const ValueKey(
                'timeline-graph-batch-value-offset-input',
              ),
              enabled: allowValueOffset && !summary.locked,
              value: 0,
              decimals: 3,
              suffix: 'delta',
              resetToSourceAfterCommit: true,
              onSubmitted: (next) {
                if (next.abs() < 0.000001) {
                  return;
                }
                unawaited(
                  graphController.applyGraphEdit(
                    TimelineGraphEditTransaction(
                      selection: ref.read(timelineSelectionControllerProvider),
                      operation: TimelineGraphMoveOperation(
                        valueDeltaByChannel: {summary.activeChannel!: next},
                      ),
                    ),
                  ),
                );
              },
            ),
          ),
          const SizedBox(height: 2),
          _TimelineGraphHint(
            message: allowValueOffset
                ? 'Value offset applies to the active curve only.'
                : 'Value offset is hidden for mixed-property selections because selected keys do not share one curve.',
          ),
          if (!allowValueOffset) ...[
            const SizedBox(height: 6),
            const _TimelineGraphHint(
              message:
                  'Tangent editing is only available when one bezier keyframe is selected.',
            ),
          ],
        ],
      ),
    );
  }
}

class _TimelineGraphInterpolationSelect extends StatelessWidget {
  const _TimelineGraphInterpolationSelect({
    required this.fieldKey,
    required this.value,
    required this.enabled,
    required this.onChanged,
  });

  final Key fieldKey;
  final EngineAnimationInterpolationMode value;
  final bool enabled;
  final ValueChanged<EngineAnimationInterpolationMode> onChanged;

  @override
  Widget build(BuildContext context) {
    return Select<EngineAnimationInterpolationMode>(
      key: fieldKey,
      value: value,
      itemBuilder: (context, item) => Text(_interpolationLabel(item)).small,
      onChanged: !enabled
          ? null
          : (next) {
              if (next == null) {
                return;
              }
              onChanged(next);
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
    );
  }
}

class _TimelineGraphTangentModeSelect extends StatelessWidget {
  const _TimelineGraphTangentModeSelect({
    required this.fieldKey,
    required this.value,
    required this.enabled,
    required this.onChanged,
  });

  final Key fieldKey;
  final EngineAnimationTangentMode value;
  final bool enabled;
  final ValueChanged<EngineAnimationTangentMode> onChanged;

  @override
  Widget build(BuildContext context) {
    return Select<EngineAnimationTangentMode>(
      key: fieldKey,
      value: value,
      itemBuilder: (context, item) => Text(_tangentModeLabel(item)).small,
      onChanged: !enabled
          ? null
          : (next) {
              if (next == null) {
                return;
              }
              onChanged(next);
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
        color: colors.editorControlSurfaceRaised,
        border: Border.all(color: colors.editorControlBorderStrong),
        borderRadius: BorderRadius.circular(AppDims.radius),
      ),
      child: Padding(
        padding: const EdgeInsets.fromLTRB(9, 8, 9, 9),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            Text(title).xSmall.medium.foreground,
            const SizedBox(height: 8),
            child,
          ],
        ),
      ),
    );
  }
}

class _TimelineGraphCurveBadge extends StatelessWidget {
  const _TimelineGraphCurveBadge({required this.summary});

  final _TimelineGraphInspectorSummary summary;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return DecoratedBox(
      decoration: BoxDecoration(
        color: colors.editorSubsectionSurface,
        border: Border.all(color: colors.editorControlBorder),
        borderRadius: BorderRadius.circular(AppDims.radiusSm),
      ),
      child: Padding(
        padding: const EdgeInsets.fromLTRB(7, 5, 7, 5),
        child: Row(
          children: [
            Container(
              width: 8,
              height: 8,
              decoration: BoxDecoration(
                color: summary.activeChannelColor,
                borderRadius: BorderRadius.circular(999),
              ),
            ),
            const SizedBox(width: 6),
            Expanded(
              child: Text(
                '${summary.activeChannel!.propertyId.label} ${summary.activeChannel!.shortLabel}',
                overflow: TextOverflow.ellipsis,
              ).xSmall.medium.foreground,
            ),
          ],
        ),
      ),
    );
  }
}

class _TimelineGraphBadge extends StatelessWidget {
  const _TimelineGraphBadge({required this.label});

  final String label;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return DecoratedBox(
      decoration: BoxDecoration(
        color: colors.editorSubsectionSurface,
        border: Border.all(color: colors.editorControlBorder),
        borderRadius: BorderRadius.circular(AppDims.radiusSm),
      ),
      child: Padding(
        padding: const EdgeInsets.symmetric(horizontal: 6, vertical: 3),
        child: Text(label).xSmall.muted,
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
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          SizedBox(
            width: _graphInspectorLabelWidth,
            child: Text(label).xSmall.muted,
          ),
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
          SizedBox(
            width: _graphInspectorLabelWidth,
            child: Text(label).xSmall.muted,
          ),
          const SizedBox(width: _graphInspectorFieldGap),
          Expanded(child: child),
        ],
      ),
    );
  }
}

class _TimelineGraphHint extends StatelessWidget {
  const _TimelineGraphHint({required this.message});

  final String message;

  @override
  Widget build(BuildContext context) {
    return Text(message).xSmall.muted;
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
    this.suffix,
    this.resetToSourceAfterCommit = false,
  });

  final double value;
  final int decimals;
  final bool enabled;
  final ValueChanged<double> onSubmitted;
  final Key? fieldKey;
  final String? suffix;
  final bool resetToSourceAfterCommit;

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
    return SizedBox(
      height: _graphInspectorFieldHeight,
      child: Row(
        children: [
          Expanded(
            child: Focus(
              onKeyEvent: (_, event) {
                if (event is! KeyDownEvent ||
                    event.logicalKey != LogicalKeyboardKey.escape) {
                  return KeyEventResult.ignored;
                }
                _controller.text = _format(widget.value);
                _focusNode.unfocus();
                return KeyEventResult.handled;
              },
              child: TextField(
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
                keyboardType: const TextInputType.numberWithOptions(
                  decimal: true,
                  signed: true,
                ),
                maxLines: 1,
                onSubmitted: (_) => _commit(),
              ),
            ),
          ),
          if (widget.suffix != null) ...[
            const SizedBox(width: 6),
            SizedBox(
              width: 34,
              child: Text(
                widget.suffix!,
                textAlign: TextAlign.right,
              ).xSmall.muted,
            ),
          ],
        ],
      ),
    );
  }

  void _handleFocusChange() {
    if (_focusNode.hasFocus) {
      return;
    }
    _commit();
  }

  void _commit() {
    if (!widget.enabled) {
      _controller.text = _format(widget.value);
      return;
    }
    final parsed = double.tryParse(_controller.text.trim());
    if (parsed == null) {
      _controller.text = _format(widget.value);
      return;
    }
    widget.onSubmitted(parsed);
    _controller.text = _format(
      widget.resetToSourceAfterCommit ? widget.value : parsed,
    );
  }

  String _format(double value) => value.toStringAsFixed(widget.decimals);
}

enum _TimelineGraphInspectorMode {
  empty,
  curveOnly,
  singleKey,
  multiKeySingleChannel,
  multiKeyMixed,
}

class _TimelineGraphInspectorSummary {
  const _TimelineGraphInspectorSummary({
    required this.mode,
    required this.locked,
    required this.activeLayer,
    required this.activePropertyLabel,
    required this.activeChannel,
    required this.activeChannelColor,
    required this.activeKeyframe,
    required this.keyframeCount,
    required this.firstFrame,
    required this.lastFrame,
    required this.selectedKeyCount,
    required this.selectedLayerCount,
    required this.selectedPropertyCount,
    required this.selectedChannelCount,
  });

  final _TimelineGraphInspectorMode mode;
  final bool locked;
  final EngineLayerSnapshot? activeLayer;
  final String? activePropertyLabel;
  final TimelineGraphChannelAddress? activeChannel;
  final Color activeChannelColor;
  final EngineAnimationKeyframeSnapshot? activeKeyframe;
  final int keyframeCount;
  final int? firstFrame;
  final int? lastFrame;
  final int selectedKeyCount;
  final int selectedLayerCount;
  final int selectedPropertyCount;
  final int selectedChannelCount;

  bool get supportsTangents =>
      activeKeyframe != null &&
      _supportsTangents(activeKeyframe!.interpolation);

  String get selectionCountLabel => switch (mode) {
    _TimelineGraphInspectorMode.empty => 'Idle',
    _TimelineGraphInspectorMode.curveOnly => '$keyframeCount keys on curve',
    _TimelineGraphInspectorMode.singleKey => '1 selected key',
    _TimelineGraphInspectorMode.multiKeySingleChannel =>
      '$selectedKeyCount selected keys',
    _TimelineGraphInspectorMode.multiKeyMixed =>
      '$selectedKeyCount selected keys',
  };

  String get curveSpanLabel {
    final startFrame = firstFrame;
    final endFrame = lastFrame;
    if (keyframeCount == 0 || startFrame == null || endFrame == null) {
      return 'No keys';
    }
    if (startFrame == endFrame) {
      return 'F${startFrame + 1}';
    }
    return 'F${startFrame + 1} - F${endFrame + 1}';
  }
}

_TimelineGraphInspectorSummary _buildInspectorSummary({
  required List<EngineLayerSnapshot> layers,
  required TimelineAnimatedPropertySelection? selectedProperty,
  required Set<TimelineAnimatedPropertySelection> selectedGraphProperties,
  required TimelineGraphChannelAddress? activeChannel,
  required Set<TimelineKeyframeSelection> selectedKeyframes,
  required TimelineKeyframeSelection? anchor,
  required Map<int, List<EngineAnimatedPropertyGroupSnapshot>> groupsByLayerId,
  required TimelineGraphCurveStyleResolver curveStyleResolver,
  required Set<int> lockedLayerIds,
}) {
  final activeLayer = activeChannel == null
      ? (selectedProperty == null
            ? null
            : _layerById(layers, selectedProperty.layerId))
      : _layerById(layers, activeChannel.layerId);
  final activePropertyLabel =
      activeChannel?.propertyId.label ?? selectedProperty?.propertyId.label;
  final activeKeyframe = activeChannel == null
      ? null
      : _activeKeyframeForChannel(
          address: activeChannel,
          selectedKeyframes: selectedKeyframes,
          anchor: anchor,
          groupsByLayerId: groupsByLayerId,
        );
  final activeChannelKeyframes = activeChannel == null
      ? const <EngineAnimationKeyframeSnapshot>[]
      : _keyframesForChannel(activeChannel, groupsByLayerId);
  final activeChannelFrames = [
    for (final keyframe in activeChannelKeyframes) keyframe.frameIndex,
  ]..sort();
  final selectedLayers = {
    for (final selection in selectedKeyframes) selection.layerId,
  };
  final selectedProperties = {
    for (final selection in selectedKeyframes)
      TimelineAnimatedPropertySelection(
        layerId: selection.layerId,
        propertyId: selection.propertyId,
      ),
    ...selectedGraphProperties,
    ?selectedProperty,
  };
  final selectedChannelCount = _selectedChannelCount(
    activeChannel: activeChannel,
    selectedProperties: selectedProperties,
    groupsByLayerId: groupsByLayerId,
  );
  final mode = _resolveInspectorMode(
    activeChannel: activeChannel,
    activeKeyframe: activeKeyframe,
    selectedPropertyCount: selectedProperties.length,
    selectedKeyframes: selectedKeyframes,
  );
  final locked =
      (activeChannel != null &&
          lockedLayerIds.contains(activeChannel.layerId)) ||
      selectedKeyframes.any(
        (selection) => lockedLayerIds.contains(selection.layerId),
      ) ||
      selectedProperties.any(
        (selection) => lockedLayerIds.contains(selection.layerId),
      );
  return _TimelineGraphInspectorSummary(
    mode: mode,
    locked: locked,
    activeLayer: activeLayer,
    activePropertyLabel: activePropertyLabel,
    activeChannel: activeChannel,
    activeChannelColor: activeChannel == null
        ? const Color(0x00000000)
        : curveStyleResolver
              .resolve(
                activeChannel,
                emphasis: TimelineGraphCurveEmphasis.active,
              )
              .swatchColor,
    activeKeyframe: activeKeyframe,
    keyframeCount: activeChannelKeyframes.length,
    firstFrame: activeChannelFrames.isEmpty ? null : activeChannelFrames.first,
    lastFrame: activeChannelFrames.isEmpty ? null : activeChannelFrames.last,
    selectedKeyCount: selectedKeyframes.length,
    selectedLayerCount: selectedLayers.isEmpty
        ? (activeLayer == null ? 0 : 1)
        : selectedLayers.length,
    selectedPropertyCount: selectedProperties.length,
    selectedChannelCount: selectedChannelCount,
  );
}

_TimelineGraphInspectorMode _resolveInspectorMode({
  required TimelineGraphChannelAddress? activeChannel,
  required EngineAnimationKeyframeSnapshot? activeKeyframe,
  required int selectedPropertyCount,
  required Set<TimelineKeyframeSelection> selectedKeyframes,
}) {
  if (activeChannel == null &&
      selectedPropertyCount == 0 &&
      selectedKeyframes.isEmpty) {
    return _TimelineGraphInspectorMode.empty;
  }
  if (activeKeyframe == null || selectedKeyframes.isEmpty) {
    return _TimelineGraphInspectorMode.curveOnly;
  }
  if (selectedKeyframes.length == 1) {
    return _TimelineGraphInspectorMode.singleKey;
  }
  final uniqueLayers = {
    for (final selection in selectedKeyframes) selection.layerId,
  };
  final uniqueProperties = {
    for (final selection in selectedKeyframes)
      TimelineAnimatedPropertySelection(
        layerId: selection.layerId,
        propertyId: selection.propertyId,
      ),
  };
  return uniqueLayers.length > 1 || uniqueProperties.length > 1
      ? _TimelineGraphInspectorMode.multiKeyMixed
      : _TimelineGraphInspectorMode.multiKeySingleChannel;
}

int _selectedChannelCount({
  required TimelineGraphChannelAddress? activeChannel,
  required Set<TimelineAnimatedPropertySelection> selectedProperties,
  required Map<int, List<EngineAnimatedPropertyGroupSnapshot>> groupsByLayerId,
}) {
  if (selectedProperties.isEmpty) {
    return activeChannel == null ? 0 : 1;
  }
  final channels = <TimelineGraphChannelAddress>{};
  for (final selection in selectedProperties) {
    channels.addAll(
      timelineGraphChannelAddresses(
        layerId: selection.layerId,
        groups: groupsByLayerId[selection.layerId] ?? const [],
      ).where((address) => address.propertyId == selection.propertyId),
    );
  }
  return channels.isEmpty ? (activeChannel == null ? 0 : 1) : channels.length;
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
