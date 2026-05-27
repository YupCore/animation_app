import 'package:shadcn_flutter/shadcn_flutter.dart';

import 'color_text_inputs.dart';
import 'eye_dropper_button.dart';

class ColorPickerPanel extends StatefulWidget {
  final ColorDerivative value;
  final ValueChanged<ColorDerivative> onChanged;
  final ValueChanged<ColorDerivative>? onChanging;
  final Future<Color?> Function()? pickColor;
  final ValueChanged<ColorDerivative>? onPicked;

  const ColorPickerPanel({
    super.key,
    required this.value,
    required this.onChanged,
    this.onChanging,
    this.pickColor,
    this.onPicked,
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
  }

  @override
  void didUpdateWidget(ColorPickerPanel oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (oldWidget.value != widget.value && widget.value != _value) {
      setState(() => _value = widget.value);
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
                  child: HexColorInput(
                    value: formatHexColor(_value),
                    onChanged: (val) {
                      final rgb = parseHexColor(val);
                      if (rgb == null) return;
                      _update(
                        _value
                            .changeToColorRed(((rgb >> 16) & 0xFF).toDouble())
                            .changeToColorGreen(((rgb >> 8) & 0xFF).toDouble())
                            .changeToColorBlue((rgb & 0xFF).toDouble()),
                        commit: true,
                      );
                    },
                  ),
                ),
                EyeDropperButton(
                  pickColor: widget.pickColor,
                  onPicked: (color) {
                    final picked = ColorDerivative.fromColor(color);
                    _update(picked, commit: true);
                    widget.onPicked?.call(picked);
                  },
                ),
              ],
            ),
            // RGBA row
            Row(
              spacing: 6,
              children: [
                Expanded(
                  child: RgbaChannelInput(
                    label: 'R',
                    value: _value.red.toString(),
                    onChanged: (val) {
                      final v = parseChannel(val);
                      if (v != null) {
                        _update(_value.changeToColorRed(v), commit: true);
                      }
                    },
                  ),
                ),
                Expanded(
                  child: RgbaChannelInput(
                    label: 'G',
                    value: _value.green.toString(),
                    onChanged: (val) {
                      final v = parseChannel(val);
                      if (v != null) {
                        _update(_value.changeToColorGreen(v), commit: true);
                      }
                    },
                  ),
                ),
                Expanded(
                  child: RgbaChannelInput(
                    label: 'B',
                    value: _value.blue.toString(),
                    onChanged: (val) {
                      final v = parseChannel(val);
                      if (v != null) {
                        _update(_value.changeToColorBlue(v), commit: true);
                      }
                    },
                  ),
                ),
                Expanded(
                  child: RgbaChannelInput(
                    label: 'A',
                    value: (_value.opacity * 255).round().toString(),
                    onChanged: (val) {
                      final v = parseChannel(val);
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
