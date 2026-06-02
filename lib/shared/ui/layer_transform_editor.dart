import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/theme/icons.dart';
import 'package:animation_app/shared/ui/drag_input_field.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_svg/flutter_svg.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' hide Column, Expanded, Row;

enum LayerTransformEditorLayout { inspector, timelineTree }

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
    this.showReset = false,
    this.onReset,
    this.onResetValue,
    this.keyPrefix = 'layer-transform',
    this.compact = false,
    this.layout = LayerTransformEditorLayout.inspector,
    this.timelineLeadingWidth = 0,
    this.onCollapse,
    super.key,
  });

  final LayerTransformEditorValue value;
  final ValueChanged<LayerTransformEditorValue> onCommit;
  final ValueChanged<LayerTransformEditorValue>? onPreview;
  final bool readOnly;
  final bool showStopwatch;
  final bool showReset;
  final VoidCallback? onReset;
  final ValueChanged<LayerTransformEditorValue>? onResetValue;
  final String keyPrefix;
  final bool compact;
  final LayerTransformEditorLayout layout;
  final double timelineLeadingWidth;
  final VoidCallback? onCollapse;

  @override
  State<LayerTransformEditor> createState() => _LayerTransformEditorState();
}

class _LayerTransformEditorState extends State<LayerTransformEditor> {
  late LayerTransformEditorValue _draft;
  bool _scaleLinked = true;
  bool _hasLocalDraft = false;

  bool get _isTimelineTree =>
      widget.layout == LayerTransformEditorLayout.timelineTree;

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
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        if (_isTimelineTree) _buildTimelineHeader(),
        if (!_isTimelineTree && widget.showReset)
          Padding(
            padding: EdgeInsets.only(bottom: spacing),
            child: Row(
              children: [
                Text('Layer Transform').small.foreground,
                const Spacer(),
                _TransformTextAction(
                  label: 'Reset',
                  enabled: !widget.readOnly,
                  onPressed: _handleReset,
                ),
              ],
            ),
          ),
        _PairRow(
          layout: widget.layout,
          timelineLeadingWidth: widget.timelineLeadingWidth,
          label: 'Anchor Point',
          showStopwatch: widget.showStopwatch,
          fieldWidth: fieldWidth,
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
          layout: widget.layout,
          timelineLeadingWidth: widget.timelineLeadingWidth,
          label: 'Position',
          showStopwatch: widget.showStopwatch,
          fieldWidth: fieldWidth,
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
          layout: widget.layout,
          timelineLeadingWidth: widget.timelineLeadingWidth,
          label: 'Scale',
          showStopwatch: widget.showStopwatch,
          fieldWidth: fieldWidth,
          unit: '%',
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
          layout: widget.layout,
          timelineLeadingWidth: widget.timelineLeadingWidth,
          label: 'Rotation',
          showStopwatch: widget.showStopwatch,
          fieldWidth: fieldWidth,
          field: _field(
            id: '${widget.keyPrefix}-rotation',
            value: _draft.rotationDegrees,
            decimals: 1,
            onPreview: (next) =>
                _apply(_draft.copyWith(rotationDegrees: next), commit: false),
            onCommit: (next) => _apply(_draft.copyWith(rotationDegrees: next)),
          ),
        ),
        SizedBox(height: spacing),
        _SingleRow(
          layout: widget.layout,
          timelineLeadingWidth: widget.timelineLeadingWidth,
          label: 'Opacity',
          showStopwatch: widget.showStopwatch,
          fieldWidth: fieldWidth,
          unit: '%',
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
        if (!_isTimelineTree && !widget.showReset)
          Divider(color: colors.border.withValues(alpha: 0.55), height: 1),
      ],
    );
  }

  Widget _buildTimelineHeader() {
    return SizedBox(
      height: AppDims.timelineTransformTreeRowHeight,
      child: Row(
        children: [
          SizedBox(width: widget.timelineLeadingWidth),
          _TransformIconAction(
            width: 16,
            enabled: widget.onCollapse != null,
            onPressed: widget.onCollapse,
            child: const Icon(LucideIcons.chevronDown, size: 13),
          ),
          Text('Transform').xSmall.foreground,
          const SizedBox(width: 8),
          _TransformTextAction(
            label: 'Reset',
            enabled: !widget.readOnly,
            onPressed: _handleReset,
          ),
        ],
      ),
    );
  }

  _FieldModel _field({
    required String id,
    required double value,
    required int decimals,
    required ValueChanged<double> onPreview,
    required ValueChanged<double> onCommit,
    bool percentMode = false,
    double? minValue,
    double? maxValue,
  }) {
    return _FieldModel(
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
        widget.onCommit(next);
      }
      return;
    }
    setState(() {
      _draft = next;
      _hasLocalDraft = true;
    });
    if (commit) {
      widget.onCommit(next);
    } else {
      widget.onPreview?.call(next);
    }
  }
}

class _FieldModel {
  const _FieldModel({
    required this.id,
    required this.value,
    required this.readOnly,
    required this.decimals,
    required this.onPreview,
    required this.onCommit,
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
    required this.layout,
    required this.timelineLeadingWidth,
    required this.label,
    required this.showStopwatch,
    required this.fieldWidth,
    required this.left,
    required this.right,
    this.unit,
    this.leadingControl,
  });

  final LayerTransformEditorLayout layout;
  final double timelineLeadingWidth;
  final String label;
  final bool showStopwatch;
  final double fieldWidth;
  final _FieldModel left;
  final _FieldModel right;
  final String? unit;
  final Widget? leadingControl;

  @override
  Widget build(BuildContext context) {
    return _PropertyRow(
      layout: layout,
      timelineLeadingWidth: timelineLeadingWidth,
      label: label,
      showStopwatch: showStopwatch,
      leadingControl: leadingControl,
      values: Row(
        mainAxisSize: MainAxisSize.min,
        children: [
          SizedBox(
            width: fieldWidth,
            child: _NumericField(model: left),
          ),
          const _LayerTransformComma(),
          SizedBox(
            width: fieldWidth,
            child: _NumericField(model: right),
          ),
          if (unit != null) _LayerTransformUnit(unit!),
        ],
      ),
    );
  }
}

class _SingleRow extends StatelessWidget {
  const _SingleRow({
    required this.layout,
    required this.timelineLeadingWidth,
    required this.label,
    required this.showStopwatch,
    required this.fieldWidth,
    required this.field,
    this.unit,
  });

  final LayerTransformEditorLayout layout;
  final double timelineLeadingWidth;
  final String label;
  final bool showStopwatch;
  final double fieldWidth;
  final _FieldModel field;
  final String? unit;

  @override
  Widget build(BuildContext context) {
    return _PropertyRow(
      layout: layout,
      timelineLeadingWidth: timelineLeadingWidth,
      label: label,
      showStopwatch: showStopwatch,
      values: Row(
        mainAxisSize: MainAxisSize.min,
        children: [
          SizedBox(
            width: fieldWidth,
            child: _NumericField(model: field),
          ),
          if (unit != null) _LayerTransformUnit(unit!),
        ],
      ),
    );
  }
}

class _PropertyRow extends StatelessWidget {
  const _PropertyRow({
    required this.layout,
    required this.timelineLeadingWidth,
    required this.label,
    required this.showStopwatch,
    required this.values,
    this.leadingControl,
  });

  final LayerTransformEditorLayout layout;
  final double timelineLeadingWidth;
  final String label;
  final bool showStopwatch;
  final Widget values;
  final Widget? leadingControl;

  bool get _isTimelineTree => layout == LayerTransformEditorLayout.timelineTree;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return SizedBox(
      height: _isTimelineTree ? AppDims.timelineTransformTreeRowHeight : null,
      child: Row(
        children: [
          if (_isTimelineTree) SizedBox(width: timelineLeadingWidth + 16),
          SizedBox(
            width: _isTimelineTree ? 93 : 122,
            child: Row(
              children: [
                if (showStopwatch)
                  SvgPicture.asset(
                    CustomIcon.stopwatch,
                    width: 12,
                    height: 12,
                    colorFilter: ColorFilter.mode(
                      colors.mutedForeground.withValues(alpha: 0.62),
                      BlendMode.srcIn,
                    ),
                  ),
                if (showStopwatch) const SizedBox(width: 5),
                Expanded(
                  child: Text(label).xSmall.singleLine.ellipsis.foreground,
                ),
              ],
            ),
          ),
          SizedBox(width: 14, child: leadingControl ?? const SizedBox.shrink()),
          values,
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
    return _TransformIconAction(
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

class _TransformTextAction extends StatefulWidget {
  const _TransformTextAction({
    required this.label,
    required this.enabled,
    required this.onPressed,
  });

  final String label;
  final bool enabled;
  final VoidCallback onPressed;

  @override
  State<_TransformTextAction> createState() => _TransformTextActionState();
}

class _TransformTextActionState extends State<_TransformTextAction> {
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

class _TransformIconAction extends StatefulWidget {
  const _TransformIconAction({
    required this.enabled,
    required this.onPressed,
    required this.child,
    this.width = 14,
  });

  final bool enabled;
  final VoidCallback? onPressed;
  final Widget child;
  final double width;

  @override
  State<_TransformIconAction> createState() => _TransformIconActionState();
}

class _TransformIconActionState extends State<_TransformIconAction> {
  bool _hovered = false;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final enabled = widget.enabled && widget.onPressed != null;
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
          width: widget.width,
          height: 16,
          decoration: BoxDecoration(
            color: _hovered && enabled
                ? colors.editorValueText.withValues(alpha: 0.12)
                : Colors.transparent,
            borderRadius: BorderRadius.circular(AppDims.radiusSm),
          ),
          child: IconTheme.merge(
            data: IconThemeData(
              color: enabled
                  ? (_hovered ? colors.primary : colors.editorValueText)
                  : colors.mutedForeground.withValues(alpha: 0.45),
              size: 11,
            ),
            child: Center(child: widget.child),
          ),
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

class _NumericField extends StatefulWidget {
  const _NumericField({required this.model});

  final _FieldModel model;

  @override
  State<_NumericField> createState() => _NumericFieldState();
}

class _NumericFieldState extends State<_NumericField> {
  late final TextEditingController _controller;

  @override
  void initState() {
    super.initState();
    _controller = TextEditingController(text: _format(widget.model.value));
  }

  @override
  void didUpdateWidget(covariant _NumericField oldWidget) {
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
