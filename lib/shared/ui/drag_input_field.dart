import 'package:flutter/services.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

enum DragInputDirection { horizontal, vertical }

class DragInputField extends StatefulWidget {
  const DragInputField({
    required this.controller,
    required this.onChanged,
    this.direction = DragInputDirection.horizontal,
    this.min,
    this.max,
    this.step = 1.0,
    this.wholeNumbers = true,
    this.decimalPlaces = 2,
    this.keyboardType,
    this.inputFormatters,
    this.fieldKey,
    this.filled,
    this.border,
    this.borderRadius,
    this.padding,
    this.style,
    this.textAlign = TextAlign.start,
    this.onSubmitted,
    super.key,
  });

  final TextEditingController controller;
  final ValueChanged<String> onChanged;
  final DragInputDirection direction;
  final double? min;
  final double? max;
  final double step;
  final bool wholeNumbers;
  final int decimalPlaces;
  final TextInputType? keyboardType;
  final List<TextInputFormatter>? inputFormatters;
  final Key? fieldKey;
  final bool? filled;
  final Border? border;
  final BorderRadius? borderRadius;
  final EdgeInsetsGeometry? padding;
  final TextStyle? style;
  final TextAlign textAlign;
  final ValueChanged<String>? onSubmitted;

  @override
  State<DragInputField> createState() => _DragInputFieldState();
}

class _DragInputFieldState extends State<DragInputField> {
  double? _dragStartValue;
  Offset? _dragStartPosition;

  @override
  Widget build(BuildContext context) {
    return MouseRegion(
      cursor: switch (widget.direction) {
        DragInputDirection.horizontal => SystemMouseCursors.resizeLeftRight,
        DragInputDirection.vertical => SystemMouseCursors.resizeUpDown,
      },
      child: Listener(
        onPointerDown: (event) {
          _dragStartPosition = event.position;
          _dragStartValue = double.tryParse(widget.controller.text.trim());
        },
        onPointerMove: (event) {
          final startPosition = _dragStartPosition;
          final startValue = _dragStartValue;
          if (startPosition == null || startValue == null) {
            return;
          }
          final delta = switch (widget.direction) {
            DragInputDirection.horizontal =>
              event.position.dx - startPosition.dx,
            DragInputDirection.vertical => startPosition.dy - event.position.dy,
          };
          _writeValue(startValue + delta * widget.step);
        },
        onPointerUp: (_) => _clearDrag(),
        onPointerCancel: (_) => _clearDrag(),
        child: TextField(
          key: widget.fieldKey,
          controller: widget.controller,
          filled: widget.filled,
          border: widget.border,
          borderRadius: widget.borderRadius,
          padding: widget.padding,
          style: widget.style,
          textAlign: widget.textAlign,
          keyboardType:
              widget.keyboardType ??
              (widget.wholeNumbers
                  ? TextInputType.number
                  : const TextInputType.numberWithOptions(decimal: true)),
          inputFormatters:
              widget.inputFormatters ??
              [
                if (widget.wholeNumbers)
                  FilteringTextInputFormatter.digitsOnly
                else
                  FilteringTextInputFormatter.allow(RegExp(r'[0-9.]')),
              ],
          onChanged: widget.onChanged,
          onSubmitted: widget.onSubmitted,
        ),
      ),
    );
  }

  void _writeValue(double rawValue) {
    var value = rawValue;
    final min = widget.min;
    final max = widget.max;
    if (min != null && value < min) {
      value = min;
    }
    if (max != null && value > max) {
      value = max;
    }

    final text = widget.wholeNumbers
        ? value.round().toString()
        : value.toStringAsFixed(widget.decimalPlaces);
    if (text == widget.controller.text) {
      return;
    }
    widget.controller.value = TextEditingValue(
      text: text,
      selection: TextSelection.collapsed(offset: text.length),
    );
    widget.onChanged(text);
  }

  void _clearDrag() {
    _dragStartPosition = null;
    _dragStartValue = null;
  }
}
