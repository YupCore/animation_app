import 'package:flutter/services.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

String formatHexColor(ColorDerivative color) {
  final r = color.red.toRadixString(16).padLeft(2, '0');
  final g = color.green.toRadixString(16).padLeft(2, '0');
  final b = color.blue.toRadixString(16).padLeft(2, '0');
  return '#$r$g$b'.toUpperCase();
}

int? parseHexColor(String raw) {
  var hex = raw.trim();
  if (hex.startsWith('#')) {
    hex = hex.substring(1);
  }
  final validHex = RegExp(r'^[0-9a-fA-F]{6}$');
  if (!validHex.hasMatch(hex)) {
    return null;
  }
  return int.parse(hex, radix: 16);
}

double? parseChannel(String raw) {
  final parsed = double.tryParse(raw.trim());
  if (parsed == null || !parsed.isFinite) {
    return null;
  }
  return parsed.clamp(0.0, 255.0).toDouble();
}

class HexColorInput extends StatelessWidget {
  const HexColorInput({
    required this.value,
    required this.onChanged,
    super.key,
  });

  final String value;
  final ValueChanged<String> onChanged;

  @override
  Widget build(BuildContext context) {
    return LabeledColorInput(
      key: const Key('color-input-hex'),
      label: 'HEX',
      value: value,
      inputFormatters: [TextInputFormatters.hex(hashPrefix: true)],
      onChanged: onChanged,
    );
  }
}

class RgbaChannelInput extends StatelessWidget {
  const RgbaChannelInput({
    required this.label,
    required this.value,
    required this.onChanged,
    super.key,
  });

  final String label;
  final String value;
  final ValueChanged<String> onChanged;

  @override
  Widget build(BuildContext context) {
    return LabeledColorInput(
      key: Key('color-input-${label.toLowerCase()}'),
      label: label,
      value: value,
      keyboardType: TextInputType.number,
      inputFormatters: [TextInputFormatters.integerOnly(min: 0, max: 255)],
      onChanged: onChanged,
    );
  }
}

class LabeledColorInput extends StatefulWidget {
  const LabeledColorInput({
    required this.label,
    required this.value,
    this.onChanged,
    this.inputFormatters,
    this.keyboardType,
    super.key,
  });

  final String label;
  final String value;
  final ValueChanged<String>? onChanged;
  final List<TextInputFormatter>? inputFormatters;
  final TextInputType? keyboardType;

  @override
  State<LabeledColorInput> createState() => _LabeledColorInputState();
}

class _LabeledColorInputState extends State<LabeledColorInput> {
  late final TextEditingController _controller;
  bool _focused = false;

  @override
  void initState() {
    super.initState();
    _controller = TextEditingController(text: widget.value);
  }

  @override
  void didUpdateWidget(LabeledColorInput oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (!_focused && oldWidget.value != widget.value) {
      _controller.text = widget.value;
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
    return Column(
      mainAxisSize: MainAxisSize.min,
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Text(
          widget.label,
          style: TextStyle(
            fontSize: 10,
            fontWeight: FontWeight.w700,
            color: colors.mutedForeground,
            letterSpacing: 0.5,
          ),
        ),
        const SizedBox(height: 3),
        Focus(
          onFocusChange: (focused) {
            setState(() => _focused = focused);
            if (!focused && _controller.text != widget.value) {
              _controller.text = widget.value;
            }
          },
          child: TextField(
            controller: _controller,
            keyboardType: widget.keyboardType,
            inputFormatters: widget.inputFormatters,
            onChanged: (value) {
              if (_focused) {
                widget.onChanged?.call(value);
              }
            },
          ),
        ),
      ],
    );
  }
}
