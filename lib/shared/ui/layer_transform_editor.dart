import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/theme/icons.dart';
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
          left: _FieldModel(
            id: '$keyPrefix-anchor-x',
            value: value.anchorX,
            readOnly: readOnly,
            decimals: 2,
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
            decimals: 2,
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
          left: _FieldModel(
            id: '$keyPrefix-position-x',
            value: value.positionX,
            readOnly: readOnly,
            decimals: 2,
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
            decimals: 2,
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
          left: _FieldModel(
            id: '$keyPrefix-scale-x',
            value: value.scaleX,
            readOnly: readOnly,
            decimals: 2,
            percentMode: true,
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
            decimals: 2,
            percentMode: true,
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
          field: _FieldModel(
            id: '$keyPrefix-rotation',
            value: value.rotationDegrees,
            readOnly: readOnly,
            decimals: 2,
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
          field: _FieldModel(
            id: '$keyPrefix-opacity',
            value: value.opacity,
            readOnly: readOnly,
            decimals: 2,
            percentMode: true,
            minValue: 0,
            maxValue: 1,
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
  final ValueChanged<double> onCommit;
}

class _PairRow extends StatelessWidget {
  const _PairRow({
    required this.label,
    required this.showStopwatch,
    required this.left,
    required this.right,
  });

  final String label;
  final bool showStopwatch;
  final _FieldModel left;
  final _FieldModel right;

  @override
  Widget build(BuildContext context) {
    return Row(
      children: [
        _RowLabel(label: label, showStopwatch: showStopwatch),
        Expanded(child: _NumericField(model: left)),
        const SizedBox(width: 4),
        Expanded(child: _NumericField(model: right)),
      ],
    );
  }
}

class _SingleRow extends StatelessWidget {
  const _SingleRow({
    required this.label,
    required this.showStopwatch,
    required this.field,
  });

  final String label;
  final bool showStopwatch;
  final _FieldModel field;

  @override
  Widget build(BuildContext context) {
    return Row(
      children: [
        _RowLabel(label: label, showStopwatch: showStopwatch),
        const Spacer(),
        SizedBox(width: 100, child: _NumericField(model: field)),
      ],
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
  late final FocusNode _focusNode;

  @override
  void initState() {
    super.initState();
    _controller = TextEditingController(text: _format(widget.model.value));
    _focusNode = FocusNode(debugLabel: widget.model.id);
    _focusNode.addListener(_handleFocusChange);
  }

  @override
  void didUpdateWidget(covariant _NumericField oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (!_focusNode.hasFocus && oldWidget.model.value != widget.model.value) {
      _controller.text = _format(widget.model.value);
    }
  }

  @override
  void dispose() {
    _focusNode.removeListener(_handleFocusChange);
    _controller.dispose();
    _focusNode.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return TextField(
      key: ValueKey(widget.model.id),
      controller: _controller,
      focusNode: _focusNode,
      filled: true,
      enabled: !widget.model.readOnly,
      border: Border.all(color: colors.border),
      borderRadius: BorderRadius.circular(AppDims.radiusSm),
      padding: const EdgeInsets.fromLTRB(4, 1, 4, 2),
      style: TextStyle(color: colors.foreground, fontSize: 11),
      cursorColor: colors.primary,
      cursorHeight: 12,
      maxLines: 1,
      textAlign: TextAlign.right,
      onSubmitted: (_) => _commit(),
    );
  }

  void _handleFocusChange() {
    if (!_focusNode.hasFocus) {
      _commit();
    }
  }

  void _commit() {
    final parsed = double.tryParse(_controller.text.trim());
    if (parsed == null) {
      _controller.text = _format(widget.model.value);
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
      widget.model.onCommit(clamped);
    }
    _controller.text = _format(clamped);
  }

  String _format(double value) {
    final shown = widget.model.percentMode ? value * 100.0 : value;
    final fixed = shown.toStringAsFixed(widget.model.decimals);
    return fixed.replaceFirst(RegExp(r'\.?0+$'), '');
  }
}
