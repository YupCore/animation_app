import 'dart:math' as math;

import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/app_tooltip.dart';
import 'package:animation_app/shared/ui/editor_switch.dart';
import 'package:animation_app/shared/ui/section_label.dart';
import 'package:flutter/services.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

import 'brush_control_specs.dart';

const double _controlHeight = 30;
const double _labelWidth = 104;
const double _numberInputWidth = 78;

class BrushSection extends StatefulWidget {
  const BrushSection({
    required this.title,
    required this.child,
    super.key,
    this.initiallyExpanded = true,
  });

  final String title;
  final Widget child;
  final bool initiallyExpanded;

  @override
  State<BrushSection> createState() => _BrushSectionState();
}

class _BrushSectionState extends State<BrushSection>
    with AutomaticKeepAliveClientMixin<BrushSection> {
  late bool _expanded;

  @override
  void initState() {
    super.initState();
    _expanded = widget.initiallyExpanded;
  }

  @override
  Widget build(BuildContext context) {
    super.build(context);
    final colors = ColorScheme.of(context);
    return Container(
      padding: const EdgeInsets.symmetric(
        horizontal: AppDims.panelPadMd,
        vertical: AppDims.gapSm,
      ),
      decoration: BoxDecoration(
        color: colors.editorSectionSurface,
        borderRadius: BorderRadius.circular(AppDims.radius),
        border: Border.all(color: colors.editorControlBorder),
      ),
      child: Collapsible(
        isExpanded: _expanded,
        onExpansionChanged: (_) => setState(() => _expanded = !_expanded),
        children: [
          AppTooltip(
            message: _expanded ? 'Collapse section' : 'Expand section',
            alignment: Alignment.topRight,
            anchorAlignment: Alignment.bottomRight,
            child: CollapsibleTrigger(
              key: Key('brush-section-${widget.title}-trigger'),
              child: Row(
                mainAxisAlignment: MainAxisAlignment.start,
                children: [
                  SectionLabel(widget.title, textAlign: TextAlign.left),
                ],
              ),
            ),
          ),
          CollapsibleContent(
            child: Padding(
              padding: const EdgeInsets.only(
                top: AppDims.gapLg,
                left: AppDims.gapMd,
                right: AppDims.gapMd,
              ),
              child: widget.child,
            ),
          ),
        ],
      ),
    );
  }

  @override
  bool get wantKeepAlive => true;
}

class BrushSubsection extends StatelessWidget {
  const BrushSubsection({required this.title, required this.child, super.key});

  final String title;
  final Widget child;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Container(
      padding: const EdgeInsets.all(AppDims.gapLg),
      decoration: BoxDecoration(
        color: colors.editorSubsectionSurface,
        borderRadius: BorderRadius.circular(AppDims.radiusSm),
        border: Border.all(color: colors.editorControlBorder),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        spacing: AppDims.gapMd,
        children: [
          Text(
            title,
            style: TextStyle(
              color: colors.foreground,
              fontSize: 12,
              height: 1,
              fontWeight: FontWeight.w800,
            ),
          ),
          child,
        ],
      ),
    );
  }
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
    final clamped = _clamp(widget.value, widget.spec);
    return _ControlRow(
      label: widget.label,
      child: Row(
        spacing: AppDims.gapLg,
        children: [
          Expanded(
            child: SizedBox(
              height: _controlHeight,
              child: Padding(
                padding: const EdgeInsets.symmetric(vertical: 8, horizontal: 4),
                child: Slider(
                  key: Key('brush-${widget.fieldId}-slider'),
                  value: SliderValue.single(clamped),
                  min: widget.spec.min,
                  max: widget.spec.max,
                  divisions: widget.spec.divisions,
                  onChanged: (next) =>
                      widget.onChanged(_clamp(next.value, widget.spec)),
                  onChangeEnd: (next) {
                    final value = _clamp(next.value, widget.spec);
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
              width: _numberInputWidth,
              child: _DenseTextField(
                fieldKey: Key('brush-${widget.fieldId}-input'),
                controller: _controller,
                textAlign: TextAlign.right,
                inputFormatters: [
                  FilteringTextInputFormatter.allow(RegExp(r'[-0-9.]')),
                ],
                onChanged: (raw) {
                  final parsed = double.tryParse(raw);
                  if (parsed == null) return;
                  widget.onChanged(_clamp(parsed, widget.spec));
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
    final parsed = double.tryParse(_controller.text);
    final next = _clamp(parsed ?? widget.value, widget.spec);
    _controller.text = _format(next);
    widget.onChanged(next);
    widget.onChangeCommitted?.call(next);
  }

  String _format(double value) {
    final safe = _clamp(value, widget.spec);
    final s = safe.toStringAsFixed(widget.spec.decimals);
    return s.replaceFirst(RegExp(r'\.?0+$'), '');
  }
}

class BrushBoolField extends StatelessWidget {
  const BrushBoolField({
    required this.label,
    required this.value,
    required this.onChanged,
    super.key,
  });

  final String label;
  final bool value;
  final ValueChanged<bool> onChanged;

  @override
  Widget build(BuildContext context) {
    return _ControlRow(
      label: label,
      child: Align(
        alignment: Alignment.centerRight,
        child: EditorSwitch(
          key: Key('brush-bool-$label'),
          value: value,
          onChanged: onChanged,
        ),
      ),
    );
  }
}

class BrushTextField extends StatefulWidget {
  const BrushTextField({
    required this.label,
    required this.value,
    required this.onChanged,
    super.key,
  });

  final String label;
  final String value;
  final ValueChanged<String> onChanged;

  @override
  State<BrushTextField> createState() => _BrushTextFieldState();
}

class _BrushTextFieldState extends State<BrushTextField> {
  late final TextEditingController _controller;
  bool _focused = false;

  @override
  void initState() {
    super.initState();
    _controller = TextEditingController(text: widget.value);
  }

  @override
  void didUpdateWidget(covariant BrushTextField oldWidget) {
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
    return _ControlRow(
      label: widget.label,
      child: Focus(
        onFocusChange: (focused) => _focused = focused,
        child: _DenseTextField(
          controller: _controller,
          onChanged: widget.onChanged,
        ),
      ),
    );
  }
}

class BrushEnumField<T extends Enum> extends StatelessWidget {
  const BrushEnumField({
    required this.label,
    required this.value,
    required this.values,
    required this.labelBuilder,
    required this.onChanged,
    super.key,
  });

  final String label;
  final T value;
  final List<T> values;
  final String Function(T value) labelBuilder;
  final ValueChanged<T> onChanged;

  @override
  Widget build(BuildContext context) {
    return _ControlRow(
      label: label,
      child: _ControlFrame(
        child: Select<T>(
          value: value,
          itemBuilder: (context, item) => Text(labelBuilder(item)),
          onChanged: (next) {
            if (next != null) onChanged(next);
          },
          popup: SelectPopup(
            items: SelectItemList(
              children: [
                for (final item in values)
                  SelectItemButton(
                    value: item,
                    child: Text(labelBuilder(item)),
                  ),
              ],
            ),
          ).call,
        ),
      ),
    );
  }
}

class BrushParameterField extends StatelessWidget {
  const BrushParameterField({
    required this.fieldId,
    required this.label,
    required this.value,
    required this.baseSpec,
    required this.onChanged,
    this.onChangeCommitted,
    super.key,
  });

  final String fieldId;
  final String label;
  final ParameterSettings value;
  final NumericFieldSpec baseSpec;
  final ValueChanged<ParameterSettings> onChanged;
  final ValueChanged<ParameterSettings>? onChangeCommitted;

  @override
  Widget build(BuildContext context) {
    return BrushSubsection(
      title: label,
      child: Column(
        spacing: AppDims.gapMd,
        children: [
          BrushFloatField(
            fieldId: '$fieldId.base',
            label: 'Base Value',
            value: value.baseValue,
            spec: baseSpec,
            onChanged: (next) => onChanged(value.copyWith(baseValue: next)),
            onChangeCommitted: onChangeCommitted != null
                ? (next) => onChangeCommitted!(value.copyWith(baseValue: next))
                : null,
          ),
          BrushEnumField<InputSource>(
            label: 'Input Source',
            value: value.source,
            values: InputSource.values,
            labelBuilder: _sourceName,
            onChanged: (next) {
              final updated = value.copyWith(source: next);
              if (onChangeCommitted != null) {
                onChangeCommitted!(updated);
                return;
              }
              onChanged(updated);
            },
          ),
          BrushFloatField(
            fieldId: '$fieldId.minFactor',
            label: 'Min Factor',
            value: value.minFactor,
            spec: BrushControlSpecs.minFactor,
            onChanged: (next) => onChanged(value.copyWith(minFactor: next)),
            onChangeCommitted: onChangeCommitted != null
                ? (next) => onChangeCommitted!(value.copyWith(minFactor: next))
                : null,
          ),
        ],
      ),
    );
  }

  String _sourceName(InputSource source) {
    switch (source) {
      case InputSource.constant:
        return 'Constant';
      case InputSource.pressure:
        return 'Pressure';
      case InputSource.speed:
        return 'Speed';
      case InputSource.tilt:
        return 'Tilt';
      case InputSource.random:
        return 'Random';
    }
  }
}

class _ControlRow extends StatelessWidget {
  const _ControlRow({required this.label, required this.child});

  final String label;
  final Widget child;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Row(
      crossAxisAlignment: CrossAxisAlignment.center,
      spacing: AppDims.gapLg,
      children: [
        SizedBox(
          width: _labelWidth,
          child: Text(
            label,
            maxLines: 1,
            overflow: TextOverflow.ellipsis,
            style: TextStyle(
              color: colors.mutedForeground,
              fontSize: 12,
              height: 1.1,
              fontWeight: FontWeight.w700,
            ),
          ),
        ),
        Expanded(child: child),
      ],
    );
  }
}

class _ControlFrame extends StatelessWidget {
  const _ControlFrame({required this.child});

  final Widget child;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Container(
      height: _controlHeight,
      decoration: BoxDecoration(
        color: colors.editorControlSurface,
        borderRadius: BorderRadius.circular(AppDims.radius),
        border: Border.all(color: colors.editorControlBorder),
      ),
      child: ClipRRect(
        borderRadius: BorderRadius.circular(AppDims.radius),
        child: child,
      ),
    );
  }
}

class _DenseTextField extends StatelessWidget {
  const _DenseTextField({
    required this.controller,
    required this.onChanged,
    this.fieldKey,
    this.inputFormatters,
    this.textAlign = TextAlign.start,
    this.onSubmitted,
  });

  final Key? fieldKey;
  final TextEditingController controller;
  final ValueChanged<String> onChanged;
  final ValueChanged<String>? onSubmitted;
  final List<TextInputFormatter>? inputFormatters;
  final TextAlign textAlign;

  @override
  Widget build(BuildContext context) {
    return SizedBox(
      height: _controlHeight,
      child: TextField(
        key: fieldKey,
        controller: controller,
        textAlign: textAlign,
        style: const TextStyle(fontSize: 13, height: 1.2),
        inputFormatters: inputFormatters,
        onChanged: onChanged,
        onSubmitted: onSubmitted,
      ),
    );
  }
}

double _clamp(double value, NumericFieldSpec spec) {
  return math.min(spec.max, math.max(spec.min, value));
}
