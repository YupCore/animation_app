import 'dart:math' as math;

import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/app_tooltip.dart';
import 'package:animation_app/shared/ui/section_label.dart';
import 'package:flutter/services.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

import 'brush_control_specs.dart';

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

class _BrushSectionState extends State<BrushSection> {
  late bool _expanded;

  @override
  void initState() {
    super.initState();
    _expanded = widget.initiallyExpanded;
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Container(
      padding: const EdgeInsets.symmetric(
        horizontal: AppDims.panelPad,
        vertical: AppDims.gapSm,
      ),
      decoration: BoxDecoration(
        color: colors.card,
        borderRadius: BorderRadius.circular(AppDims.radius),
        border: Border.all(color: colors.border),
      ),
      child: Collapsible(
        isExpanded: _expanded,
        onExpansionChanged: (_) => setState(() => _expanded = !_expanded),
        children: [
          CollapsibleTrigger(
            key: Key('brush-section-${widget.title}-trigger'),
            child: Row(
              mainAxisAlignment: MainAxisAlignment.spaceBetween,
              children: [
                SectionLabel(widget.title, textAlign: TextAlign.left),
                AppTooltip(
                  message: _expanded ? 'Collapse section' : 'Expand section',
                  child: Icon(
                    _expanded ? Icons.expand_less : Icons.expand_more,
                    size: 16,
                    color: colors.mutedForeground,
                  ),
                ),
              ],
            ),
          ),
          CollapsibleContent(
            child: Padding(
              padding: const EdgeInsets.only(
                top: AppDims.gapSm,
                left: AppDims.gapSm,
                right: AppDims.gapSm,
              ),
              child: widget.child,
            ),
          ),
        ],
      ),
    );
  }
}

class BrushSubsection extends StatelessWidget {
  const BrushSubsection({required this.title, required this.child, super.key});

  final String title;
  final Widget child;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Container(
      padding: const EdgeInsets.all(AppDims.gapSm),
      decoration: BoxDecoration(
        color: colors.muted.withValues(alpha: 0.45),
        borderRadius: BorderRadius.circular(AppDims.radiusSm),
        border: Border.all(color: colors.border),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        spacing: AppDims.gapSm,
        children: [
          Text(
            title,
            style: TextStyle(
              color: colors.foreground,
              fontSize: 12,
              fontWeight: FontWeight.w700,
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
    super.key,
  });

  final String fieldId;
  final String label;
  final double value;
  final NumericFieldSpec spec;
  final ValueChanged<double> onChanged;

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
    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      spacing: 4,
      children: [
        Text(widget.label),
        Row(
          spacing: 6,
          children: [
            Expanded(
              child: Slider(
                key: Key('brush-${widget.fieldId}-slider'),
                value: SliderValue.single(clamped),
                min: widget.spec.min,
                max: widget.spec.max,
                divisions: widget.spec.divisions,
                onChanged: (next) =>
                    widget.onChanged(_clamp(next.value, widget.spec)),
              ),
            ),
            SizedBox(
              width: 86,
              child: Focus(
                onFocusChange: (focused) {
                  _focused = focused;
                  if (!focused) {
                    _commitController();
                  }
                },
                child: TextField(
                  key: Key('brush-${widget.fieldId}-input'),
                  controller: _controller,
                  inputFormatters: [
                    FilteringTextInputFormatter.allow(RegExp(r'[-0-9.]')),
                  ],
                  onChanged: (raw) {
                    final parsed = double.tryParse(raw);
                    if (parsed == null) return;
                    final next = _clamp(parsed, widget.spec);
                    widget.onChanged(next);
                  },
                  onSubmitted: (_) => _commitController(),
                ),
              ),
            ),
          ],
        ),
      ],
    );
  }

  void _commitController() {
    final parsed = double.tryParse(_controller.text);
    final next = _clamp(parsed ?? widget.value, widget.spec);
    _controller.text = _format(next);
    widget.onChanged(next);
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
    return Row(
      mainAxisAlignment: MainAxisAlignment.spaceBetween,
      children: [
        Expanded(child: Text(label)),
        Switch(
          key: Key('brush-bool-$label'),
          value: value,
          onChanged: onChanged,
        ),
      ],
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
    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      spacing: 4,
      children: [
        Text(widget.label),
        Focus(
          onFocusChange: (focused) => _focused = focused,
          child: TextField(
            controller: _controller,
            onChanged: widget.onChanged,
          ),
        ),
      ],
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
    return Row(
      spacing: 6,
      children: [
        Expanded(flex: 2, child: Text(label)),
        Expanded(
          flex: 3,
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
      ],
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
    super.key,
  });

  final String fieldId;
  final String label;
  final ParameterSettings value;
  final NumericFieldSpec baseSpec;
  final ValueChanged<ParameterSettings> onChanged;

  @override
  Widget build(BuildContext context) {
    return BrushSubsection(
      title: label,
      child: Column(
        spacing: AppDims.gapSm,
        children: [
          BrushFloatField(
            fieldId: '$fieldId.base',
            label: 'Base Value',
            value: value.baseValue,
            spec: baseSpec,
            onChanged: (next) => onChanged(value.copyWith(baseValue: next)),
          ),
          BrushEnumField<InputSource>(
            label: 'Input Source',
            value: value.source,
            values: InputSource.values,
            labelBuilder: _sourceName,
            onChanged: (next) => onChanged(value.copyWith(source: next)),
          ),
          BrushFloatField(
            fieldId: '$fieldId.minFactor',
            label: 'Min Factor',
            value: value.minFactor,
            spec: BrushControlSpecs.minFactor,
            onChanged: (next) => onChanged(value.copyWith(minFactor: next)),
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

double _clamp(double value, NumericFieldSpec spec) {
  return math.min(spec.max, math.max(spec.min, value));
}
