import 'dart:async';
import 'dart:io';

import 'package:animation_app/features/right_panel/presentation/effects_browser.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/color_picker/color_picker_panel.dart';
import 'package:animation_app/shared/ui/drag_input_field.dart';
import 'package:animation_app/shared/ui/editor_switch.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class RightFxPanel extends ConsumerStatefulWidget {
  const RightFxPanel({super.key});

  @override
  ConsumerState<RightFxPanel> createState() => _RightFxPanelState();
}

class _RightFxPanelState extends ConsumerState<RightFxPanel> {
  List<EngineEffectPackageInfo> _packages = const [];
  EngineLayerEffectStackSnapshot? _stack;
  String? _error;
  bool _loading = false;
  int _generation = 0;

  @override
  void initState() {
    super.initState();
    ref.listenManual(
      timelinePanelControllerProvider.select(
        (state) => (state.activeCompositionId, state.activeLayerId),
      ),
      (_, _) => unawaited(_reload()),
      fireImmediately: true,
    );
    ref.listenManual(
      engineServiceProvider.select((state) => state.initialized),
      (_, initialized) {
        if (initialized) {
          unawaited(_reloadPackages());
        }
      },
      fireImmediately: true,
    );
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final activeLayer = _activeLayer(
      ref.watch(timelinePanelControllerProvider),
    );
    return ColoredBox(
      color: colors.panel,
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          _FxHeader(layer: activeLayer),
          if (activeLayer != null)
            EffectsBrowser(
              packages: _packages,
              enabled: !_loading && !activeLayer.locked,
              onAdd: (package) => unawaited(_addEffect(activeLayer, package)),
            ),
          Expanded(child: _body(activeLayer)),
        ],
      ),
    );
  }

  Widget _body(EngineLayerSnapshot? activeLayer) {
    if (activeLayer == null) {
      return Center(child: const Text('No layer selected').small.muted);
    }
    if (_loading && _stack == null) {
      return Center(child: const Text('Loading effects...').small.muted);
    }
    final stack = _stack;
    if (_error != null && stack == null) {
      return Center(child: Text(_error!).small.muted);
    }
    final effects = stack?.effects ?? const <EngineLayerEffectSnapshot>[];
    if (effects.isEmpty) {
      return Center(child: const Text('No effects on this layer').small.muted);
    }
    return ListView.separated(
      key: const ValueKey('right-fx-stack-list'),
      padding: const EdgeInsets.all(AppDims.panelPad),
      itemCount: effects.length + (_error == null ? 0 : 1),
      separatorBuilder: (_, _) => const SizedBox(height: AppDims.gapMd),
      itemBuilder: (context, index) {
        if (_error != null && index == 0) {
          return Text(_error!).xSmall.muted;
        }
        final effect = effects[index - (_error == null ? 0 : 1)];
        final package = _packageFor(effect.effectId);
        return _EffectCard(
          layer: activeLayer,
          effect: effect,
          package: package,
          readOnly: activeLayer.locked,
          onChanged: (parameters) =>
              unawaited(_updateEffect(activeLayer, effect, parameters)),
          onEnabledChanged: (enabled) =>
              unawaited(_setEnabled(activeLayer, effect, enabled)),
          onRemove: () => unawaited(_removeEffect(activeLayer, effect)),
        );
      },
    );
  }

  EngineLayerSnapshot? _activeLayer(TimelinePanelState state) {
    if (state.activeLayerId <= 0) {
      return null;
    }
    for (final layer in state.layers) {
      if (layer.id == state.activeLayerId) {
        return layer;
      }
    }
    return null;
  }

  EngineEffectPackageInfo? _packageFor(String effectId) {
    for (final package in _packages) {
      if (package.id == effectId) {
        return package;
      }
    }
    return null;
  }

  Future<void> _reloadPackages() async {
    try {
      final packages = await ref
          .read(engineServiceProvider.notifier)
          .getEffectPackageList();
      if (mounted) {
        setState(() => _packages = packages);
      }
    } catch (error) {
      if (mounted) {
        setState(() => _error = 'Effect package list failed: $error');
      }
    }
  }

  Future<void> _reload() async {
    final generation = ++_generation;
    final state = ref.read(timelinePanelControllerProvider);
    final layer = _activeLayer(state);
    if (layer == null || state.activeCompositionId == null) {
      setState(() {
        _stack = null;
        _error = null;
        _loading = false;
      });
      return;
    }
    setState(() {
      _loading = true;
      _error = null;
    });
    try {
      final stack = await ref
          .read(engineServiceProvider.notifier)
          .getLayerEffectStack(
            compositionId: layer.compositionId,
            layerId: layer.id,
          );
      if (!mounted || generation != _generation) {
        return;
      }
      setState(() {
        _stack = stack;
        _loading = false;
      });
    } catch (error) {
      if (!mounted || generation != _generation) {
        return;
      }
      setState(() {
        _loading = false;
        _error = 'Effect stack failed: $error';
      });
    }
  }

  Future<void> _addEffect(
    EngineLayerSnapshot layer,
    EngineEffectPackageInfo package,
  ) async {
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .addLayerEffect(
            compositionId: layer.compositionId,
            layerId: layer.id,
            packageId: package.id,
            version: package.version,
            parameters: package.defaultParameterMap(),
          );
      await ref
          .read(timelinePanelControllerProvider.notifier)
          .refreshActiveCompositionLayers();
      await _reload();
    } catch (error) {
      if (mounted) {
        setState(() => _error = 'Add effect failed: $error');
      }
    }
  }

  Future<void> _updateEffect(
    EngineLayerSnapshot layer,
    EngineLayerEffectSnapshot effect,
    Map<String, Object?> parameters,
  ) async {
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .updateLayerEffect(
            compositionId: layer.compositionId,
            layerId: layer.id,
            effectIndex: effect.effectIndex,
            parameters: parameters,
          );
      await _reload();
    } catch (error) {
      if (mounted) {
        setState(() => _error = 'Update effect failed: $error');
      }
    }
  }

  Future<void> _setEnabled(
    EngineLayerSnapshot layer,
    EngineLayerEffectSnapshot effect,
    bool enabled,
  ) async {
    await ref
        .read(engineServiceProvider.notifier)
        .setLayerEffectEnabled(
          compositionId: layer.compositionId,
          layerId: layer.id,
          effectIndex: effect.effectIndex,
          enabled: enabled,
        );
    await _reload();
  }

  Future<void> _removeEffect(
    EngineLayerSnapshot layer,
    EngineLayerEffectSnapshot effect,
  ) async {
    await ref
        .read(engineServiceProvider.notifier)
        .removeLayerEffect(
          compositionId: layer.compositionId,
          layerId: layer.id,
          effectIndex: effect.effectIndex,
        );
    await ref
        .read(timelinePanelControllerProvider.notifier)
        .refreshActiveCompositionLayers();
    await _reload();
  }
}

class _FxHeader extends StatelessWidget {
  const _FxHeader({required this.layer});

  final EngineLayerSnapshot? layer;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Container(
      height: AppDims.editorTabBarHeight,
      padding: const EdgeInsets.symmetric(horizontal: AppDims.panelPadLg),
      decoration: BoxDecoration(
        color: colors.tracksHeader,
        border: Border(bottom: BorderSide(color: colors.border)),
      ),
      alignment: Alignment.centerLeft,
      child: Text(layer == null ? 'Effects' : 'Effects - ${layer!.name}').small,
    );
  }
}

class _EffectCard extends StatelessWidget {
  const _EffectCard({
    required this.layer,
    required this.effect,
    required this.package,
    required this.readOnly,
    required this.onChanged,
    required this.onEnabledChanged,
    required this.onRemove,
  });

  final EngineLayerSnapshot layer;
  final EngineLayerEffectSnapshot effect;
  final EngineEffectPackageInfo? package;
  final bool readOnly;
  final ValueChanged<Map<String, Object?>> onChanged;
  final ValueChanged<bool> onEnabledChanged;
  final VoidCallback onRemove;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final package = this.package;
    return DecoratedBox(
      decoration: BoxDecoration(
        color: colors.card,
        border: Border.all(color: colors.border),
        borderRadius: BorderRadius.circular(8),
      ),
      child: Padding(
        padding: const EdgeInsets.all(AppDims.panelPad),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            Row(
              children: [
                _EffectThumbnail(package: package),
                const SizedBox(width: AppDims.gapMd),
                Expanded(
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      Text(package?.name ?? effect.effectId).small,
                      Text(effect.effectVersion).xSmall.muted,
                    ],
                  ),
                ),
                EditorSwitch(
                  value: effect.enabled,
                  enabled: !readOnly,
                  onChanged: onEnabledChanged,
                ),
                const SizedBox(width: AppDims.gapSm),
                Button.outline(
                  enabled: !readOnly,
                  onPressed: onRemove,
                  child: const Text('Remove'),
                ),
              ],
            ),
            const SizedBox(height: AppDims.gapMd),
            if (package == null)
              const Text('Package manifest is missing.').small.muted
            else
              for (final group in package.parameterGroups) ...[
                if (group.label.isNotEmpty) Text(group.label).xSmall.muted,
                for (final parameter in group.parameters)
                  if (_isParameterVisible(parameter, effect.parameters))
                    _ParameterRow(
                      parameter: parameter,
                      value: effect.parameters[parameter.id],
                      parameters: effect.parameters,
                      enabled:
                          !readOnly &&
                          _isParameterEnabled(parameter, effect.parameters),
                      onChanged: onChanged,
                    ),
              ],
          ],
        ),
      ),
    );
  }
}

class _EffectThumbnail extends StatelessWidget {
  const _EffectThumbnail({required this.package});

  final EngineEffectPackageInfo? package;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final thumbnailRef = package?.thumbnailRef;
    final file = thumbnailRef == null ? null : File(thumbnailRef);
    final hasFile = file != null && file.existsSync();
    return ClipRRect(
      borderRadius: BorderRadius.circular(6),
      child: DecoratedBox(
        decoration: BoxDecoration(
          color: colors.muted.withValues(alpha: 0.4),
          border: Border.all(color: colors.border),
        ),
        child: SizedBox(
          width: 36,
          height: 36,
          child: hasFile
              ? Image.file(file, fit: BoxFit.cover)
              : Center(child: Text(package?.name.characters.first ?? '?')),
        ),
      ),
    );
  }
}

class _ParameterRow extends StatefulWidget {
  const _ParameterRow({
    required this.parameter,
    required this.value,
    required this.parameters,
    required this.enabled,
    required this.onChanged,
  });

  final EngineEffectParameter parameter;
  final Object? value;
  final Map<String, Object?> parameters;
  final bool enabled;
  final ValueChanged<Map<String, Object?>> onChanged;

  @override
  State<_ParameterRow> createState() => _ParameterRowState();
}

class _ParameterRowState extends State<_ParameterRow> {
  late final TextEditingController _controller;

  @override
  void initState() {
    super.initState();
    _controller = TextEditingController(text: _stringValue(widget.value));
  }

  @override
  void didUpdateWidget(covariant _ParameterRow oldWidget) {
    super.didUpdateWidget(oldWidget);
    final text = _stringValue(widget.value);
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
    return Padding(
      padding: const EdgeInsets.only(top: AppDims.gapSm),
      child: Row(
        crossAxisAlignment: CrossAxisAlignment.center,
        children: [
          Expanded(
            child: Text(
              widget.parameter.label,
              style: TextStyle(
                color: widget.enabled
                    ? colors.foreground
                    : colors.mutedForeground.withValues(alpha: 0.7),
              ),
            ).small,
          ),
          SizedBox(width: _controlWidth, child: _control(context)),
          const SizedBox(width: AppDims.gapSm),
          Button.ghost(
            enabled: widget.enabled && !_valueEqualsDefault(),
            onPressed: () => _commit(widget.parameter.defaultValue),
            child: const Text('Reset').xSmall,
          ),
        ],
      ),
    );
  }

  double get _controlWidth => widget.parameter.type == 'vec2' ? 168 : 132;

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
        _numberValue(widget.value),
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
      onSubmitted: (value) => _commit(_parse(value)),
    );
  }

  Widget _numericField(double value, {String? suffix, int? index}) {
    final parameter = widget.parameter;
    final type = parameter.type;
    final isInt = type == 'int';
    void commit(double parsed) {
      if (index == null) {
        _commit(isInt ? parsed.round() : parsed);
        return;
      }
      final values = _doubleList(widget.value, 2);
      values[index] = parsed;
      _commit(List<double>.unmodifiable(values));
    }

    final field = Row(
      children: [
        Expanded(
          child: _EffectNumericField(
            value: value,
            enabled: widget.enabled,
            wholeNumbers: isInt,
            decimalPlaces: type == 'percent' ? 3 : 2,
            step: parameter.step ?? (isInt ? 1.0 : 0.01),
            min: parameter.min,
            max: parameter.max,
            onChanged: commit,
          ),
        ),
        if (suffix != null) ...[
          const SizedBox(width: 4),
          Text(suffix).xSmall.muted,
        ],
      ],
    );
    final min = parameter.min;
    final max = parameter.max;
    if (index != null || isInt || min == null || max == null || min >= max) {
      return field;
    }
    return Column(
      mainAxisSize: MainAxisSize.min,
      children: [
        field,
        const SizedBox(height: 4),
        SizedBox(
          height: 14,
          child: _EffectMiniSlider(
            value: value,
            min: min,
            max: max,
            step: parameter.step,
            enabled: widget.enabled,
            onChanged: commit,
          ),
        ),
      ],
    );
  }

  Object? _parse(String text) {
    final type = widget.parameter.type;
    if (type == 'int') {
      return int.tryParse(text) ?? widget.value;
    }
    if (type == 'float' || type == 'angle' || type == 'percent') {
      return double.tryParse(text) ?? widget.value;
    }
    return text;
  }

  void _commit(Object? value) {
    final next = Map<String, Object?>.from(widget.parameters);
    next[widget.parameter.id] = value;
    widget.onChanged(Map.unmodifiable(next));
  }

  String _stringValue(Object? value) {
    if (value is double) {
      return _formatNumber(value);
    }
    if (value is int) {
      return value.toString();
    }
    return value?.toString() ?? '';
  }

  String _formatNumber(double value) {
    return value
        .toStringAsFixed(widget.parameter.type == 'percent' ? 3 : 2)
        .replaceFirst(RegExp(r'\.?0+$'), '');
  }

  bool _valueEqualsDefault() {
    return _parameterValueEquals(widget.value, widget.parameter.defaultValue);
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

class _EffectMiniSlider extends StatelessWidget {
  const _EffectMiniSlider({
    required this.value,
    required this.min,
    required this.max,
    required this.enabled,
    required this.onChanged,
    this.step,
  });

  final double value;
  final double min;
  final double max;
  final bool enabled;
  final double? step;
  final ValueChanged<double> onChanged;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final normalized = ((value - min) / (max - min)).clamp(0.0, 1.0);
    final active = enabled ? colors.primary : colors.mutedForeground;
    return LayoutBuilder(
      builder: (context, constraints) {
        final width = constraints.maxWidth;
        final thumbLeft = width <= 8
            ? 0.0
            : (normalized * width - 4).clamp(0.0, width - 8);
        return GestureDetector(
          behavior: HitTestBehavior.opaque,
          onTapDown: enabled
              ? (details) => _emit(details.localPosition.dx, width)
              : null,
          onHorizontalDragUpdate: enabled
              ? (details) => _emit(details.localPosition.dx, width)
              : null,
          child: MouseRegion(
            cursor: enabled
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

  void _emit(double dx, double width) {
    if (width <= 0) {
      return;
    }
    final normalized = (dx / width).clamp(0.0, 1.0);
    final raw = min + normalized * (max - min);
    final snap = step;
    if (snap == null || snap <= 0) {
      onChanged(raw);
      return;
    }
    onChanged((raw / snap).round() * snap);
  }
}

class _EffectColorControl extends StatefulWidget {
  const _EffectColorControl({
    required this.value,
    required this.enabled,
    required this.onChanged,
  });

  final List<double> value;
  final bool enabled;
  final ValueChanged<Object?> onChanged;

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

bool _isParameterVisible(
  EngineEffectParameter parameter,
  Map<String, Object?> parameters,
) {
  return _evaluateEnabledWhen(parameter.enabledWhen, parameters);
}

bool _isParameterEnabled(
  EngineEffectParameter parameter,
  Map<String, Object?> parameters,
) {
  return _evaluateEnabledWhen(parameter.enabledWhen, parameters);
}

bool _evaluateEnabledWhen(Object? condition, Map<String, Object?> parameters) {
  if (condition == null || condition is! Map) {
    return true;
  }
  final all = condition['all'];
  if (all is List) {
    return all.every((entry) => _evaluateEnabledWhen(entry, parameters));
  }
  final any = condition['any'];
  if (any is List) {
    return any.any((entry) => _evaluateEnabledWhen(entry, parameters));
  }
  final paramId = condition['param'];
  if (paramId is! String) {
    return true;
  }
  final value = parameters[paramId];
  if (condition.containsKey('eq')) {
    return _parameterValueEquals(value, condition['eq']);
  }
  if (condition.containsKey('neq')) {
    return !_parameterValueEquals(value, condition['neq']);
  }
  if (condition.containsKey('in')) {
    final values = condition['in'];
    return values is List &&
        values.any((entry) => _parameterValueEquals(value, entry));
  }
  if (condition.containsKey('notIn')) {
    final values = condition['notIn'];
    return values is List &&
        !values.any((entry) => _parameterValueEquals(value, entry));
  }
  final numericValue = _numberValue(value);
  if (condition.containsKey('gt')) {
    return numericValue > _numberValue(condition['gt']);
  }
  if (condition.containsKey('gte')) {
    return numericValue >= _numberValue(condition['gte']);
  }
  if (condition.containsKey('lt')) {
    return numericValue < _numberValue(condition['lt']);
  }
  if (condition.containsKey('lte')) {
    return numericValue <= _numberValue(condition['lte']);
  }
  return true;
}

bool _parameterValueEquals(Object? left, Object? right) {
  if (left is num && right is num) {
    return (left.toDouble() - right.toDouble()).abs() < 0.000001;
  }
  if (left is List && right is List && left.length == right.length) {
    for (var index = 0; index < left.length; index += 1) {
      if (!_parameterValueEquals(left[index], right[index])) {
        return false;
      }
    }
    return true;
  }
  return left == right;
}

double _numberValue(Object? value) {
  return value is num ? value.toDouble() : 0.0;
}

List<double> _doubleList(Object? value, int count) {
  if (value is List && value.length == count) {
    return [for (final entry in value) entry is num ? entry.toDouble() : 0.0];
  }
  return List<double>.filled(count, 0.0);
}

List<double> _colorValue(Object? value) => _doubleList(value, 4);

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
