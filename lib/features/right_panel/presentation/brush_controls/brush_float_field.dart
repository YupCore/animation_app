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
  bool _focused = false;

  @override
  void initState() {
    super.initState();
    _controller = TextEditingController(text: _format(widget.value));
  }

  @override
  void didUpdateWidget(covariant BrushFloatField oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (!_focused && oldWidget.value != widget.value) {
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
    final clamped = clampBrushFloat(widget.value, widget.spec);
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
                child: Slider(
                  key: Key('brush-${widget.fieldId}-slider'),
                  value: SliderValue.single(clamped),
                  min: widget.spec.min,
                  max: widget.spec.max,
                  divisions: widget.spec.divisions,
                  onChanged: (next) => widget.onChanged(
                    clampBrushFloat(next.value, widget.spec),
                  ),
                  onChangeEnd: (next) {
                    final value = clampBrushFloat(next.value, widget.spec);
                    widget.onChangeCommitted?.call(value);
                  },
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

  String _format(double value) {
    final safe = clampBrushFloat(value, widget.spec);
    final s = safe.toStringAsFixed(widget.spec.decimals);
    return s.replaceFirst(RegExp(r'\.?0+$'), '');
  }
}
