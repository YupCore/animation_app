import 'dart:async';

import 'package:animation_app/shared/engine/engine_effect_package.dart';
import 'package:animation_app/shared/engine/engine_effect_parameter_utils.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/color_picker/color_picker_panel.dart';
import 'package:animation_app/shared/ui/drag_input_field.dart';
import 'package:animation_app/shared/ui/editor_switch.dart';
import 'package:flutter/widgets.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' hide Expanded, Row;

double effectParameterControlWidth(EngineEffectParameter parameter) {
  return switch (parameter.type) {
    'bool' => 28,
    'vec2' => 120,
    'color' => 64,
    'enum' => 124,
    _ => 72,
  };
}

class EffectParameterValueEditor extends StatelessWidget {
  const EffectParameterValueEditor({
    required this.parameter,
    required this.value,
    required this.parameters,
    required this.enabled,
    required this.onChanged,
    this.onPreviewChanged,
    super.key,
  });

  final EngineEffectParameter parameter;
  final Object? value;
  final Map<String, Object?> parameters;
  final bool enabled;
  final ValueChanged<Object?> onChanged;
  final ValueChanged<Object?>? onPreviewChanged;

  @override
  Widget build(BuildContext context) {
    if (parameter.type == 'bool') {
      return Align(
        alignment: Alignment.centerLeft,
        child: SizedBox(
          width: 28,
          child: EditorSwitch(
            value: value == true,
            enabled: enabled,
            onChanged: (next) => onChanged(next),
          ),
        ),
      );
    }
    if (parameter.type == 'enum' && parameter.choices.isNotEmpty) {
      return Align(
        alignment: Alignment.centerLeft,
        child: SizedBox(
          width: 124,
          child: Select<Object?>(
            value: value,
            enabled: enabled,
            itemBuilder: (context, value) {
              final index = value is int ? value : -1;
              final label = index >= 0 && index < parameter.choices.length
                  ? parameter.choices[index].label
                  : '$value';
              return Text(label).small;
            },
            onChanged: onChanged,
            popup: SelectPopup(
              items: SelectItemList(
                children: [
                  for (
                    var index = 0;
                    index < parameter.choices.length;
                    index += 1
                  )
                    SelectItemButton<Object?>(
                      value: index,
                      child: Text(parameter.choices[index].label).small,
                    ),
                ],
              ),
            ).call,
          ),
        ),
      );
    }
    if (parameter.type == 'color') {
      return EffectParameterColorControl(
        value: effectParameterColorValue(value),
        enabled: enabled,
        onChanged: onChanged,
        onChanging: onPreviewChanged,
      );
    }
    if (parameter.type == 'vec2') {
      final values = effectParameterDoubleList(value, 2);
      return Row(
        mainAxisSize: MainAxisSize.min,
        children: [
          SizedBox(
            width: 56,
            child: _EffectParameterNumericValueField(
              parameter: parameter,
              value: _displayNumber(parameter, values[0]),
              enabled: enabled,
              onChanged: (parsed) {
                final next = effectParameterDoubleList(value, 2);
                next[0] = _storageNumber(parameter, parsed);
                onChanged(List<double>.unmodifiable(next));
              },
            ),
          ),
          const SizedBox(width: AppDims.gapSm),
          SizedBox(
            width: 56,
            child: _EffectParameterNumericValueField(
              parameter: parameter,
              value: _displayNumber(parameter, values[1]),
              enabled: enabled,
              onChanged: (parsed) {
                final next = effectParameterDoubleList(value, 2);
                next[1] = _storageNumber(parameter, parsed);
                onChanged(List<double>.unmodifiable(next));
              },
            ),
          ),
        ],
      );
    }
    final type = parameter.type;
    if (type == 'float' || type == 'int' || type == 'angle' || type == 'percent') {
      return Row(
        mainAxisSize: MainAxisSize.min,
        children: [
          SizedBox(
            width: _scalarFieldWidth(parameter),
            child: _EffectParameterNumericValueField(
              parameter: parameter,
              value: _displayNumber(parameter, effectParameterNumberValue(value)),
              enabled: enabled,
              onChanged: (parsed) {
                final storageValue = _storageNumber(parameter, parsed);
                onChanged(type == 'int' ? storageValue.round() : storageValue);
              },
            ),
          ),
          if (type == 'angle' || type == 'percent') ...[
            const SizedBox(width: 4),
            Text(type == 'angle' ? 'deg' : '%').xSmall.muted,
          ],
        ],
      );
    }
    return _EffectParameterTextValueField(
      enabled: enabled,
      value: value?.toString() ?? '',
      onSubmitted: (text) => onChanged(_parseTextValue(parameter, value, text)),
    );
  }
}

class _EffectParameterNumericValueField extends StatefulWidget {
  const _EffectParameterNumericValueField({
    required this.parameter,
    required this.value,
    required this.enabled,
    required this.onChanged,
  });

  final EngineEffectParameter parameter;
  final double value;
  final bool enabled;
  final ValueChanged<double> onChanged;

  @override
  State<_EffectParameterNumericValueField> createState() =>
      _EffectParameterNumericValueFieldState();
}

class _EffectParameterNumericValueFieldState
    extends State<_EffectParameterNumericValueField> {
  late final TextEditingController _controller;

  @override
  void initState() {
    super.initState();
    _controller = TextEditingController(text: _format(widget.value));
  }

  @override
  void didUpdateWidget(covariant _EffectParameterNumericValueField oldWidget) {
    super.didUpdateWidget(oldWidget);
    final text = _format(widget.value);
    if (_controller.text != text) {
      _controller.text = text;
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
    return DragInputField(
      controller: _controller,
      enabled: widget.enabled,
      wholeNumbers: widget.parameter.type == 'int',
      decimalPlaces: widget.parameter.type == 'percent' ? 1 : 2,
      step: _displayStep(
        widget.parameter,
        widget.parameter.step,
        isInt: widget.parameter.type == 'int',
      ),
      min: _displayLimit(widget.parameter, widget.parameter.min),
      max: _displayLimit(widget.parameter, widget.parameter.max),
      textAlign: TextAlign.left,
      inlineEditing: true,
      trimTrailingZeros: true,
      style: TextStyle(color: colors.editorValueText, fontSize: 11),
      padding: const EdgeInsets.symmetric(horizontal: 2, vertical: 1),
      onChanged: (_) {},
      onSubmitted: (text) {
        final parsed = double.tryParse(text.trim());
        if (parsed != null) {
          widget.onChanged(parsed);
        }
      },
    );
  }

  String _format(double value) {
    return value
        .toStringAsFixed(widget.parameter.type == 'percent' ? 1 : 2)
        .replaceFirst(RegExp(r'\.?0+$'), '');
  }
}

class _EffectParameterTextValueField extends StatefulWidget {
  const _EffectParameterTextValueField({
    required this.enabled,
    required this.value,
    required this.onSubmitted,
  });

  final bool enabled;
  final String value;
  final ValueChanged<String> onSubmitted;

  @override
  State<_EffectParameterTextValueField> createState() =>
      _EffectParameterTextValueFieldState();
}

class _EffectParameterTextValueFieldState
    extends State<_EffectParameterTextValueField> {
  late final TextEditingController _controller;

  @override
  void initState() {
    super.initState();
    _controller = TextEditingController(text: widget.value);
  }

  @override
  void didUpdateWidget(covariant _EffectParameterTextValueField oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (_controller.text != widget.value) {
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
    return TextField(
      controller: _controller,
      enabled: widget.enabled,
      style: TextStyle(
        color: widget.enabled
            ? ColorScheme.of(context).editorValueText
            : ColorScheme.of(context).mutedForeground.withValues(alpha: 0.55),
        fontSize: 11,
      ),
      textAlign: TextAlign.left,
      onSubmitted: widget.onSubmitted,
    );
  }
}

class EffectParameterColorControl extends StatefulWidget {
  const EffectParameterColorControl({
    required this.value,
    required this.enabled,
    required this.onChanged,
    this.onChanging,
    super.key,
  });

  final List<double> value;
  final bool enabled;
  final ValueChanged<Object?> onChanged;
  final ValueChanged<Object?>? onChanging;

  @override
  State<EffectParameterColorControl> createState() =>
      _EffectParameterColorControlState();
}

class _EffectParameterColorControlState extends State<EffectParameterColorControl> {
  final Object _pickerRegionGroupId = Object();
  final GlobalKey<OverlayHandlerStateMixin> _pickerOverlayKey =
      GlobalKey<OverlayHandlerStateMixin>(debugLabel: 'effect-color-picker');
  OverlayCompleter<void>? _pickerCompleter;

  @override
  void dispose() {
    final completer = _pickerCompleter;
    if (completer != null && !completer.isCompleted) {
      unawaited(_pickerOverlayKey.currentState?.close(true) ?? Future.value());
    }
    _pickerCompleter = null;
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final color = _colorDerivativeFromLinear(widget.value);
    return TapRegion(
      groupId: _pickerRegionGroupId,
      child: GestureDetector(
        onTap: widget.enabled ? () => _openColorPicker(context) : null,
        child: MouseRegion(
          cursor: widget.enabled
              ? SystemMouseCursors.click
              : SystemMouseCursors.basic,
          child: Container(
            height: 22,
            decoration: BoxDecoration(
              color: color.toColor(),
              border: Border.all(color: ColorScheme.of(context).border),
              borderRadius: BorderRadius.circular(5),
            ),
          ),
        ),
      ),
    );
  }

  void _openColorPicker(BuildContext context) {
    if (_pickerCompleter != null && !_pickerCompleter!.isCompleted) {
      _pickerOverlayKey.currentState?.anchorContext = context;
      return;
    }
    _pickerCompleter = showPopover(
      context: context,
      alignment: Alignment.topLeft,
      anchorAlignment: Alignment.bottomLeft,
      key: _pickerOverlayKey,
      widthConstraint: PopoverConstraint.intrinsic,
      heightConstraint: PopoverConstraint.flexible,
      modal: false,
      regionGroupId: _pickerRegionGroupId,
      handler: OverlayHandler.popover,
      builder: (context) => TapRegion(
        groupId: _pickerRegionGroupId,
        child: ColorPickerPanel(
          value: _colorDerivativeFromLinear(widget.value),
          onChanging: widget.onChanging == null
              ? null
              : (color) => widget.onChanging!(_linearFromColor(color)),
          onChanged: (color) => widget.onChanged(_linearFromColor(color)),
        ),
      ),
    );
    final completer = _pickerCompleter!;
    unawaited(
      completer.animationFuture.then((_) {
        if (identical(_pickerCompleter, completer)) {
          _pickerCompleter = null;
        }
      }),
    );
  }
}

Object? _parseTextValue(
  EngineEffectParameter parameter,
  Object? currentValue,
  String text,
) {
  final type = parameter.type;
  if (type == 'int') {
    return int.tryParse(text) ?? currentValue;
  }
  if (type == 'float' || type == 'angle') {
    return double.tryParse(text) ?? currentValue;
  }
  if (type == 'percent') {
    final parsed = double.tryParse(text);
    return parsed == null ? currentValue : parsed / 100.0;
  }
  return text;
}

double _displayNumber(EngineEffectParameter parameter, double value) {
  return parameter.type == 'percent' ? value * 100.0 : value;
}

double _storageNumber(EngineEffectParameter parameter, double value) {
  return parameter.type == 'percent' ? value / 100.0 : value;
}

double? _displayLimit(EngineEffectParameter parameter, double? value) {
  if (value == null) {
    return null;
  }
  return parameter.type == 'percent' ? value * 100.0 : value;
}

double _displayStep(
  EngineEffectParameter parameter,
  double? value, {
  required bool isInt,
}) {
  final baseStep = value ?? (isInt ? 1.0 : 0.01);
  return parameter.type == 'percent' ? baseStep * 100.0 : baseStep;
}

double _scalarFieldWidth(EngineEffectParameter parameter) {
  return switch (parameter.type) {
    'percent' => 36,
    'angle' => 40,
    'int' => 40,
    _ => 44,
  };
}

ColorDerivative _colorDerivativeFromLinear(List<double> value) {
  int channel(double component) => (component.clamp(0.0, 1.0) * 255).round();
  return ColorDerivative.fromColor(
    Color.fromRGBO(
      channel(value[0]),
      channel(value[1]),
      channel(value[2]),
      value[3].clamp(0.0, 1.0),
    ),
  );
}

List<double> _linearFromColor(ColorDerivative color) {
  final rgba = color.toColor();
  return <double>[rgba.r, rgba.g, rgba.b, rgba.a];
}
