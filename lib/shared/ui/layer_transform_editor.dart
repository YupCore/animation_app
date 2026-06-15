import 'dart:async';

import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/theme/icons.dart';
import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';
import 'package:animation_app/shared/ui/app_tooltip.dart';
import 'package:animation_app/shared/ui/drag_input_field.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_svg/flutter_svg.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' hide Column, Expanded, Row;

enum AnimatedPropertyGroupLayout { inspector, timelineTree }

class AnimatedPropertyState {
  const AnimatedPropertyState({
    this.animated = false,
    this.selected = false,
    this.keyAtCurrentFrame = false,
    this.canJumpToPreviousKey = false,
    this.canJumpToNextKey = false,
  });

  static const empty = AnimatedPropertyState();

  final bool animated;
  final bool selected;
  final bool keyAtCurrentFrame;
  final bool canJumpToPreviousKey;
  final bool canJumpToNextKey;

  @override
  bool operator ==(Object other) {
    return other is AnimatedPropertyState &&
        other.animated == animated &&
        other.selected == selected &&
        other.keyAtCurrentFrame == keyAtCurrentFrame &&
        other.canJumpToPreviousKey == canJumpToPreviousKey &&
        other.canJumpToNextKey == canJumpToNextKey;
  }

  @override
  int get hashCode => Object.hash(
    animated,
    selected,
    keyAtCurrentFrame,
    canJumpToPreviousKey,
    canJumpToNextKey,
  );
}

AnimatedPropertyState animatedPropertyStateFromTimeline({
  required List<EngineAnimatedPropertyGroupSnapshot> groups,
  required TimelineAnimatedPropertyId propertyId,
  required int activeFrame,
  required bool selected,
}) {
  final derived = timelineDerivedPropertyState(
    groups: groups,
    propertyId: propertyId,
    activeFrame: activeFrame,
    selected: selected,
  );
  return AnimatedPropertyState(
    animated: derived.animated,
    selected: derived.selected,
    keyAtCurrentFrame: derived.keyAtCurrentFrame,
    canJumpToPreviousKey: derived.canJumpToPreviousKey,
    canJumpToNextKey: derived.canJumpToNextKey,
  );
}

class LayerTransformEditorValue {
  const LayerTransformEditorValue({
    required this.anchorX,
    required this.anchorY,
    required this.positionX,
    required this.positionY,
    required this.scaleX,
    required this.scaleY,
    required this.rotationDegrees,
    required this.opacity,
  });

  final double anchorX;
  final double anchorY;
  final double positionX;
  final double positionY;
  final double scaleX;
  final double scaleY;
  final double rotationDegrees;
  final double opacity;

  factory LayerTransformEditorValue.fromTimelineProperties(
    TimelineLayerProperties properties,
  ) {
    return LayerTransformEditorValue(
      anchorX: properties.anchorX,
      anchorY: properties.anchorY,
      positionX: properties.positionX,
      positionY: properties.positionY,
      scaleX: properties.scaleX,
      scaleY: properties.scaleY,
      rotationDegrees: properties.rotationDegrees,
      opacity: properties.opacity,
    );
  }

  TimelineLayerProperties toTimelineProperties() {
    return TimelineLayerProperties(
      anchorX: anchorX,
      anchorY: anchorY,
      positionX: positionX,
      positionY: positionY,
      scaleX: scaleX,
      scaleY: scaleY,
      rotationDegrees: rotationDegrees,
      opacity: opacity,
    );
  }

  LayerTransformEditorValue copyWith({
    double? anchorX,
    double? anchorY,
    double? positionX,
    double? positionY,
    double? scaleX,
    double? scaleY,
    double? rotationDegrees,
    double? opacity,
  }) {
    return LayerTransformEditorValue(
      anchorX: anchorX ?? this.anchorX,
      anchorY: anchorY ?? this.anchorY,
      positionX: positionX ?? this.positionX,
      positionY: positionY ?? this.positionY,
      scaleX: scaleX ?? this.scaleX,
      scaleY: scaleY ?? this.scaleY,
      rotationDegrees: rotationDegrees ?? this.rotationDegrees,
      opacity: opacity ?? this.opacity,
    );
  }

  @override
  bool operator ==(Object other) {
    return other is LayerTransformEditorValue &&
        other.anchorX == anchorX &&
        other.anchorY == anchorY &&
        other.positionX == positionX &&
        other.positionY == positionY &&
        other.scaleX == scaleX &&
        other.scaleY == scaleY &&
        other.rotationDegrees == rotationDegrees &&
        other.opacity == opacity;
  }

  @override
  int get hashCode => Object.hash(
    anchorX,
    anchorY,
    positionX,
    positionY,
    scaleX,
    scaleY,
    rotationDegrees,
    opacity,
  );
}

class LayerTransformEditor extends StatefulWidget {
  const LayerTransformEditor({
    required this.value,
    required this.onCommit,
    this.onPreview,
    this.readOnly = false,
    this.showStopwatch = true,
    this.showAnchor = true,
    this.showOpacity = true,
    this.showReset = false,
    this.onReset,
    this.onResetValue,
    this.keyPrefix = 'layer-transform',
    this.compact = false,
    this.layout = AnimatedPropertyGroupLayout.inspector,
    this.timelineLeadingWidth = 0,
    this.expanded = true,
    this.onCollapse,
    this.onToggleExpanded,
    this.headerToggleKey,
    this.propertyStates = const {},
    this.onSelectProperty,
    this.onTogglePropertyAnimation,
    this.onTogglePropertyKeyframe,
    this.onPreviousPropertyKeyframe,
    this.onNextPropertyKeyframe,
    super.key,
  });

  final LayerTransformEditorValue value;
  final FutureOr<void> Function(LayerTransformEditorValue value) onCommit;
  final ValueChanged<LayerTransformEditorValue>? onPreview;
  final bool readOnly;
  final bool showStopwatch;
  final bool showAnchor;
  final bool showOpacity;
  final bool showReset;
  final VoidCallback? onReset;
  final ValueChanged<LayerTransformEditorValue>? onResetValue;
  final String keyPrefix;
  final bool compact;
  final AnimatedPropertyGroupLayout layout;
  final double timelineLeadingWidth;
  final bool expanded;
  final VoidCallback? onCollapse;
  final VoidCallback? onToggleExpanded;
  final Key? headerToggleKey;
  final Map<TimelineTransformPropertyId, AnimatedPropertyState> propertyStates;
  final ValueChanged<TimelineTransformPropertyId>? onSelectProperty;
  final ValueChanged<TimelineTransformPropertyId>? onTogglePropertyAnimation;
  final ValueChanged<TimelineTransformPropertyId>? onTogglePropertyKeyframe;
  final ValueChanged<TimelineTransformPropertyId>? onPreviousPropertyKeyframe;
  final ValueChanged<TimelineTransformPropertyId>? onNextPropertyKeyframe;

  @override
  State<LayerTransformEditor> createState() => _LayerTransformEditorState();
}

class _LayerTransformEditorState extends State<LayerTransformEditor> {
  late LayerTransformEditorValue _draft;
  bool _scaleLinked = true;
  bool _hasLocalDraft = false;

  bool get _isTimelineTree =>
      widget.layout == AnimatedPropertyGroupLayout.timelineTree;

  @override
  void initState() {
    super.initState();
    _draft = widget.value;
  }

  @override
  void didUpdateWidget(covariant LayerTransformEditor oldWidget) {
    super.didUpdateWidget(oldWidget);
    final incoming = widget.value;
    if (_hasLocalDraft) {
      if (incoming == _draft) {
        _hasLocalDraft = false;
      }
      return;
    }
    if (incoming != _draft) {
      _draft = incoming;
    }
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final spacing = _isTimelineTree
        ? 0.0
        : widget.compact
        ? 4.0
        : AppDims.gapSm;
    final fieldWidth = _isTimelineTree || widget.compact ? 42.0 : 48.0;
    return AnimatedPropertyGroupSection(
      layout: widget.layout,
      title: 'Layer Transform',
      timelineTitle: 'Transform',
      expanded: widget.expanded,
      onToggleExpanded: widget.onToggleExpanded ?? widget.onCollapse,
      headerToggleKey: widget.headerToggleKey,
      timelineHeaderKey: ValueKey('${widget.keyPrefix}-timeline-header'),
      timelineLeadingWidth: widget.timelineLeadingWidth,
      showInspectorHeader: widget.showReset,
      showResetAction: widget.showReset,
      showTimelineResetAction: true,
      resetEnabled: !widget.readOnly,
      onReset: _handleReset,
      inspectorHeaderBottomSpacing: spacing,
      children: [
        if (widget.showAnchor)
          _PairRow(
            rowKey: ValueKey('${widget.keyPrefix}-row-anchorPoint'),
            keyframeButtonKey: ValueKey(
              '${widget.keyPrefix}-keyframe-anchorPoint',
            ),
            layout: widget.layout,
            timelineLeadingWidth: widget.timelineLeadingWidth,
            label: 'Anchor Point',
            showStopwatch: widget.showStopwatch,
            animationActionEnabled: !widget.readOnly,
            keyframeActionEnabled: !widget.readOnly,
            fieldWidth: fieldWidth,
            propertyState: _propertyState(
              TimelineTransformPropertyId.anchorPoint,
            ),
            onPropertyTap: widget.onSelectProperty == null
                ? null
                : () => widget.onSelectProperty!(
                    TimelineTransformPropertyId.anchorPoint,
                  ),
            onToggleAnimation: widget.onTogglePropertyAnimation == null
                ? null
                : () => widget.onTogglePropertyAnimation!(
                    TimelineTransformPropertyId.anchorPoint,
                  ),
            onToggleKeyframe: widget.onTogglePropertyKeyframe == null
                ? null
                : () => widget.onTogglePropertyKeyframe!(
                    TimelineTransformPropertyId.anchorPoint,
                  ),
            onPreviousKey: widget.onPreviousPropertyKeyframe == null
                ? null
                : () => widget.onPreviousPropertyKeyframe!(
                    TimelineTransformPropertyId.anchorPoint,
                  ),
            onNextKey: widget.onNextPropertyKeyframe == null
                ? null
                : () => widget.onNextPropertyKeyframe!(
                    TimelineTransformPropertyId.anchorPoint,
                  ),
            left: _field(
              id: '${widget.keyPrefix}-anchor-x',
              value: _draft.anchorX,
              decimals: 1,
              onPreview: (next) =>
                  _apply(_draft.copyWith(anchorX: next), commit: false),
              onCommit: (next) => _apply(_draft.copyWith(anchorX: next)),
            ),
            right: _field(
              id: '${widget.keyPrefix}-anchor-y',
              value: _draft.anchorY,
              decimals: 1,
              onPreview: (next) =>
                  _apply(_draft.copyWith(anchorY: next), commit: false),
              onCommit: (next) => _apply(_draft.copyWith(anchorY: next)),
            ),
          ),
        SizedBox(height: spacing),
        _PairRow(
          rowKey: ValueKey('${widget.keyPrefix}-row-position'),
          keyframeButtonKey: ValueKey('${widget.keyPrefix}-keyframe-position'),
          layout: widget.layout,
          timelineLeadingWidth: widget.timelineLeadingWidth,
          label: 'Position',
          showStopwatch: widget.showStopwatch,
          animationActionEnabled: !widget.readOnly,
          keyframeActionEnabled: !widget.readOnly,
          fieldWidth: fieldWidth,
          propertyState: _propertyState(TimelineTransformPropertyId.position),
          onPropertyTap: widget.onSelectProperty == null
              ? null
              : () => widget.onSelectProperty!(
                  TimelineTransformPropertyId.position,
                ),
          onToggleAnimation: widget.onTogglePropertyAnimation == null
              ? null
              : () => widget.onTogglePropertyAnimation!(
                  TimelineTransformPropertyId.position,
                ),
          onToggleKeyframe: widget.onTogglePropertyKeyframe == null
              ? null
              : () => widget.onTogglePropertyKeyframe!(
                  TimelineTransformPropertyId.position,
                ),
          onPreviousKey: widget.onPreviousPropertyKeyframe == null
              ? null
              : () => widget.onPreviousPropertyKeyframe!(
                  TimelineTransformPropertyId.position,
                ),
          onNextKey: widget.onNextPropertyKeyframe == null
              ? null
              : () => widget.onNextPropertyKeyframe!(
                  TimelineTransformPropertyId.position,
                ),
          left: _field(
            id: '${widget.keyPrefix}-position-x',
            value: _draft.positionX,
            decimals: 1,
            onPreview: (next) =>
                _apply(_draft.copyWith(positionX: next), commit: false),
            onCommit: (next) => _apply(_draft.copyWith(positionX: next)),
          ),
          right: _field(
            id: '${widget.keyPrefix}-position-y',
            value: _draft.positionY,
            decimals: 1,
            onPreview: (next) =>
                _apply(_draft.copyWith(positionY: next), commit: false),
            onCommit: (next) => _apply(_draft.copyWith(positionY: next)),
          ),
        ),
        SizedBox(height: spacing),
        _PairRow(
          rowKey: ValueKey('${widget.keyPrefix}-row-scale'),
          keyframeButtonKey: ValueKey('${widget.keyPrefix}-keyframe-scale'),
          layout: widget.layout,
          timelineLeadingWidth: widget.timelineLeadingWidth,
          label: 'Scale',
          showStopwatch: widget.showStopwatch,
          animationActionEnabled: !widget.readOnly,
          keyframeActionEnabled: !widget.readOnly,
          fieldWidth: fieldWidth,
          unit: '%',
          propertyState: _propertyState(TimelineTransformPropertyId.scale),
          onPropertyTap: widget.onSelectProperty == null
              ? null
              : () =>
                    widget.onSelectProperty!(TimelineTransformPropertyId.scale),
          onToggleAnimation: widget.onTogglePropertyAnimation == null
              ? null
              : () => widget.onTogglePropertyAnimation!(
                  TimelineTransformPropertyId.scale,
                ),
          onToggleKeyframe: widget.onTogglePropertyKeyframe == null
              ? null
              : () => widget.onTogglePropertyKeyframe!(
                  TimelineTransformPropertyId.scale,
                ),
          onPreviousKey: widget.onPreviousPropertyKeyframe == null
              ? null
              : () => widget.onPreviousPropertyKeyframe!(
                  TimelineTransformPropertyId.scale,
                ),
          onNextKey: widget.onNextPropertyKeyframe == null
              ? null
              : () => widget.onNextPropertyKeyframe!(
                  TimelineTransformPropertyId.scale,
                ),
          leadingControl: _ScaleLinkButton(
            key: ValueKey('${widget.keyPrefix}-scale-link'),
            linked: _scaleLinked,
            enabled: !widget.readOnly,
            onTap: () => setState(() => _scaleLinked = !_scaleLinked),
          ),
          left: _field(
            id: '${widget.keyPrefix}-scale-x',
            value: _draft.scaleX,
            decimals: _isTimelineTree ? 0 : 1,
            percentMode: true,
            onPreview: (next) => _applyScaleX(next, commit: false),
            onCommit: (next) => _applyScaleX(next),
          ),
          right: _field(
            id: '${widget.keyPrefix}-scale-y',
            value: _draft.scaleY,
            decimals: _isTimelineTree ? 0 : 1,
            percentMode: true,
            onPreview: (next) => _applyScaleY(next, commit: false),
            onCommit: (next) => _applyScaleY(next),
          ),
        ),
        SizedBox(height: spacing),
        _SingleRow(
          rowKey: ValueKey('${widget.keyPrefix}-row-rotation'),
          keyframeButtonKey: ValueKey('${widget.keyPrefix}-keyframe-rotation'),
          layout: widget.layout,
          timelineLeadingWidth: widget.timelineLeadingWidth,
          label: 'Rotation',
          showStopwatch: widget.showStopwatch,
          animationActionEnabled: !widget.readOnly,
          keyframeActionEnabled: !widget.readOnly,
          fieldWidth: fieldWidth,
          propertyState: _propertyState(TimelineTransformPropertyId.rotation),
          onPropertyTap: widget.onSelectProperty == null
              ? null
              : () => widget.onSelectProperty!(
                  TimelineTransformPropertyId.rotation,
                ),
          onToggleAnimation: widget.onTogglePropertyAnimation == null
              ? null
              : () => widget.onTogglePropertyAnimation!(
                  TimelineTransformPropertyId.rotation,
                ),
          onToggleKeyframe: widget.onTogglePropertyKeyframe == null
              ? null
              : () => widget.onTogglePropertyKeyframe!(
                  TimelineTransformPropertyId.rotation,
                ),
          onPreviousKey: widget.onPreviousPropertyKeyframe == null
              ? null
              : () => widget.onPreviousPropertyKeyframe!(
                  TimelineTransformPropertyId.rotation,
                ),
          onNextKey: widget.onNextPropertyKeyframe == null
              ? null
              : () => widget.onNextPropertyKeyframe!(
                  TimelineTransformPropertyId.rotation,
                ),
          field: _field(
            id: '${widget.keyPrefix}-rotation',
            value: _draft.rotationDegrees,
            decimals: 1,
            onPreview: (next) =>
                _apply(_draft.copyWith(rotationDegrees: next), commit: false),
            onCommit: (next) => _apply(_draft.copyWith(rotationDegrees: next)),
          ),
        ),
        if (widget.showOpacity) ...[
          SizedBox(height: spacing),
          _SingleRow(
            rowKey: ValueKey('${widget.keyPrefix}-row-opacity'),
            keyframeButtonKey: ValueKey('${widget.keyPrefix}-keyframe-opacity'),
            layout: widget.layout,
            timelineLeadingWidth: widget.timelineLeadingWidth,
            label: 'Opacity',
            showStopwatch: widget.showStopwatch,
            animationActionEnabled: !widget.readOnly,
            keyframeActionEnabled: !widget.readOnly,
            fieldWidth: fieldWidth,
            unit: '%',
            propertyState: _propertyState(TimelineTransformPropertyId.opacity),
            onPropertyTap: widget.onSelectProperty == null
                ? null
                : () => widget.onSelectProperty!(
                    TimelineTransformPropertyId.opacity,
                  ),
            onToggleAnimation: widget.onTogglePropertyAnimation == null
                ? null
                : () => widget.onTogglePropertyAnimation!(
                    TimelineTransformPropertyId.opacity,
                  ),
            onToggleKeyframe: widget.onTogglePropertyKeyframe == null
                ? null
                : () => widget.onTogglePropertyKeyframe!(
                    TimelineTransformPropertyId.opacity,
                  ),
            onPreviousKey: widget.onPreviousPropertyKeyframe == null
                ? null
                : () => widget.onPreviousPropertyKeyframe!(
                    TimelineTransformPropertyId.opacity,
                  ),
            onNextKey: widget.onNextPropertyKeyframe == null
                ? null
                : () => widget.onNextPropertyKeyframe!(
                    TimelineTransformPropertyId.opacity,
                  ),
            field: _field(
              id: '${widget.keyPrefix}-opacity',
              value: _draft.opacity,
              decimals: _isTimelineTree ? 0 : 1,
              percentMode: true,
              minValue: 0,
              maxValue: 1,
              onPreview: (next) =>
                  _apply(_draft.copyWith(opacity: next), commit: false),
              onCommit: (next) => _apply(_draft.copyWith(opacity: next)),
            ),
          ),
        ],
        if (!_isTimelineTree && !widget.showReset)
          Divider(color: colors.border.withValues(alpha: 0.55), height: 1),
      ],
    );
  }

  AnimatedPropertyState _propertyState(TimelineTransformPropertyId propertyId) {
    return widget.propertyStates[propertyId] ?? AnimatedPropertyState.empty;
  }

  AnimatedPropertyNumericFieldModel _field({
    required String id,
    required double value,
    required int decimals,
    required ValueChanged<double> onPreview,
    required ValueChanged<double> onCommit,
    bool percentMode = false,
    double? minValue,
    double? maxValue,
  }) {
    return AnimatedPropertyNumericFieldModel(
      id: id,
      value: value,
      readOnly: widget.readOnly,
      decimals: decimals,
      percentMode: percentMode,
      minValue: minValue,
      maxValue: maxValue,
      onPreview: onPreview,
      onCommit: onCommit,
    );
  }

  void _handleReset() {
    if (widget.readOnly) {
      return;
    }
    widget.onResetValue?.call(_draft);
    if (widget.onResetValue == null) {
      widget.onReset?.call();
    }
  }

  void _applyScaleX(double nextScaleX, {bool commit = true}) {
    var next = _draft.copyWith(scaleX: nextScaleX);
    if (_scaleLinked) {
      next = next.copyWith(scaleY: nextScaleX * _scaleRatio());
    }
    _apply(next, commit: commit);
  }

  void _applyScaleY(double nextScaleY, {bool commit = true}) {
    var next = _draft.copyWith(scaleY: nextScaleY);
    if (_scaleLinked) {
      final ratio = _scaleRatio();
      next = next.copyWith(
        scaleX: ratio.abs() <= 0.000001 ? nextScaleY : nextScaleY / ratio,
      );
    }
    _apply(next, commit: commit);
  }

  double _scaleRatio() {
    if (_draft.scaleX.abs() <= 0.000001) {
      return 1;
    }
    return _draft.scaleY / _draft.scaleX;
  }

  void _apply(LayerTransformEditorValue next, {bool commit = true}) {
    if (next == _draft) {
      if (commit && _hasLocalDraft) {
        _dispatchCommit(next);
      }
      return;
    }
    setState(() {
      _draft = next;
      _hasLocalDraft = true;
    });
    if (commit) {
      _dispatchCommit(next);
    } else {
      widget.onPreview?.call(next);
    }
  }

  void _dispatchCommit(LayerTransformEditorValue value) {
    unawaited(_finishCommit(value));
  }

  Future<void> _finishCommit(LayerTransformEditorValue value) async {
    await widget.onCommit(value);
    if (!mounted || _draft != value || !_hasLocalDraft) {
      return;
    }
    setState(() {
      _hasLocalDraft = false;
    });
  }
}

class AnimatedPropertyGroupSection extends StatelessWidget {
  const AnimatedPropertyGroupSection({
    super.key,
    required this.layout,
    required this.title,
    required this.children,
    this.timelineTitle,
    this.expanded = true,
    this.onToggleExpanded,
    this.headerToggleKey,
    this.timelineHeaderKey,
    this.timelineLeadingWidth = 0,
    this.showInspectorHeader = false,
    this.showResetAction = false,
    this.showTimelineResetAction = false,
    this.resetEnabled = true,
    this.onReset,
    this.inspectorHeaderBottomSpacing = 0,
  });

  final AnimatedPropertyGroupLayout layout;
  final String title;
  final String? timelineTitle;
  final List<Widget> children;
  final bool expanded;
  final VoidCallback? onToggleExpanded;
  final Key? headerToggleKey;
  final Key? timelineHeaderKey;
  final double timelineLeadingWidth;
  final bool showInspectorHeader;
  final bool showResetAction;
  final bool showTimelineResetAction;
  final bool resetEnabled;
  final VoidCallback? onReset;
  final double inspectorHeaderBottomSpacing;

  bool get _isTimelineTree =>
      layout == AnimatedPropertyGroupLayout.timelineTree;

  @override
  Widget build(BuildContext context) {
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        if (_isTimelineTree) _buildTimelineHeader(context),
        if (!_isTimelineTree && showInspectorHeader)
          Padding(
            padding: EdgeInsets.only(bottom: inspectorHeaderBottomSpacing),
            child: Row(
              children: [
                Text(title).small.foreground,
                const Spacer(),
                if (showResetAction)
                  AnimatedPropertyTextAction(
                    label: 'Reset',
                    enabled: resetEnabled,
                    onPressed: onReset ?? () {},
                  ),
              ],
            ),
          ),
        if (!_isTimelineTree || expanded) ...children,
      ],
    );
  }

  Widget _buildTimelineHeader(BuildContext context) {
    final headerTitle = timelineTitle ?? title;
    return SizedBox(
      key: timelineHeaderKey,
      height: AppDims.timelineTransformTreeRowHeight,
      child: Row(
        children: [
          SizedBox(width: timelineLeadingWidth),
          KeyedSubtree(
            key: headerToggleKey,
            child: _PropertyIconAction(
              width: 16,
              enabled: onToggleExpanded != null,
              onPressed: onToggleExpanded,
              child: Icon(
                expanded ? LucideIcons.chevronDown : LucideIcons.chevronRight,
                size: 13,
              ),
            ),
          ),
          Text(headerTitle).xSmall.foreground,
          if (showTimelineResetAction) ...[
            const SizedBox(width: 8),
            AnimatedPropertyTextAction(
              label: 'Reset',
              enabled: resetEnabled,
              onPressed: onReset ?? () {},
            ),
          ],
        ],
      ),
    );
  }
}

class AnimatedPropertyNumericFieldModel {
  const AnimatedPropertyNumericFieldModel({
    required this.id,
    required this.value,
    required this.readOnly,
    required this.decimals,
    required this.onCommit,
    this.onPreview,
    this.percentMode = false,
    this.minValue,
    this.maxValue,
  });

  final String id;
  final double value;
  final bool readOnly;
  final int decimals;
  final bool percentMode;
  final double? minValue;
  final double? maxValue;
  final ValueChanged<double>? onPreview;
  final ValueChanged<double> onCommit;
}

class _PairRow extends StatelessWidget {
  const _PairRow({
    this.rowKey,
    this.keyframeButtonKey,
    required this.layout,
    required this.timelineLeadingWidth,
    required this.label,
    required this.showStopwatch,
    required this.fieldWidth,
    required this.propertyState,
    required this.left,
    required this.right,
    this.onPropertyTap,
    this.onToggleAnimation,
    this.onToggleKeyframe,
    this.onPreviousKey,
    this.onNextKey,
    this.unit,
    this.leadingControl,
    this.animationActionEnabled = true,
    this.keyframeActionEnabled = true,
  });

  final Key? rowKey;
  final Key? keyframeButtonKey;
  final AnimatedPropertyGroupLayout layout;
  final double timelineLeadingWidth;
  final String label;
  final bool showStopwatch;
  final double fieldWidth;
  final AnimatedPropertyState propertyState;
  final AnimatedPropertyNumericFieldModel left;
  final AnimatedPropertyNumericFieldModel right;
  final VoidCallback? onPropertyTap;
  final VoidCallback? onToggleAnimation;
  final VoidCallback? onToggleKeyframe;
  final VoidCallback? onPreviousKey;
  final VoidCallback? onNextKey;
  final String? unit;
  final Widget? leadingControl;
  final bool animationActionEnabled;
  final bool keyframeActionEnabled;

  @override
  Widget build(BuildContext context) {
    return AnimatedPropertyEditorRow(
      rowKey: rowKey,
      layout: layout,
      timelineLeadingWidth: timelineLeadingWidth,
      label: label,
      showStopwatch: showStopwatch,
      propertyState: propertyState,
      onPropertyTap: onPropertyTap,
      onToggleAnimation: onToggleAnimation,
      onToggleKeyframe: onToggleKeyframe,
      animationActionEnabled: animationActionEnabled,
      keyframeActionEnabled: keyframeActionEnabled,
      keyframeButtonKey: keyframeButtonKey,
      onPreviousKey: onPreviousKey,
      onNextKey: onNextKey,
      leadingControl: leadingControl,
      values: Row(
        mainAxisSize: MainAxisSize.min,
        children: [
          SizedBox(
            width: fieldWidth,
            child: AnimatedPropertyNumericField(model: left),
          ),
          const _LayerTransformComma(),
          SizedBox(
            width: fieldWidth,
            child: AnimatedPropertyNumericField(model: right),
          ),
          if (unit != null) _LayerTransformUnit(unit!),
        ],
      ),
    );
  }
}

class _SingleRow extends StatelessWidget {
  const _SingleRow({
    this.rowKey,
    this.keyframeButtonKey,
    required this.layout,
    required this.timelineLeadingWidth,
    required this.label,
    required this.showStopwatch,
    required this.fieldWidth,
    required this.propertyState,
    required this.field,
    this.onPropertyTap,
    this.onToggleAnimation,
    this.onToggleKeyframe,
    this.onPreviousKey,
    this.onNextKey,
    this.unit,
    this.animationActionEnabled = true,
    this.keyframeActionEnabled = true,
  });

  final Key? rowKey;
  final Key? keyframeButtonKey;
  final AnimatedPropertyGroupLayout layout;
  final double timelineLeadingWidth;
  final String label;
  final bool showStopwatch;
  final double fieldWidth;
  final AnimatedPropertyState propertyState;
  final AnimatedPropertyNumericFieldModel field;
  final VoidCallback? onPropertyTap;
  final VoidCallback? onToggleAnimation;
  final VoidCallback? onToggleKeyframe;
  final VoidCallback? onPreviousKey;
  final VoidCallback? onNextKey;
  final String? unit;
  final bool animationActionEnabled;
  final bool keyframeActionEnabled;

  @override
  Widget build(BuildContext context) {
    return AnimatedPropertyEditorRow(
      rowKey: rowKey,
      layout: layout,
      timelineLeadingWidth: timelineLeadingWidth,
      label: label,
      showStopwatch: showStopwatch,
      propertyState: propertyState,
      onPropertyTap: onPropertyTap,
      onToggleAnimation: onToggleAnimation,
      onToggleKeyframe: onToggleKeyframe,
      animationActionEnabled: animationActionEnabled,
      keyframeActionEnabled: keyframeActionEnabled,
      keyframeButtonKey: keyframeButtonKey,
      onPreviousKey: onPreviousKey,
      onNextKey: onNextKey,
      values: Row(
        mainAxisSize: MainAxisSize.min,
        children: [
          SizedBox(
            width: fieldWidth,
            child: AnimatedPropertyNumericField(model: field),
          ),
          if (unit != null) _LayerTransformUnit(unit!),
        ],
      ),
    );
  }
}

class AnimatedPropertyEditorRow extends StatelessWidget {
  const AnimatedPropertyEditorRow({
    super.key,
    this.rowKey,
    required this.layout,
    required this.timelineLeadingWidth,
    required this.label,
    required this.showStopwatch,
    required this.propertyState,
    required this.values,
    this.onPropertyTap,
    this.onToggleAnimation,
    this.onToggleKeyframe,
    this.animationButtonKey,
    this.keyframeButtonKey,
    this.previousButtonKey,
    this.nextButtonKey,
    this.onPreviousKey,
    this.onNextKey,
    this.leadingControl,
    this.labelWidth,
    this.leadingControlWidth = 14,
    this.padding = EdgeInsets.zero,
    this.animationActionEnabled = true,
    this.keyframeActionEnabled = true,
    this.keyframeIcon,
  });

  final Key? rowKey;
  final AnimatedPropertyGroupLayout layout;
  final double timelineLeadingWidth;
  final String label;
  final bool showStopwatch;
  final AnimatedPropertyState propertyState;
  final Widget values;
  final VoidCallback? onPropertyTap;
  final VoidCallback? onToggleAnimation;
  final VoidCallback? onToggleKeyframe;
  final Key? animationButtonKey;
  final Key? keyframeButtonKey;
  final Key? previousButtonKey;
  final Key? nextButtonKey;
  final VoidCallback? onPreviousKey;
  final VoidCallback? onNextKey;
  final Widget? leadingControl;
  final double? labelWidth;
  final double leadingControlWidth;
  final EdgeInsetsGeometry padding;
  final bool animationActionEnabled;
  final bool keyframeActionEnabled;
  final Widget? keyframeIcon;

  bool get _isTimelineTree =>
      layout == AnimatedPropertyGroupLayout.timelineTree;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final highlighted = propertyState.selected;
    final resolvedLabelWidth = labelWidth ?? (_isTimelineTree ? 134.0 : 162.0);
    return Container(
      key: rowKey,
      decoration: highlighted
          ? BoxDecoration(
              color: colors.primary.withValues(alpha: 0.08),
              borderRadius: BorderRadius.circular(AppDims.radiusSm),
            )
          : null,
      child: SizedBox(
        height: _isTimelineTree ? AppDims.timelineTransformTreeRowHeight : null,
        child: Padding(
          padding: padding,
          child: Row(
            children: [
              if (_isTimelineTree) SizedBox(width: timelineLeadingWidth + 16),
              SizedBox(
                width: resolvedLabelWidth,
                child: Row(
                  children: [
                    if (showStopwatch)
                      _PropertyIconAction(
                        key: animationButtonKey,
                        tooltip: propertyState.animated
                            ? 'Disable animation'
                            : 'Enable animation',
                        enabled:
                            animationActionEnabled && onToggleAnimation != null,
                        selected: propertyState.animated,
                        onPressed: onToggleAnimation,
                        child: SvgPicture.asset(
                          CustomIcon.stopwatch,
                          width: 12,
                          height: 12,
                          colorFilter: const ColorFilter.mode(
                            Color(0xFFFFFFFF),
                            BlendMode.srcIn,
                          ),
                        ),
                      ),
                    if (showStopwatch) const SizedBox(width: 2),
                    Expanded(
                      child: GestureDetector(
                        behavior: HitTestBehavior.opaque,
                        onTap: onPropertyTap,
                        child: Text(
                          label,
                        ).xSmall.singleLine.ellipsis.foreground,
                      ),
                    ),
                    if (onPreviousKey != null)
                      _PropertyIconAction(
                        key: previousButtonKey,
                        tooltip: 'Previous key',
                        enabled:
                            propertyState.canJumpToPreviousKey &&
                            onPreviousKey != null,
                        onPressed: onPreviousKey,
                        child: const Icon(LucideIcons.chevronLeft, size: 11),
                      ),
                    if (onNextKey != null)
                      _PropertyIconAction(
                        key: nextButtonKey,
                        tooltip: 'Next key',
                        enabled:
                            propertyState.canJumpToNextKey && onNextKey != null,
                        onPressed: onNextKey,
                        child: const Icon(LucideIcons.chevronRight, size: 11),
                      ),
                    if (onToggleKeyframe != null)
                      Visibility(
                        key: keyframeButtonKey,
                        visible: propertyState.animated,
                        maintainState: true,
                        maintainAnimation: true,
                        maintainSize: true,
                        child: _PropertyIconAction(
                          tooltip: propertyState.keyAtCurrentFrame
                              ? 'Remove key at current frame'
                              : 'Add key at current frame',
                          enabled:
                              propertyState.animated &&
                              keyframeActionEnabled &&
                              onToggleKeyframe != null,
                          selected: propertyState.keyAtCurrentFrame,
                          onPressed: onToggleKeyframe,
                          child: keyframeIcon ?? const _KeyDiamondIcon(),
                        ),
                      ),
                  ],
                ),
              ),
              SizedBox(
                width: leadingControlWidth,
                child: leadingControl ?? const SizedBox.shrink(),
              ),
              values,
            ],
          ),
        ),
      ),
    );
  }
}

class _ScaleLinkButton extends StatelessWidget {
  const _ScaleLinkButton({
    required this.linked,
    required this.enabled,
    required this.onTap,
    super.key,
  });

  final bool linked;
  final bool enabled;
  final VoidCallback onTap;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return _PropertyIconAction(
      enabled: enabled,
      onPressed: onTap,
      child: Opacity(
        opacity: linked ? 1 : 0.68,
        child: Icon(
          linked ? LucideIcons.link : LucideIcons.unlink,
          size: 11,
          color: colors.editorValueText,
        ),
      ),
    );
  }
}

class AnimatedPropertyTextAction extends StatefulWidget {
  const AnimatedPropertyTextAction({
    super.key,
    required this.label,
    required this.enabled,
    required this.onPressed,
  });

  final String label;
  final bool enabled;
  final VoidCallback onPressed;

  @override
  State<AnimatedPropertyTextAction> createState() =>
      _AnimatedPropertyTextActionState();
}

class _AnimatedPropertyTextActionState
    extends State<AnimatedPropertyTextAction> {
  bool _hovered = false;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final enabled = widget.enabled;
    final color = enabled
        ? (_hovered ? colors.primary : colors.editorValueText)
        : colors.mutedForeground.withValues(alpha: 0.45);
    return MouseRegion(
      cursor: enabled ? SystemMouseCursors.click : MouseCursor.defer,
      onEnter: (_) {
        if (enabled) {
          setState(() => _hovered = true);
        }
      },
      onExit: (_) {
        if (_hovered) {
          setState(() => _hovered = false);
        }
      },
      child: GestureDetector(
        behavior: HitTestBehavior.opaque,
        onTap: enabled ? widget.onPressed : null,
        child: AnimatedContainer(
          duration: const Duration(milliseconds: 80),
          curve: Curves.easeOut,
          padding: const EdgeInsets.symmetric(horizontal: 3, vertical: 2),
          decoration: BoxDecoration(
            color: _hovered && enabled
                ? colors.editorValueText.withValues(alpha: 0.12)
                : Colors.transparent,
            borderRadius: BorderRadius.circular(AppDims.radiusSm),
          ),
          child: Text(
            widget.label,
            style: TextStyle(color: color, fontSize: 11, height: 1),
          ),
        ),
      ),
    );
  }
}

class _PropertyIconAction extends StatefulWidget {
  const _PropertyIconAction({
    required this.enabled,
    required this.onPressed,
    required this.child,
    this.tooltip,
    this.selected = false,
    this.width = 14,
    super.key,
  });

  final bool enabled;
  final VoidCallback? onPressed;
  final Widget child;
  final String? tooltip;
  final bool selected;
  final double width;

  @override
  State<_PropertyIconAction> createState() => _PropertyIconActionState();
}

class _PropertyIconActionState extends State<_PropertyIconAction> {
  bool _hovered = false;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final enabled = widget.enabled && widget.onPressed != null;
    final background = widget.selected
        ? Color.lerp(colors.editorControlSurfaceRaised, colors.primary, 0.5)!
        : _hovered && enabled
        ? colors.editorValueText.withValues(alpha: 0.12)
        : Colors.transparent;
    final body = MouseRegion(
      cursor: enabled ? SystemMouseCursors.click : MouseCursor.defer,
      onEnter: (_) {
        if (enabled) {
          setState(() => _hovered = true);
        }
      },
      onExit: (_) {
        if (_hovered) {
          setState(() => _hovered = false);
        }
      },
      child: GestureDetector(
        behavior: HitTestBehavior.opaque,
        onTap: enabled ? widget.onPressed : null,
        child: AnimatedContainer(
          duration: const Duration(milliseconds: 80),
          curve: Curves.easeOut,
          width: widget.width,
          height: 16,
          decoration: BoxDecoration(
            color: background,
            borderRadius: BorderRadius.circular(AppDims.radiusSm),
          ),
          child: IconTheme.merge(
            data: IconThemeData(
              color: widget.selected
                  ? colors.foreground
                  : enabled
                  ? (_hovered ? colors.primary : colors.editorValueText)
                  : colors.mutedForeground.withValues(alpha: 0.45),
              size: 11,
            ),
            child: Center(child: widget.child),
          ),
        ),
      ),
    );
    final tooltip = widget.tooltip;
    if (tooltip == null || tooltip.isEmpty) {
      return body;
    }
    return AppTooltip(message: tooltip, child: body);
  }
}

class _KeyDiamondIcon extends StatelessWidget {
  const _KeyDiamondIcon();

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Transform.rotate(
      angle: 0.7853981633974483,
      child: Container(
        width: 7,
        height: 7,
        decoration: BoxDecoration(
          color: Colors.transparent,
          border: Border.all(color: colors.foreground, width: 1),
        ),
      ),
    );
  }
}

class _LayerTransformComma extends StatelessWidget {
  const _LayerTransformComma();

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return SizedBox(
      width: 6,
      child: Align(
        alignment: Alignment.centerLeft,
        child: Text(
          ',',
          style: TextStyle(
            color: colors.editorValueText,
            fontSize: 11,
            height: 1,
          ),
        ),
      ),
    );
  }
}

class _LayerTransformUnit extends StatelessWidget {
  const _LayerTransformUnit(this.unit);

  final String unit;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return SizedBox(
      width: 11,
      child: Align(
        alignment: Alignment.centerLeft,
        child: Text(
          unit,
          style: TextStyle(
            color: colors.editorValueText,
            fontSize: 11,
            height: 1,
          ),
        ),
      ),
    );
  }
}

class AnimatedPropertyNumericField extends StatefulWidget {
  const AnimatedPropertyNumericField({super.key, required this.model});

  final AnimatedPropertyNumericFieldModel model;

  @override
  State<AnimatedPropertyNumericField> createState() =>
      _AnimatedPropertyNumericFieldState();
}

class _AnimatedPropertyNumericFieldState
    extends State<AnimatedPropertyNumericField> {
  late final TextEditingController _controller;

  @override
  void initState() {
    super.initState();
    _controller = TextEditingController(text: _format(widget.model.value));
  }

  @override
  void didUpdateWidget(covariant AnimatedPropertyNumericField oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (oldWidget.model.value != widget.model.value &&
        !_controllerTextMatchesModel()) {
      _controller.text = _format(widget.model.value);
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
    final shownMin = widget.model.percentMode && widget.model.minValue != null
        ? widget.model.minValue! * 100
        : widget.model.minValue;
    final shownMax = widget.model.percentMode && widget.model.maxValue != null
        ? widget.model.maxValue! * 100
        : widget.model.maxValue;
    return DragInputField(
      fieldKey: ValueKey(widget.model.id),
      controller: _controller,
      enabled: !widget.model.readOnly,
      min: shownMin,
      max: shownMax,
      step: 1,
      wholeNumbers: false,
      decimalPlaces: widget.model.decimals,
      trimTrailingZeros: false,
      filled: true,
      border: Border.all(color: colors.primary),
      borderRadius: BorderRadius.circular(AppDims.radiusSm),
      padding: const EdgeInsets.fromLTRB(4, 1, 4, 2),
      style: TextStyle(color: colors.foreground, fontSize: 11),
      textAlign: TextAlign.left,
      onChanged: (text) => _commitText(text, reformat: false, preview: true),
      onSubmitted: (text) => _commitText(text, reformat: true, preview: false),
      inlineEditing: true,
    );
  }

  void _commitText(
    String text, {
    required bool reformat,
    required bool preview,
  }) {
    final parsed = double.tryParse(text.trim());
    if (parsed == null) {
      if (reformat) {
        _controller.text = _format(widget.model.value);
      }
      return;
    }
    final raw = widget.model.percentMode ? parsed / 100.0 : parsed;
    final minValue = widget.model.minValue;
    final maxValue = widget.model.maxValue;
    final clamped = raw
        .clamp(minValue ?? double.negativeInfinity, maxValue ?? double.infinity)
        .toDouble();
    final epsilon = 0.000001;
    if (preview) {
      if ((clamped - widget.model.value).abs() > epsilon) {
        widget.model.onPreview?.call(clamped);
      }
    } else {
      widget.model.onCommit(clamped);
    }
    if (reformat) {
      _controller.text = _format(clamped);
    }
  }

  String _format(double value) {
    final shown = widget.model.percentMode ? value * 100.0 : value;
    return shown.toStringAsFixed(widget.model.decimals);
  }

  bool _controllerTextMatchesModel() {
    final parsed = double.tryParse(_controller.text.trim());
    if (parsed == null) {
      return false;
    }
    final raw = widget.model.percentMode ? parsed / 100.0 : parsed;
    return (raw - widget.model.value).abs() <= 0.000001;
  }
}
