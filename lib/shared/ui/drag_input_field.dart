import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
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
    this.enabled = true,
    this.inlineEditing = false,
    this.trimTrailingZeros = true,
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
  final bool enabled;
  final bool inlineEditing;
  final bool trimTrailingZeros;

  @override
  State<DragInputField> createState() => _DragInputFieldState();
}

class _DragInputFieldState extends State<DragInputField> {
  late final FocusNode _focusNode;
  double? _dragStartValue;
  Offset? _dragStartPosition;
  bool _dragMoved = false;
  bool _editing = false;
  bool _disposed = false;
  bool _hovered = false;

  @override
  void initState() {
    super.initState();
    _focusNode = FocusNode(debugLabel: 'drag-input-field');
    _focusNode.addListener(_handleFocusChange);
    widget.controller.addListener(_handleControllerChanged);
  }

  @override
  void didUpdateWidget(covariant DragInputField oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (oldWidget.controller != widget.controller) {
      oldWidget.controller.removeListener(_handleControllerChanged);
      widget.controller.addListener(_handleControllerChanged);
    }
  }

  @override
  void dispose() {
    _disposed = true;
    _clearDrag();
    _hovered = false;
    widget.controller.removeListener(_handleControllerChanged);
    _focusNode.removeListener(_handleFocusChange);
    _focusNode.dispose();
    super.dispose();
  }

  @override
  void deactivate() {
    _clearDrag();
    _hovered = false;
    super.deactivate();
  }

  @override
  Widget build(BuildContext context) {
    if (!widget.inlineEditing) {
      return _buildLegacyField(context);
    }
    if (_editing && widget.enabled) {
      return _buildEditor(context);
    }
    return _buildDisplay(context);
  }

  Widget _buildLegacyField(BuildContext context) {
    return MouseRegion(
      cursor: switch (widget.direction) {
        DragInputDirection.horizontal => SystemMouseCursors.resizeLeftRight,
        DragInputDirection.vertical => SystemMouseCursors.resizeUpDown,
      },
      child: Listener(
        onPointerDown: (event) {
          if (!widget.enabled) {
            return;
          }
          _dragStartPosition = event.position;
          _dragStartValue = _parseCurrentValue();
        },
        onPointerMove: (event) {
          if (!widget.enabled) {
            return;
          }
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
        onPointerCancel: (_) {
          if (widget.enabled && _dragMoved) {
            _submitCurrentText();
          }
          _clearDrag();
        },
        child: _buildTextField(
          context,
          focusNode: null,
          filled: widget.filled,
          border: widget.border,
          borderRadius: widget.borderRadius,
          padding: widget.padding,
          style: widget.style,
          onSubmitted: widget.onSubmitted,
        ),
      ),
    );
  }

  Widget _buildDisplay(BuildContext context) {
    final colors = ColorScheme.of(context);
    final textColor = widget.enabled
        ? (_hovered ? colors.primary : colors.editorValueText)
        : colors.mutedForeground.withValues(alpha: 0.55);
    final baseStyle = widget.style ?? TextStyle(fontSize: 11);
    final textStyle = baseStyle.copyWith(color: textColor);
    final alignment = switch (widget.textAlign) {
      TextAlign.center => Alignment.center,
      TextAlign.right || TextAlign.end => Alignment.centerRight,
      _ => Alignment.centerLeft,
    };

    return MouseRegion(
      cursor: switch (widget.direction) {
        DragInputDirection.horizontal => SystemMouseCursors.resizeLeftRight,
        DragInputDirection.vertical => SystemMouseCursors.resizeUpDown,
      },
      onEnter: (_) {
        if (widget.enabled && !_hovered) {
          setState(() => _hovered = true);
        }
      },
      onExit: (_) {
        if (_hovered) {
          setState(() => _hovered = false);
        }
      },
      child: Listener(
        behavior: HitTestBehavior.opaque,
        onPointerDown: (event) {
          if (!widget.enabled) {
            return;
          }
          _dragStartPosition = event.position;
          _dragStartValue = _parseCurrentValue();
          _dragMoved = false;
        },
        onPointerMove: (event) {
          if (!widget.enabled) {
            return;
          }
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
          if (delta.abs() < 1) {
            return;
          }
          _dragMoved = true;
          _writeValue(startValue + delta * widget.step);
        },
        onPointerUp: (_) {
          if (widget.enabled) {
            if (_dragMoved) {
              _submitCurrentText();
            } else {
              _enterEditing();
            }
          }
          _clearDrag();
        },
        onPointerCancel: (_) => _clearDrag(),
        child: Container(
          key: widget.fieldKey,
          alignment: alignment,
          constraints: const BoxConstraints(minHeight: 18),
          padding:
              widget.padding ??
              const EdgeInsets.symmetric(horizontal: 2, vertical: 1),
          decoration: BoxDecoration(
            color: Colors.transparent,
            border: Border.all(color: Colors.transparent),
            borderRadius:
                widget.borderRadius ?? BorderRadius.circular(AppDims.radiusSm),
          ),
          child: Text(
            widget.controller.text,
            maxLines: 1,
            overflow: TextOverflow.clip,
            textAlign: widget.textAlign,
            style: textStyle,
          ),
        ),
      ),
    );
  }

  Widget _buildEditor(BuildContext context) {
    final colors = ColorScheme.of(context);
    final editStyle =
        widget.style ??
        TextStyle(color: colors.foreground, fontSize: 11, height: 1.1);
    return _buildTextField(
      context,
      focusNode: _focusNode,
      filled: widget.filled ?? true,
      border:
          widget.border ??
          Border.all(color: colors.primary, width: AppDims.dividerThickness),
      borderRadius:
          widget.borderRadius ?? BorderRadius.circular(AppDims.radiusSm),
      padding: widget.padding ?? const EdgeInsets.fromLTRB(3, 1, 3, 2),
      style: editStyle.copyWith(color: editStyle.color ?? colors.foreground),
      onSubmitted: (_) => _submitEditing(),
    );
  }

  Widget _buildTextField(
    BuildContext context, {
    required FocusNode? focusNode,
    required bool? filled,
    required Border? border,
    required BorderRadius? borderRadius,
    required EdgeInsetsGeometry? padding,
    required TextStyle? style,
    required ValueChanged<String>? onSubmitted,
  }) {
    return TextField(
      key: widget.fieldKey,
      controller: widget.controller,
      focusNode: focusNode,
      enabled: widget.enabled,
      filled: filled,
      border: border,
      borderRadius: borderRadius,
      padding: padding,
      style: style,
      textAlign: widget.textAlign,
      keyboardType:
          widget.keyboardType ??
          (widget.wholeNumbers
              ? TextInputType.number
              : const TextInputType.numberWithOptions(
                  decimal: true,
                  signed: true,
                )),
      inputFormatters:
          widget.inputFormatters ??
          [
            if (widget.wholeNumbers)
              FilteringTextInputFormatter.allow(RegExp(r'[-0-9]'))
            else
              FilteringTextInputFormatter.allow(RegExp(r'[-0-9.]')),
          ],
      onChanged: widget.onChanged,
      onSubmitted: onSubmitted,
    );
  }

  void _writeValue(double rawValue) {
    if (!mounted || _disposed) {
      return;
    }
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
        : _formatDecimalValue(value);
    final currentText = _safeControllerText();
    if (currentText == null || text == currentText) {
      return;
    }
    if (!_safeSetControllerText(text)) {
      _clearDrag();
      return;
    }
    widget.onChanged(text);
    if (mounted && !_editing) {
      setState(() {});
    }
  }

  double? _parseCurrentValue() {
    final text = _safeControllerText();
    if (text == null) {
      return null;
    }
    return double.tryParse(text.trim());
  }

  String _trimTrailingZeros(String text) {
    return text.replaceFirst(RegExp(r'\.?0+$'), '');
  }

  String _formatDecimalValue(double value) {
    final fixed = value.toStringAsFixed(widget.decimalPlaces);
    return widget.trimTrailingZeros ? _trimTrailingZeros(fixed) : fixed;
  }

  void _enterEditing() {
    if (_editing) {
      return;
    }
    setState(() {
      _editing = true;
      _hovered = false;
    });
    WidgetsBinding.instance.addPostFrameCallback((_) {
      if (!mounted || !_editing) {
        return;
      }
      _focusNode.requestFocus();
      final text = _safeControllerText();
      if (text == null) {
        return;
      }
      _safeSetControllerSelection(
        TextSelection(baseOffset: 0, extentOffset: text.length),
      );
    });
  }

  void _submitEditing() {
    _submitCurrentText();
    _exitEditing();
  }

  void _submitCurrentText() {
    final text = _safeControllerText();
    if (text != null) {
      widget.onSubmitted?.call(text);
    }
  }

  void _exitEditing() {
    if (!_editing) {
      return;
    }
    setState(() {
      _editing = false;
      _hovered = false;
    });
    _focusNode.unfocus();
  }

  void _handleFocusChange() {
    if (!_focusNode.hasFocus && _editing) {
      final text = _safeControllerText();
      if (text != null) {
        widget.onSubmitted?.call(text);
      }
      setState(() {
        _editing = false;
        _hovered = false;
      });
    }
  }

  void _handleControllerChanged() {
    if (mounted && !_disposed && !_editing) {
      setState(() {});
    }
  }

  String? _safeControllerText() {
    if (_disposed) {
      return null;
    }
    try {
      return widget.controller.text;
    } on FlutterError {
      return null;
    }
  }

  bool _safeSetControllerText(String text) {
    if (_disposed) {
      return false;
    }
    try {
      widget.controller.value = TextEditingValue(
        text: text,
        selection: TextSelection.collapsed(offset: text.length),
      );
      return true;
    } on FlutterError {
      return false;
    }
  }

  bool _safeSetControllerSelection(TextSelection selection) {
    if (_disposed) {
      return false;
    }
    try {
      widget.controller.selection = selection;
      return true;
    } on FlutterError {
      return false;
    }
  }

  void _clearDrag() {
    _dragStartPosition = null;
    _dragStartValue = null;
    _dragMoved = false;
  }
}
