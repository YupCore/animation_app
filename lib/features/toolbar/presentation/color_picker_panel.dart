import 'package:flutter/services.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class ColorPickerPanel extends StatefulWidget {
  final ColorDerivative value;
  final ValueChanged<ColorDerivative> onChanged;
  final ValueChanged<ColorDerivative>? onChanging;

  /// When non-null, the panel listens for external slot/value changes
  /// (e.g. user clicked the other swatch while this popover is open).
  final ValueNotifier<ColorDerivative>? externalValue;

  const ColorPickerPanel({
    super.key,
    required this.value,
    required this.onChanged,
    this.onChanging,
    this.externalValue,
  });

  @override
  State<ColorPickerPanel> createState() => _ColorPickerPanelState();
}

class _ColorPickerPanelState extends State<ColorPickerPanel> {
  late ColorDerivative _value;

  @override
  void initState() {
    super.initState();
    _value = widget.value;
    widget.externalValue?.addListener(_onExternalChange);
  }

  @override
  void dispose() {
    widget.externalValue?.removeListener(_onExternalChange);
    super.dispose();
  }

  void _onExternalChange() {
    final v = widget.externalValue?.value;
    if (v != null && v != _value) {
      setState(() => _value = v);
    }
  }

  void _update(ColorDerivative color, {required bool commit}) {
    if (color != _value) {
      setState(() => _value = color);
    }
    if (commit) {
      widget.onChanged(color);
    } else {
      widget.onChanging?.call(color);
    }
  }

  HSVColor get _hsv => _value.toHSVColor();

  String get _hexString {
    final r = _value.red.toRadixString(16).padLeft(2, '0');
    final g = _value.green.toRadixString(16).padLeft(2, '0');
    final b = _value.blue.toRadixString(16).padLeft(2, '0');
    return '#$r$g$b'.toUpperCase();
  }

  @override
  Widget build(BuildContext context) {
    final radius = Theme.of(context).radiusSmRadius;

    final colors = ColorScheme.of(context);
    return RepaintBoundary(
      child: Container(
        width: 252,
        padding: const EdgeInsets.all(12),
        decoration: BoxDecoration(
          color: colors.card,
          borderRadius: BorderRadius.circular(8),
          border: Border.all(color: colors.muted),
        ),
        child: Column(
          mainAxisSize: MainAxisSize.min,
          crossAxisAlignment: CrossAxisAlignment.stretch,
          spacing: 10,
          children: [
            // 2D saturation/value gradient
            AspectRatio(
              aspectRatio: 1,
              child: HSVColorSlider(
                value: _hsv,
                sliderType: HSVColorSliderType.satVal,
                radius: radius,
                onChanging: (hsv) => _update(
                  _value
                      .changeToHSVSaturation(hsv.saturation)
                      .changeToHSVValue(hsv.value),
                  commit: false,
                ),
                onChanged: (hsv) => _update(
                  _value
                      .changeToHSVSaturation(hsv.saturation)
                      .changeToHSVValue(hsv.value),
                  commit: true,
                ),
              ),
            ),
            // Hue strip
            SizedBox(
              height: 18,
              child: HSVColorSlider(
                value: _hsv.withSaturation(1).withValue(1),
                sliderType: HSVColorSliderType.hue,
                reverse: true,
                radius: radius,
                onChanging: (hsv) =>
                    _update(_value.changeToHSVHue(hsv.hue), commit: false),
                onChanged: (hsv) =>
                    _update(_value.changeToHSVHue(hsv.hue), commit: true),
              ),
            ),
            // Alpha strip
            SizedBox(
              height: 18,
              child: HSVColorSlider(
                value: _hsv,
                sliderType: HSVColorSliderType.alpha,
                reverse: true,
                radius: radius,
                onChanging: (hsv) =>
                    _update(_value.changeToOpacity(hsv.alpha), commit: false),
                onChanged: (hsv) =>
                    _update(_value.changeToOpacity(hsv.alpha), commit: true),
              ),
            ),
            // HEX row
            Row(
              spacing: 8,
              crossAxisAlignment: CrossAxisAlignment.end,
              children: [
                Expanded(
                  child: _LabeledInput(
                    label: 'HEX',
                    value: _hexString,
                    inputFormatters: [
                      TextInputFormatters.hex(hashPrefix: true),
                    ],
                    onChanged: (val) {
                      var hex = val.trim();
                      if (hex.startsWith('#')) hex = hex.substring(1);
                      if (hex.length == 6) {
                        final r = int.parse(hex.substring(0, 2), radix: 16);
                        final g = int.parse(hex.substring(2, 4), radix: 16);
                        final b = int.parse(hex.substring(4, 6), radix: 16);
                        _update(
                          _value
                              .changeToColorRed(r.toDouble())
                              .changeToColorGreen(g.toDouble())
                              .changeToColorBlue(b.toDouble()),
                          commit: true,
                        );
                      }
                    },
                  ),
                ),
                _EyeDropper(
                  onPicked: (color) =>
                      _update(ColorDerivative.fromColor(color), commit: true),
                ),
              ],
            ),
            // RGBA row
            Row(
              spacing: 6,
              children: [
                Expanded(
                  child: _LabeledInput(
                    label: 'R',
                    value: _value.red.toString(),
                    keyboardType: TextInputType.number,
                    inputFormatters: [
                      TextInputFormatters.integerOnly(min: 0, max: 255),
                    ],
                    onChanged: (val) {
                      final v = double.tryParse(val)?.clamp(0.0, 255.0);
                      if (v != null) {
                        _update(_value.changeToColorRed(v), commit: true);
                      }
                    },
                  ),
                ),
                Expanded(
                  child: _LabeledInput(
                    label: 'G',
                    value: _value.green.toString(),
                    keyboardType: TextInputType.number,
                    inputFormatters: [
                      TextInputFormatters.integerOnly(min: 0, max: 255),
                    ],
                    onChanged: (val) {
                      final v = double.tryParse(val)?.clamp(0.0, 255.0);
                      if (v != null) {
                        _update(_value.changeToColorGreen(v), commit: true);
                      }
                    },
                  ),
                ),
                Expanded(
                  child: _LabeledInput(
                    label: 'B',
                    value: _value.blue.toString(),
                    keyboardType: TextInputType.number,
                    inputFormatters: [
                      TextInputFormatters.integerOnly(min: 0, max: 255),
                    ],
                    onChanged: (val) {
                      final v = double.tryParse(val)?.clamp(0.0, 255.0);
                      if (v != null) {
                        _update(_value.changeToColorBlue(v), commit: true);
                      }
                    },
                  ),
                ),
                Expanded(
                  child: _LabeledInput(
                    label: 'A',
                    value: (_value.opacity * 255).round().toString(),
                    keyboardType: TextInputType.number,
                    inputFormatters: [
                      TextInputFormatters.integerOnly(min: 0, max: 255),
                    ],
                    onChanged: (val) {
                      final v = double.tryParse(val)?.clamp(0.0, 255.0);
                      if (v != null) {
                        _update(
                          _value.changeToOpacity(v / 255.0),
                          commit: true,
                        );
                      }
                    },
                  ),
                ),
              ],
            ),
          ],
        ),
      ),
    );
  }
}

/// Text input with a small label above it.
class _LabeledInput extends StatefulWidget {
  final String label;
  final String value;
  final ValueChanged<String>? onChanged;
  final List<TextInputFormatter>? inputFormatters;
  final TextInputType? keyboardType;

  const _LabeledInput({
    required this.label,
    required this.value,
    this.onChanged,
    this.inputFormatters,
    this.keyboardType,
  });

  @override
  State<_LabeledInput> createState() => _LabeledInputState();
}

class _LabeledInputState extends State<_LabeledInput> {
  late final TextEditingController _ctrl;
  bool _focused = false;

  @override
  void initState() {
    super.initState();
    _ctrl = TextEditingController(text: widget.value);
  }

  @override
  void didUpdateWidget(_LabeledInput old) {
    super.didUpdateWidget(old);
    if (!_focused && old.value != widget.value) {
      _ctrl.text = widget.value;
    }
  }

  @override
  void dispose() {
    _ctrl.dispose();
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
          onFocusChange: (v) => setState(() => _focused = v),
          child: TextField(
            controller: _ctrl,
            keyboardType: widget.keyboardType,
            inputFormatters: widget.inputFormatters,
            onChanged: (val) {
              if (_focused) widget.onChanged?.call(val);
            },
          ),
        ),
      ],
    );
  }
}

/// Eye dropper button aligned to sit at input height.
class _EyeDropper extends StatelessWidget {
  final ValueChanged<Color> onPicked;

  const _EyeDropper({required this.onPicked});

  @override
  Widget build(BuildContext context) {
    return Padding(
      padding: const EdgeInsets.only(top: 13),
      child: IconButton.outline(
        icon: const Icon(Icons.colorize),
        onPressed: () async {
          final result = await pickColorFromScreen(context);
          if (result != null) onPicked(result);
        },
      ),
    );
  }
}
