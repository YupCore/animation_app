part of 'right_fx_panel.dart';

class _EffectParameterGroup extends StatelessWidget {
  const _EffectParameterGroup({
    required this.layer,
    required this.effect,
    required this.package,
    required this.group,
    required this.effectParameters,
    required this.readOnly,
    required this.onChanged,
    required this.onPreviewChanged,
  });

  final EngineLayerSnapshot layer;
  final EngineLayerEffectSnapshot effect;
  final EngineEffectPackageInfo package;
  final EngineEffectParameterGroup group;
  final Map<String, Object?> effectParameters;
  final bool readOnly;
  final ValueChanged<Map<String, Object?>> onChanged;
  final ValueChanged<Map<String, Object?>> onPreviewChanged;

  @override
  Widget build(BuildContext context) {
    final descriptorsByParameter = {
      for (final descriptor in buildEffectAnimatedPropertyDescriptorsForEffect(
        effect: effect,
        package: package,
      ))
        descriptor.parameterId: descriptor,
    };
    final visibleParameters = [
      for (final parameter in group.parameters)
        if (_isParameterVisible(parameter, effectParameters)) parameter,
    ];
    if (visibleParameters.isEmpty) {
      return const SizedBox.shrink();
    }
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        if (group.label.isNotEmpty) ...[
          _EffectParameterGroupLabel(label: group.label),
          const SizedBox(height: 2),
        ],
        for (var index = 0; index < visibleParameters.length; index += 1) ...[
          if (index > 0) const _EffectParameterDivider(),
          _ParameterRow(
            layer: layer,
            effect: effect,
            descriptor: descriptorsByParameter[visibleParameters[index].id],
            parameter: visibleParameters[index],
            value: effectParameters[visibleParameters[index].id],
            parameters: effectParameters,
            enabled:
                !readOnly &&
                _isParameterEnabled(visibleParameters[index], effectParameters),
            onChanged: onChanged,
            onPreviewChanged: onPreviewChanged,
          ),
        ],
      ],
    );
  }
}

class _EffectParameterGroupLabel extends StatelessWidget {
  const _EffectParameterGroupLabel({required this.label});

  final String label;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Padding(
      padding: const EdgeInsets.only(left: 2, bottom: 1),
      child: Text(
        label,
        style: TextStyle(
          color: colors.mutedForeground.withValues(alpha: 0.82),
          fontSize: 11,
          fontWeight: FontWeight.w500,
          height: 1.1,
        ),
      ),
    );
  }
}

class _EffectParameterDivider extends StatelessWidget {
  const _EffectParameterDivider();

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Padding(
      padding: const EdgeInsets.only(left: 24),
      child: Container(height: 1, color: colors.border),
    );
  }
}

class _ParameterRow extends ConsumerStatefulWidget {
  const _ParameterRow({
    required this.layer,
    required this.effect,
    required this.descriptor,
    required this.parameter,
    required this.value,
    required this.parameters,
    required this.enabled,
    required this.onChanged,
    required this.onPreviewChanged,
  });

  final EngineLayerSnapshot layer;
  final EngineLayerEffectSnapshot effect;
  final EngineEffectAnimatedPropertyDescriptor? descriptor;
  final EngineEffectParameter parameter;
  final Object? value;
  final Map<String, Object?> parameters;
  final bool enabled;
  final ValueChanged<Map<String, Object?>> onChanged;
  final ValueChanged<Map<String, Object?>> onPreviewChanged;

  @override
  ConsumerState<_ParameterRow> createState() => _ParameterRowState();
}

class _ParameterRowState extends ConsumerState<_ParameterRow> {
  late final TextEditingController _controller;
  late bool _sliderExpanded;

  @override
  void initState() {
    super.initState();
    _controller = TextEditingController(text: _stringValue(widget.value));
    _sliderExpanded = false;
  }

  @override
  void didUpdateWidget(covariant _ParameterRow oldWidget) {
    super.didUpdateWidget(oldWidget);
    final text = _stringValue(widget.value);
    if (_controller.text != text) {
      _controller.text = text;
    }
    if (!_supportsExpandedSlider) {
      _sliderExpanded = false;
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
    final showSlider = _sliderExpanded && _supportsExpandedSlider;
    final minLabel = _sliderLabel(widget.parameter.min);
    final maxLabel = _sliderLabel(widget.parameter.max);
    final labelColor = widget.enabled
        ? colors.foreground.withValues(alpha: 0.9)
        : colors.mutedForeground.withValues(alpha: 0.62);
    return Container(
      padding: EdgeInsets.fromLTRB(0, 5, 0, showSlider ? 7 : 5),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          Row(
            crossAxisAlignment: CrossAxisAlignment.center,
            children: [
              SizedBox(
                width: 14,
                child: _supportsExpandedSlider
                    ? GestureDetector(
                        behavior: HitTestBehavior.opaque,
                        onTap: () =>
                            setState(() => _sliderExpanded = !_sliderExpanded),
                        child: Icon(
                          _sliderExpanded
                              ? LucideIcons.chevronDown
                              : LucideIcons.chevronRight,
                          size: 12,
                          color: widget.enabled
                              ? colors.mutedForeground
                              : colors.mutedForeground.withValues(alpha: 0.45),
                        ),
                      )
                    : const SizedBox.shrink(),
              ),
              const SizedBox(width: 2),
              _buildAnimationButton(context),
              const SizedBox(width: AppDims.gapSm),
              Expanded(
                child: Text(
                  widget.parameter.label,
                  style: TextStyle(
                    color: labelColor,
                    fontSize: 12,
                    fontWeight: FontWeight.w500,
                    height: 1.15,
                  ),
                  overflow: TextOverflow.ellipsis,
                  maxLines: 1,
                ),
              ),
              SizedBox(width: _controlWidth, child: _control(context)),
              const SizedBox(width: AppDims.gapSm),
              AnimatedPropertyTextAction(
                label: 'Reset',
                enabled: widget.enabled && !_valueEqualsDefault(),
                onPressed: () => _commit(widget.parameter.defaultValue),
              ),
            ],
          ),
          if (showSlider)
            Padding(
              padding: const EdgeInsets.only(left: 24, top: 5),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.stretch,
                children: [
                  Row(
                    children: [
                      Text(
                        minLabel,
                        textAlign: TextAlign.left,
                        style: TextStyle(
                          color: colors.foreground.withValues(alpha: 0.92),
                          fontSize: 10,
                          fontFeatures: const [FontFeature.tabularFigures()],
                        ),
                      ),
                      const Spacer(),
                      Text(
                        maxLabel,
                        textAlign: TextAlign.right,
                        style: TextStyle(
                          color: colors.foreground.withValues(alpha: 0.92),
                          fontSize: 10,
                          fontFeatures: const [FontFeature.tabularFigures()],
                        ),
                      ),
                    ],
                  ),
                  const SizedBox(height: 2),
                  SizedBox(
                    height: 14,
                    child: _EffectMiniSlider(
                      value: _displayNumber(_numberValue(widget.value)),
                      min:
                          _displayLimit(widget.parameter.min) ??
                          widget.parameter.min!,
                      max:
                          _displayLimit(widget.parameter.max) ??
                          widget.parameter.max!,
                      step: _displayStep(
                        widget.parameter.step,
                        isInt: widget.parameter.type == 'int',
                      ),
                      enabled: widget.enabled,
                      onChanged: _previewNumber,
                      onChangeEnd: _commitScalarNumber,
                    ),
                  ),
                ],
              ),
            ),
        ],
      ),
    );
  }

  double get _controlWidth => switch (widget.parameter.type) {
    'bool' => 44,
    'vec2' => 132,
    'color' => 64,
    _ => 88,
  };

  bool get _supportsExpandedSlider {
    final type = widget.parameter.type;
    final min = widget.parameter.min;
    final max = widget.parameter.max;
    final isScalarNumeric =
        type == 'float' ||
        type == 'int' ||
        type == 'angle' ||
        type == 'percent';
    return isScalarNumeric && min != null && max != null && min < max;
  }

  Widget _control(BuildContext context) {
    if (widget.parameter.type == 'bool') {
      return Align(
        alignment: Alignment.centerRight,
        child: EditorSwitch(
          value: widget.value == true,
          enabled: widget.enabled,
          onChanged: (value) => _commit(value),
        ),
      );
    }
    if (widget.parameter.type == 'enum' &&
        widget.parameter.choices.isNotEmpty) {
      return Select<Object?>(
        value: widget.value,
        enabled: widget.enabled,
        itemBuilder: (context, value) {
          final index = value is int ? value : -1;
          final label = index >= 0 && index < widget.parameter.choices.length
              ? widget.parameter.choices[index].label
              : '$value';
          return Text(label).small;
        },
        onChanged: _commit,
        popup: SelectPopup(
          items: SelectItemList(
            children: [
              for (
                var index = 0;
                index < widget.parameter.choices.length;
                index++
              )
                SelectItemButton<Object?>(
                  value: index,
                  child: Text(widget.parameter.choices[index].label).small,
                ),
            ],
          ),
        ).call,
      );
    }
    if (widget.parameter.type == 'color') {
      return _EffectColorControl(
        value: _colorValue(widget.value),
        enabled: widget.enabled,
        onChanged: _commit,
        onChanging: _preview,
      );
    }
    if (widget.parameter.type == 'vec2') {
      final values = _doubleList(widget.value, 2);
      return Row(
        children: [
          Expanded(child: _numericField(values[0], index: 0)),
          const SizedBox(width: AppDims.gapSm),
          Expanded(child: _numericField(values[1], index: 1)),
        ],
      );
    }
    final type = widget.parameter.type;
    if (type == 'float' ||
        type == 'int' ||
        type == 'angle' ||
        type == 'percent') {
      return _numericField(
        _displayNumber(_numberValue(widget.value)),
        suffix: switch (type) {
          'angle' => 'deg',
          'percent' => '%',
          _ => null,
        },
      );
    }
    return TextField(
      controller: _controller,
      enabled: widget.enabled,
      style: TextStyle(
        color: widget.enabled
            ? ColorScheme.of(context).editorValueText
            : ColorScheme.of(context).mutedForeground.withValues(alpha: 0.55),
        fontSize: 11,
      ),
      textAlign: TextAlign.right,
      onSubmitted: (value) => _commit(_parse(value)),
    );
  }

  Widget _numericField(double value, {String? suffix, int? index}) {
    final parameter = widget.parameter;
    final type = parameter.type;
    final isInt = type == 'int';
    final isPercent = type == 'percent';
    void commit(double parsed) {
      final storageValue = _storageNumber(parsed);
      if (index == null) {
        _commit(isInt ? storageValue.round() : storageValue);
        return;
      }
      final values = _doubleList(widget.value, 2);
      values[index] = storageValue;
      _commit(List<double>.unmodifiable(values));
    }

    return Row(
      children: [
        Expanded(
          child: _EffectNumericField(
            value: value,
            enabled: widget.enabled,
            wholeNumbers: isInt,
            decimalPlaces: isPercent ? 1 : 2,
            step: _displayStep(parameter.step, isInt: isInt),
            min: _displayLimit(parameter.min),
            max: _displayLimit(parameter.max),
            onChanged: commit,
          ),
        ),
        if (suffix != null) ...[
          const SizedBox(width: 4),
          Text(suffix).xSmall.muted,
        ],
      ],
    );
  }

  Object? _parse(String text) {
    final type = widget.parameter.type;
    if (type == 'int') {
      return int.tryParse(text) ?? widget.value;
    }
    if (type == 'float' || type == 'angle') {
      return double.tryParse(text) ?? widget.value;
    }
    if (type == 'percent') {
      final parsed = double.tryParse(text);
      return parsed == null ? widget.value : parsed / 100.0;
    }
    return text;
  }

  void _commit(Object? value) {
    final next = Map<String, Object?>.from(widget.parameters);
    next[widget.parameter.id] = value;
    widget.onChanged(Map.unmodifiable(next));
  }

  void _preview(Object? value) {
    final next = Map<String, Object?>.from(widget.parameters);
    next[widget.parameter.id] = value;
    widget.onPreviewChanged(Map.unmodifiable(next));
  }

  void _previewNumber(double parsed, {int? index}) {
    final storageValue = _storageNumber(parsed);
    if (index == null) {
      _preview(
        widget.parameter.type == 'int' ? storageValue.round() : storageValue,
      );
      return;
    }
    final values = _doubleList(widget.value, 2);
    values[index] = storageValue;
    _preview(List<double>.unmodifiable(values));
  }

  void _commitScalarNumber(double parsed) {
    final storageValue = _storageNumber(parsed);
    _commit(
      widget.parameter.type == 'int' ? storageValue.round() : storageValue,
    );
  }

  String _stringValue(Object? value) {
    if (value is double) {
      return _formatNumber(_displayNumber(value));
    }
    if (value is int) {
      return _formatNumber(_displayNumber(value.toDouble()));
    }
    return value?.toString() ?? '';
  }

  String _formatNumber(double value) {
    return value
        .toStringAsFixed(widget.parameter.type == 'percent' ? 1 : 2)
        .replaceFirst(RegExp(r'\.?0+$'), '');
  }

  bool _valueEqualsDefault() {
    return _parameterValueEquals(widget.value, widget.parameter.defaultValue);
  }

  double _displayNumber(double value) {
    return widget.parameter.type == 'percent' ? value * 100.0 : value;
  }

  double _storageNumber(double value) {
    return widget.parameter.type == 'percent' ? value / 100.0 : value;
  }

  double? _displayLimit(double? value) {
    if (value == null) {
      return null;
    }
    return widget.parameter.type == 'percent' ? value * 100.0 : value;
  }

  double _displayStep(double? value, {required bool isInt}) {
    final baseStep = value ?? (isInt ? 1.0 : 0.01);
    return widget.parameter.type == 'percent' ? baseStep * 100.0 : baseStep;
  }

  String _sliderLabel(double? value) {
    final displayed = _displayLimit(value);
    if (displayed == null) {
      return '';
    }
    return displayed
        .toStringAsFixed(widget.parameter.type == 'int' ? 0 : 1)
        .replaceFirst(RegExp(r'\.?0+$'), '');
  }

  Widget _buildAnimationButton(BuildContext context) {
    final descriptor = widget.descriptor;
    final propertyState = descriptor == null
        ? AnimatedPropertyState.empty
        : ref.watch(
            timelinePanelControllerProvider.select((state) {
              final groups =
                  state.animatedPropertyGroupsByLayerId[widget.layer.id] ??
                  const [];
              final derived = timelineDerivedPropertyState(
                groups: groups,
                propertyId: descriptor.propertyId,
                activeFrame: state.activeFrame,
                selected: false,
              );
              return AnimatedPropertyState(
                animated: derived.animated,
                selected: false,
                keyAtCurrentFrame: derived.keyAtCurrentFrame,
                canJumpToPreviousKey: derived.canJumpToPreviousKey,
                canJumpToNextKey: derived.canJumpToNextKey,
              );
            }),
          );
    return AnimatedPropertyStopwatchAction(
      tooltip: propertyState.animated
          ? 'Disable animation'
          : 'Enable animation',
      enabled:
          widget.enabled && widget.parameter.animatable && descriptor != null,
      animated: propertyState.animated,
      onPressed:
          widget.enabled && widget.parameter.animatable && descriptor != null
          ? () => unawaited(
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .toggleAnimatedPropertyForLayer(
                    layer: widget.layer,
                    propertyId: descriptor.propertyId,
                  ),
            )
          : null,
    );
  }
}

class _EffectNumericField extends StatefulWidget {
  const _EffectNumericField({
    required this.value,
    required this.enabled,
    required this.wholeNumbers,
    required this.decimalPlaces,
    required this.step,
    required this.min,
    required this.max,
    required this.onChanged,
  });

  final double value;
  final bool enabled;
  final bool wholeNumbers;
  final int decimalPlaces;
  final double step;
  final double? min;
  final double? max;
  final ValueChanged<double> onChanged;

  @override
  State<_EffectNumericField> createState() => _EffectNumericFieldState();
}

class _EffectNumericFieldState extends State<_EffectNumericField> {
  late final TextEditingController _controller;

  @override
  void initState() {
    super.initState();
    _controller = TextEditingController(text: _format(widget.value));
  }

  @override
  void didUpdateWidget(covariant _EffectNumericField oldWidget) {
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
      wholeNumbers: widget.wholeNumbers,
      decimalPlaces: widget.decimalPlaces,
      step: widget.step,
      min: widget.min,
      max: widget.max,
      textAlign: TextAlign.right,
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
        .toStringAsFixed(widget.decimalPlaces)
        .replaceFirst(RegExp(r'\.?0+$'), '');
  }
}

class _EffectMiniSlider extends StatefulWidget {
  const _EffectMiniSlider({
    required this.value,
    required this.min,
    required this.max,
    required this.enabled,
    required this.onChanged,
    required this.onChangeEnd,
    this.step,
  });

  final double value;
  final double min;
  final double max;
  final bool enabled;
  final double? step;
  final ValueChanged<double> onChanged;
  final ValueChanged<double> onChangeEnd;

  @override
  State<_EffectMiniSlider> createState() => _EffectMiniSliderState();
}

class _EffectMiniSliderState extends State<_EffectMiniSlider> {
  double? _activeValue;

  double get _effectiveValue => _activeValue ?? widget.value;

  @override
  void didUpdateWidget(covariant _EffectMiniSlider oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (_activeValue != null &&
        (_activeValue! - widget.value).abs() < 0.000001) {
      _activeValue = null;
    }
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final normalized =
        ((_effectiveValue - widget.min) / (widget.max - widget.min)).clamp(
          0.0,
          1.0,
        );
    final active = widget.enabled ? colors.primary : colors.mutedForeground;
    return LayoutBuilder(
      builder: (context, constraints) {
        final width = constraints.maxWidth;
        final thumbLeft = width <= 8
            ? 0.0
            : (normalized * width - 4).clamp(0.0, width - 8);
        return GestureDetector(
          behavior: HitTestBehavior.opaque,
          onTapDown: widget.enabled
              ? (details) {
                  final nextValue = _resolve(details.localPosition.dx, width);
                  _emit(nextValue);
                  widget.onChangeEnd(nextValue);
                }
              : null,
          onHorizontalDragStart: widget.enabled
              ? (details) => _emit(_resolve(details.localPosition.dx, width))
              : null,
          onHorizontalDragUpdate: widget.enabled
              ? (details) => _emit(_resolve(details.localPosition.dx, width))
              : null,
          onHorizontalDragEnd: widget.enabled
              ? (_) => widget.onChangeEnd(_effectiveValue)
              : null,
          onHorizontalDragCancel: widget.enabled
              ? () => widget.onChangeEnd(_effectiveValue)
              : null,
          child: MouseRegion(
            cursor: widget.enabled
                ? SystemMouseCursors.click
                : SystemMouseCursors.basic,
            child: Stack(
              alignment: Alignment.centerLeft,
              children: [
                Container(
                  height: 3,
                  decoration: BoxDecoration(
                    color: colors.muted.withValues(alpha: 0.7),
                    borderRadius: BorderRadius.circular(999),
                  ),
                ),
                FractionallySizedBox(
                  widthFactor: normalized,
                  child: Container(
                    height: 3,
                    decoration: BoxDecoration(
                      color: active,
                      borderRadius: BorderRadius.circular(999),
                    ),
                  ),
                ),
                Positioned(
                  left: thumbLeft,
                  child: Container(
                    width: 8,
                    height: 8,
                    decoration: BoxDecoration(
                      color: active,
                      shape: BoxShape.circle,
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

  void _emit(double nextValue) {
    if ((_effectiveValue - nextValue).abs() < 0.000001) {
      return;
    }
    setState(() => _activeValue = nextValue);
    widget.onChanged(nextValue);
  }

  double _resolve(double dx, double width) {
    if (width <= 0) {
      return widget.value;
    }
    final normalized = (dx / width).clamp(0.0, 1.0);
    final raw = widget.min + normalized * (widget.max - widget.min);
    final snap = widget.step;
    if (snap == null || snap <= 0) {
      return raw;
    }
    return (raw / snap).round() * snap;
  }
}

class _EffectColorControl extends StatefulWidget {
  const _EffectColorControl({
    required this.value,
    required this.enabled,
    required this.onChanged,
    required this.onChanging,
  });

  final List<double> value;
  final bool enabled;
  final ValueChanged<Object?> onChanged;
  final ValueChanged<Object?> onChanging;

  @override
  State<_EffectColorControl> createState() => _EffectColorControlState();
}

class _EffectColorControlState extends State<_EffectColorControl> {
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
          onChanging: (color) => widget.onChanging(_linearFromColor(color)),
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
