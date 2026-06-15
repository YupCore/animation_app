import 'dart:async';

import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/animated_property_editor.dart';
import 'package:flutter/widgets.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' hide Column, Expanded, Row;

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
    return AnimatedPropertyIconAction(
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
