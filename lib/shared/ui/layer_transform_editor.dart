import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/theme/icons.dart';
import 'package:animation_app/shared/ui/drag_input_field.dart';
import 'package:flutter/widgets.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' hide Column, Expanded, Row;
import 'package:flutter_svg/flutter_svg.dart';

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

class LayerTransformEditor extends StatelessWidget {
  const LayerTransformEditor({
    required this.value,
    required this.onCommit,
    this.onPreview,
    this.readOnly = false,
    this.showStopwatch = true,
    this.showReset = false,
    this.onReset,
    this.keyPrefix = 'layer-transform',
    this.compact = false,
    super.key,
  });

  final LayerTransformEditorValue value;
  final ValueChanged<LayerTransformEditorValue> onCommit;
  final ValueChanged<LayerTransformEditorValue>? onPreview;
  final bool readOnly;
  final bool showStopwatch;
  final bool showReset;
  final VoidCallback? onReset;
  final String keyPrefix;
  final bool compact;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final spacing = compact ? 4.0 : AppDims.gapSm;
    final fieldWidth = compact ? 38.0 : 44.0;
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        if (showReset)
          Padding(
            padding: EdgeInsets.only(bottom: spacing),
            child: Row(
              children: [
                Text('Layer Transform').small.foreground,
                const Spacer(),
                Button.ghost(
                  enabled: !readOnly,
                  onPressed: onReset,
                  child: const Text('Reset').small,
                ),
              ],
            ),
          ),
        _PairRow(
          label: 'Anchor Point',
          showStopwatch: showStopwatch,
          fieldWidth: fieldWidth,
          left: _FieldModel(
            id: '$keyPrefix-anchor-x',
            value: value.anchorX,
            readOnly: readOnly,
            decimals: 1,
            onPreview: (next) => onPreview?.call(
              LayerTransformEditorValue(
                anchorX: next,
                anchorY: value.anchorY,
                positionX: value.positionX,
                positionY: value.positionY,
                scaleX: value.scaleX,
                scaleY: value.scaleY,
                rotationDegrees: value.rotationDegrees,
                opacity: value.opacity,
              ),
            ),
            onCommit: (next) => onCommit(
              LayerTransformEditorValue(
                anchorX: next,
                anchorY: value.anchorY,
                positionX: value.positionX,
                positionY: value.positionY,
                scaleX: value.scaleX,
                scaleY: value.scaleY,
                rotationDegrees: value.rotationDegrees,
                opacity: value.opacity,
              ),
            ),
          ),
          right: _FieldModel(
            id: '$keyPrefix-anchor-y',
            value: value.anchorY,
            readOnly: readOnly,
            decimals: 1,
            onPreview: (next) => onPreview?.call(
              LayerTransformEditorValue(
                anchorX: value.anchorX,
                anchorY: next,
                positionX: value.positionX,
                positionY: value.positionY,
                scaleX: value.scaleX,
                scaleY: value.scaleY,
                rotationDegrees: value.rotationDegrees,
                opacity: value.opacity,
              ),
            ),
            onCommit: (next) => onCommit(
              LayerTransformEditorValue(
                anchorX: value.anchorX,
                anchorY: next,
                positionX: value.positionX,
                positionY: value.positionY,
                scaleX: value.scaleX,
                scaleY: value.scaleY,
                rotationDegrees: value.rotationDegrees,
                opacity: value.opacity,
              ),
            ),
          ),
        ),
        SizedBox(height: spacing),
        _PairRow(
          label: 'Position',
          showStopwatch: showStopwatch,
          fieldWidth: fieldWidth,
          left: _FieldModel(
            id: '$keyPrefix-position-x',
            value: value.positionX,
            readOnly: readOnly,
            decimals: 1,
            onPreview: (next) => onPreview?.call(
              LayerTransformEditorValue(
                anchorX: value.anchorX,
                anchorY: value.anchorY,
                positionX: next,
                positionY: value.positionY,
                scaleX: value.scaleX,
                scaleY: value.scaleY,
                rotationDegrees: value.rotationDegrees,
                opacity: value.opacity,
              ),
            ),
            onCommit: (next) => onCommit(
              LayerTransformEditorValue(
                anchorX: value.anchorX,
                anchorY: value.anchorY,
                positionX: next,
                positionY: value.positionY,
                scaleX: value.scaleX,
                scaleY: value.scaleY,
                rotationDegrees: value.rotationDegrees,
                opacity: value.opacity,
              ),
            ),
          ),
          right: _FieldModel(
            id: '$keyPrefix-position-y',
            value: value.positionY,
            readOnly: readOnly,
            decimals: 1,
            onPreview: (next) => onPreview?.call(
              LayerTransformEditorValue(
                anchorX: value.anchorX,
                anchorY: value.anchorY,
                positionX: value.positionX,
                positionY: next,
                scaleX: value.scaleX,
                scaleY: value.scaleY,
                rotationDegrees: value.rotationDegrees,
                opacity: value.opacity,
              ),
            ),
            onCommit: (next) => onCommit(
              LayerTransformEditorValue(
                anchorX: value.anchorX,
                anchorY: value.anchorY,
                positionX: value.positionX,
                positionY: next,
                scaleX: value.scaleX,
                scaleY: value.scaleY,
                rotationDegrees: value.rotationDegrees,
                opacity: value.opacity,
              ),
            ),
          ),
        ),
        SizedBox(height: spacing),
        _PairRow(
          label: 'Scale',
          showStopwatch: showStopwatch,
          fieldWidth: fieldWidth,
          unit: '%',
          left: _FieldModel(
            id: '$keyPrefix-scale-x',
            value: value.scaleX,
            readOnly: readOnly,
            decimals: 1,
            percentMode: true,
            onPreview: (next) => onPreview?.call(
              LayerTransformEditorValue(
                anchorX: value.anchorX,
                anchorY: value.anchorY,
                positionX: value.positionX,
                positionY: value.positionY,
                scaleX: next,
                scaleY: value.scaleY,
                rotationDegrees: value.rotationDegrees,
                opacity: value.opacity,
              ),
            ),
            onCommit: (next) => onCommit(
              LayerTransformEditorValue(
                anchorX: value.anchorX,
                anchorY: value.anchorY,
                positionX: value.positionX,
                positionY: value.positionY,
                scaleX: next,
                scaleY: value.scaleY,
                rotationDegrees: value.rotationDegrees,
                opacity: value.opacity,
              ),
            ),
          ),
          right: _FieldModel(
            id: '$keyPrefix-scale-y',
            value: value.scaleY,
            readOnly: readOnly,
            decimals: 1,
            percentMode: true,
            onPreview: (next) => onPreview?.call(
              LayerTransformEditorValue(
                anchorX: value.anchorX,
                anchorY: value.anchorY,
                positionX: value.positionX,
                positionY: value.positionY,
                scaleX: value.scaleX,
                scaleY: next,
                rotationDegrees: value.rotationDegrees,
                opacity: value.opacity,
              ),
            ),
            onCommit: (next) => onCommit(
              LayerTransformEditorValue(
                anchorX: value.anchorX,
                anchorY: value.anchorY,
                positionX: value.positionX,
                positionY: value.positionY,
                scaleX: value.scaleX,
                scaleY: next,
                rotationDegrees: value.rotationDegrees,
                opacity: value.opacity,
              ),
            ),
          ),
        ),
        SizedBox(height: spacing),
        _SingleRow(
          label: 'Rotation',
          showStopwatch: showStopwatch,
          fieldWidth: fieldWidth,
          field: _FieldModel(
            id: '$keyPrefix-rotation',
            value: value.rotationDegrees,
            readOnly: readOnly,
            decimals: 1,
            onPreview: (next) => onPreview?.call(
              LayerTransformEditorValue(
                anchorX: value.anchorX,
                anchorY: value.anchorY,
                positionX: value.positionX,
                positionY: value.positionY,
                scaleX: value.scaleX,
                scaleY: value.scaleY,
                rotationDegrees: next,
                opacity: value.opacity,
              ),
            ),
            onCommit: (next) => onCommit(
              LayerTransformEditorValue(
                anchorX: value.anchorX,
                anchorY: value.anchorY,
                positionX: value.positionX,
                positionY: value.positionY,
                scaleX: value.scaleX,
                scaleY: value.scaleY,
                rotationDegrees: next,
                opacity: value.opacity,
              ),
            ),
          ),
        ),
        SizedBox(height: spacing),
        _SingleRow(
          label: 'Opacity',
          showStopwatch: showStopwatch,
          fieldWidth: fieldWidth,
          unit: '%',
          field: _FieldModel(
            id: '$keyPrefix-opacity',
            value: value.opacity,
            readOnly: readOnly,
            decimals: 1,
            percentMode: true,
            minValue: 0,
            maxValue: 1,
            onPreview: (next) => onPreview?.call(
              LayerTransformEditorValue(
                anchorX: value.anchorX,
                anchorY: value.anchorY,
                positionX: value.positionX,
                positionY: value.positionY,
                scaleX: value.scaleX,
                scaleY: value.scaleY,
                rotationDegrees: value.rotationDegrees,
                opacity: next,
              ),
            ),
            onCommit: (next) => onCommit(
              LayerTransformEditorValue(
                anchorX: value.anchorX,
                anchorY: value.anchorY,
                positionX: value.positionX,
                positionY: value.positionY,
                scaleX: value.scaleX,
                scaleY: value.scaleY,
                rotationDegrees: value.rotationDegrees,
                opacity: next,
              ),
            ),
          ),
        ),
        if (!showReset)
          Divider(color: colors.border.withValues(alpha: 0.55), height: 1),
      ],
    );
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
    required this.label,
    required this.showStopwatch,
    required this.fieldWidth,
    required this.left,
    required this.right,
    this.unit,
  });

  final String label;
  final bool showStopwatch;
  final double fieldWidth;
  final _FieldModel left;
  final _FieldModel right;
  final String? unit;

  @override
  Widget build(BuildContext context) {
    return Row(
      children: [
        _RowLabel(label: label, showStopwatch: showStopwatch),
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
    );
  }
}

class _SingleRow extends StatelessWidget {
  const _SingleRow({
    required this.label,
    required this.showStopwatch,
    required this.fieldWidth,
    required this.field,
    this.unit,
  });

  final String label;
  final bool showStopwatch;
  final double fieldWidth;
  final _FieldModel field;
  final String? unit;

  @override
  Widget build(BuildContext context) {
    return Row(
      children: [
        _RowLabel(label: label, showStopwatch: showStopwatch),
        SizedBox(
          width: fieldWidth,
          child: _NumericField(model: field),
        ),
        if (unit != null) _LayerTransformUnit(unit!),
      ],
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
            color: colors.mutedForeground,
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
    return SizedBox(
      width: 11,
      child: Align(
        alignment: Alignment.centerLeft,
        child: Text(unit).xSmall.foreground,
      ),
    );
  }
}

class _RowLabel extends StatelessWidget {
  const _RowLabel({required this.label, required this.showStopwatch});

  final String label;
  final bool showStopwatch;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return SizedBox(
      width: 122,
      child: Row(
        children: [
          if (showStopwatch)
            SvgPicture.asset(
              CustomIcon.stopwatch,
              width: 12,
              height: 12,
              colorFilter: ColorFilter.mode(
                colors.mutedForeground.withValues(alpha: 0.6),
                BlendMode.srcIn,
              ),
            ),
          if (showStopwatch) const SizedBox(width: 6),
          Expanded(child: Text(label).xSmall.foreground),
        ],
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
    if ((clamped - widget.model.value).abs() > epsilon) {
      if (preview) {
        widget.model.onPreview?.call(clamped);
      } else {
        widget.model.onCommit(clamped);
      }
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
