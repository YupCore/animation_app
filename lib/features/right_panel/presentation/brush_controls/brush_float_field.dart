import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_layout.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_specs.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/dense_brush_text_field.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter/services.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

final TextInputFormatter brushFloatTextInputFormatter =
    TextInputFormatter.withFunction(formatBrushFloatInputEdit);

@visibleForTesting
final RegExp brushFloatInputPattern = RegExp(r'^-?(?:\d+)?(?:\.\d*)?$');

@visibleForTesting
TextEditingValue formatBrushFloatInputEdit(
  TextEditingValue oldValue,
  TextEditingValue newValue,
) {
  if (brushFloatInputPattern.hasMatch(newValue.text)) {
    return newValue;
  }
  return oldValue;
}

@visibleForTesting
double? parseBrushFloatLiveInput(String raw) {
  if (isBrushFloatMeaninglessDraft(raw)) {
    return null;
  }
  return double.tryParse(raw);
}

@visibleForTesting
bool isBrushFloatMeaninglessDraft(String raw) {
  return switch (raw.trim()) {
    '' || '-' || '.' || '-.' => true,
    _ => false,
  };
}

class BrushFloatField extends StatefulWidget {
  const BrushFloatField({
    required this.fieldId,
    required this.label,
    required this.value,
    required this.spec,
    required this.onChanged,
    this.onChangeCommitted,
    super.key,
  });

  final String fieldId;
  final String label;
  final double value;
  final NumericFieldSpec spec;
  final ValueChanged<double> onChanged;
  final ValueChanged<double>? onChangeCommitted;

  @override
  State<BrushFloatField> createState() => _BrushFloatFieldState();
}

class _BrushFloatFieldState extends State<BrushFloatField> {
  late final TextEditingController _controller;
  double? _sliderDraft;
  double? _queuedSliderValue;
  bool _sliderChangeQueued = false;
  bool _focused = false;

  @override
  void initState() {
    super.initState();
    _controller = TextEditingController(text: _format(widget.value));
  }

  @override
  void didUpdateWidget(covariant BrushFloatField oldWidget) {
    super.didUpdateWidget(oldWidget);
    final nextExternalValue = clampBrushFloat(widget.value, widget.spec);
    if (_sliderDraft != null &&
        _valuesEqual(_sliderDraft!, nextExternalValue)) {
      _sliderDraft = null;
    }
    if (!_focused && oldWidget.value != widget.value && _sliderDraft == null) {
      _syncControllerText(nextExternalValue);
    }
  }

  @override
  void dispose() {
    _controller.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final clamped = clampBrushFloat(widget.value, widget.spec);
    final sliderValue = _sliderDraft ?? clamped;
    return BrushControlRow(
      label: widget.label,
      child: Row(
        spacing: AppDims.gapLg,
        children: [
          Expanded(
            child: SizedBox(
              height: brushControlHeight,
              child: Padding(
                padding: const EdgeInsets.symmetric(vertical: 8, horizontal: 4),
                child: _BrushImmediateSlider(
                  key: Key('brush-${widget.fieldId}-slider'),
                  value: sliderValue,
                  min: widget.spec.min,
                  max: widget.spec.max,
                  divisions: widget.spec.divisions,
                  onChanged: _handleSliderChanged,
                  onChangeEnd: _handleSliderCommitted,
                ),
              ),
            ),
          ),
          Focus(
            onFocusChange: (focused) {
              _focused = focused;
              if (!focused) _commitController();
            },
            child: SizedBox(
              width: brushNumberInputWidth,
              child: DenseBrushTextField(
                fieldKey: Key('brush-${widget.fieldId}-input'),
                controller: _controller,
                textAlign: TextAlign.right,
                inputFormatters: [brushFloatTextInputFormatter],
                onChanged: (raw) {
                  final parsed = parseBrushFloatLiveInput(raw);
                  if (parsed == null) return;
                  widget.onChanged(clampBrushFloat(parsed, widget.spec));
                },
                onSubmitted: (_) => _commitController(),
              ),
            ),
          ),
        ],
      ),
    );
  }

  void _commitController() {
    final parsed = parseBrushFloatLiveInput(_controller.text);
    final next = clampBrushFloat(parsed ?? widget.value, widget.spec);
    _controller.text = _format(next);
    final commit = widget.onChangeCommitted;
    if (commit != null) {
      commit(next);
    } else {
      widget.onChanged(next);
    }
  }

  void _handleSliderChanged(double raw) {
    final next = clampBrushFloat(raw, widget.spec);
    _setSliderDraft(next);
    _queueSliderChange(next);
  }

  void _handleSliderCommitted(double value) {
    _queuedSliderValue = null;
    _setSliderDraft(value);
    WidgetsBinding.instance.addPostFrameCallback((_) {
      if (!mounted) return;
      final commit = widget.onChangeCommitted;
      if (commit != null) {
        commit(value);
      } else {
        widget.onChanged(value);
      }
    });
  }

  void _queueSliderChange(double value) {
    _queuedSliderValue = value;
    if (_sliderChangeQueued) return;
    _sliderChangeQueued = true;
    WidgetsBinding.instance.addPostFrameCallback((_) {
      if (!mounted) return;
      _sliderChangeQueued = false;
      final queued = _queuedSliderValue;
      _queuedSliderValue = null;
      if (queued != null) {
        widget.onChanged(queued);
      }
    });
  }

  void _setSliderDraft(double value) {
    if (!_valuesEqual(_sliderDraft, value)) {
      setState(() => _sliderDraft = value);
    }
    _syncControllerText(value);
  }

  void _syncControllerText(double value) {
    if (_focused) return;
    final text = _format(value);
    if (_controller.text != text) {
      _controller.text = text;
    }
  }

  bool _valuesEqual(double? a, double b) {
    return a != null && (a - b).abs() < 0.000001;
  }

  String _format(double value) {
    final safe = clampBrushFloat(value, widget.spec);
    final s = safe.toStringAsFixed(widget.spec.decimals);
    return s.replaceFirst(RegExp(r'\.?0+$'), '');
  }
}

class _BrushImmediateSlider extends StatefulWidget {
  const _BrushImmediateSlider({
    required this.value,
    required this.min,
    required this.max,
    required this.onChanged,
    this.onChangeEnd,
    this.divisions,
    super.key,
  });

  final double value;
  final double min;
  final double max;
  final int? divisions;
  final ValueChanged<double> onChanged;
  final ValueChanged<double>? onChangeEnd;

  @override
  State<_BrushImmediateSlider> createState() => _BrushImmediateSliderState();
}

class _BrushImmediateSliderState extends State<_BrushImmediateSlider> {
  double? _activeValue;

  double get _effectiveValue => _activeValue ?? widget.value;

  @override
  void didUpdateWidget(covariant _BrushImmediateSlider oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (_activeValue != null &&
        (_activeValue! - widget.value).abs() < 0.000001) {
      _activeValue = null;
    }
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final theme = Theme.of(context);
    final scaling = theme.scaling;
    final compTheme = ComponentTheme.maybeOf<SliderTheme>(context);
    final trackHeight = (compTheme?.trackHeight ?? 6) * scaling;
    final thumbSize = (compTheme?.thumbSize ?? 16) * scaling;
    final trackColor = compTheme?.trackColor ?? colors.primary.scaleAlpha(0.2);
    final valueColor = compTheme?.valueColor ?? colors.primary;
    final thumbColor = compTheme?.thumbColor ?? colors.primary;
    final thumbBorderColor =
        compTheme?.thumbBorderColor ?? colors.primary.scaleAlpha(0.5);

    return LayoutBuilder(
      builder: (context, constraints) {
        final width = constraints.maxWidth;
        final normalized = _normalize(_effectiveValue);
        final thumbLeft = normalized * width - thumbSize / 2;
        return GestureDetector(
          behavior: HitTestBehavior.opaque,
          onTapDown: (details) {
            final value = _valueFromDx(details.localPosition.dx, width);
            _emit(value);
            widget.onChangeEnd?.call(value);
          },
          onHorizontalDragStart: (details) =>
              _emit(_valueFromDx(details.localPosition.dx, width)),
          onHorizontalDragUpdate: (details) =>
              _emit(_valueFromDx(details.localPosition.dx, width)),
          onHorizontalDragEnd: (_) => widget.onChangeEnd?.call(_effectiveValue),
          onHorizontalDragCancel: () =>
              widget.onChangeEnd?.call(_effectiveValue),
          child: MouseRegion(
            cursor: SystemMouseCursors.click,
            child: Stack(
              clipBehavior: Clip.none,
              children: [
                Center(
                  child: Container(
                    height: trackHeight,
                    decoration: BoxDecoration(
                      color: trackColor,
                      borderRadius: BorderRadius.circular(theme.radiusSm),
                    ),
                  ),
                ),
                Positioned(
                  left: 0,
                  width: normalized * width,
                  top: 0,
                  bottom: 0,
                  child: Center(
                    child: Container(
                      height: trackHeight,
                      decoration: BoxDecoration(
                        color: valueColor,
                        borderRadius: BorderRadius.circular(theme.radiusSm),
                      ),
                    ),
                  ),
                ),
                Positioned(
                  left: thumbLeft,
                  top: (constraints.maxHeight - thumbSize) / 2,
                  child: Container(
                    width: thumbSize,
                    height: thumbSize,
                    decoration: BoxDecoration(
                      color: thumbColor,
                      shape: BoxShape.circle,
                      border: Border.all(color: thumbBorderColor),
                    ),
                  ),
                ),
              ],
            ),
          ),
        );
      },
    );
  }

  void _emit(double value) {
    if ((_effectiveValue - value).abs() < 0.000001) return;
    setState(() => _activeValue = value);
    widget.onChanged(value);
  }

  double _valueFromDx(double dx, double width) {
    if (width <= 0) return widget.min;
    final normalized = (dx / width).clamp(0.0, 1.0);
    final raw = widget.min + normalized * (widget.max - widget.min);
    return _snap(raw);
  }

  double _normalize(double value) {
    final range = widget.max - widget.min;
    if (range <= 0) return 0;
    return ((value - widget.min) / range).clamp(0.0, 1.0);
  }

  double _snap(double value) {
    final divisions = widget.divisions;
    if (divisions == null || divisions <= 0) return value;
    final normalized = ((value - widget.min) / (widget.max - widget.min)).clamp(
      0.0,
      1.0,
    );
    final snapped = (normalized * divisions).round() / divisions;
    return widget.min + snapped * (widget.max - widget.min);
  }
}
