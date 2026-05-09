import 'package:animation_app/features/right_panel/application/right_panel_brush_controller.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:flutter/services.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class BrushPropertiesPanel extends ConsumerWidget {
  const BrushPropertiesPanel({super.key});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final state = ref.watch(rightPanelBrushControllerProvider);
    final controller = ref.read(rightPanelBrushControllerProvider.notifier);
    final settings = state.settings;
    final presets = state.presetNames;
    final selectedPreset = presets.contains(settings.name)
        ? settings.name
        : (presets.isEmpty ? null : presets.first);

    return SingleChildScrollView(
      padding: const EdgeInsets.all(10),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        spacing: 10,
        children: [
          Row(
            spacing: 8,
            children: [
              Expanded(
                child: Select<String>(
                  value: selectedPreset,
                  itemBuilder: (context, value) => Text(value),
                  onChanged: (next) {
                    if (next != null) {
                      controller.loadPreset(next);
                    }
                  },
                  placeholder: const Text('Select preset'),
                  popup: SelectPopup(
                    items: SelectItemList(
                      children: [
                        for (final preset in presets)
                          SelectItemButton(value: preset, child: Text(preset)),
                      ],
                    ),
                  ).call,
                ),
              ),
              IconButton.ghost(
                onPressed: controller.refreshPresets,
                icon: const Icon(Icons.refresh),
              ),
            ],
          ),
          const _SectionLabel('General'),
          _ParamField(
            label: 'Size',
            value: settings.size.baseValue,
            source: settings.size.source,
            min: 1,
            max: 500,
            onChanged: (v, source) => controller.updateSetting(
              (current) => current.copyWith(
                size: current.size.copyWith(baseValue: v, source: source),
              ),
            ),
          ),
          _ParamField(
            label: 'Opacity',
            value: settings.opacity.baseValue,
            source: settings.opacity.source,
            min: 0,
            max: 1,
            onChanged: (v, source) => controller.updateSetting(
              (current) => current.copyWith(
                opacity: current.opacity.copyWith(baseValue: v, source: source),
              ),
            ),
          ),
          _ParamField(
            label: 'Flow',
            value: settings.flow.baseValue,
            source: settings.flow.source,
            min: 0,
            max: 1,
            onChanged: (v, source) => controller.updateSetting(
              (current) => current.copyWith(
                flow: current.flow.copyWith(baseValue: v, source: source),
              ),
            ),
          ),
          const _SectionLabel('Shape'),
          _ParamField(
            label: 'Hardness',
            value: settings.hardness.baseValue,
            source: settings.hardness.source,
            min: 0,
            max: 1,
            onChanged: (v, source) => controller.updateSetting(
              (current) => current.copyWith(
                hardness: current.hardness.copyWith(
                  baseValue: v,
                  source: source,
                ),
              ),
            ),
          ),
          _ParamField(
            label: 'Spacing',
            value: settings.spacing.baseValue,
            source: settings.spacing.source,
            min: 0.01,
            max: 5,
            onChanged: (v, source) => controller.updateSetting(
              (current) => current.copyWith(
                spacing: current.spacing.copyWith(baseValue: v, source: source),
              ),
            ),
          ),
          const _SectionLabel('Future Sections'),
          const Text('Color dynamics scaffold'),
          const Text('Stroke scaffold'),
          const Text('Masking scaffold'),
          const Text('Precision scaffold'),
          if (state.busy) const Text('Syncing brush with engine...'),
        ],
      ),
    );
  }
}

class _SectionLabel extends StatelessWidget {
  const _SectionLabel(this.text);
  final String text;

  @override
  Widget build(BuildContext context) {
    return Text(text, style: const TextStyle(fontWeight: FontWeight.bold));
  }
}

class _ParamField extends StatefulWidget {
  const _ParamField({
    required this.label,
    required this.value,
    required this.source,
    required this.min,
    required this.max,
    required this.onChanged,
  });

  final String label;
  final double value;
  final InputSource source;
  final double min;
  final double max;
  final Future<void> Function(double value, InputSource source) onChanged;

  @override
  State<_ParamField> createState() => _ParamFieldState();
}

class _ParamFieldState extends State<_ParamField> {
  late final TextEditingController _controller;
  bool _focused = false;

  @override
  void initState() {
    super.initState();
    _controller = TextEditingController(text: widget.value.toStringAsFixed(3));
  }

  @override
  void didUpdateWidget(covariant _ParamField oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (!_focused && oldWidget.value != widget.value) {
      _controller.text = widget.value.toStringAsFixed(3);
    }
  }

  @override
  void dispose() {
    _controller.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    return Row(
      spacing: 6,
      children: [
        SizedBox(width: 90, child: Text(widget.label)),
        Expanded(
          child: Focus(
            onFocusChange: (value) => setState(() => _focused = value),
            child: TextField(
              controller: _controller,
              inputFormatters: [
                TextInputFormatter.withFunction(
                  (oldValue, newValue) => newValue,
                ),
              ],
              onChanged: (value) {
                final parsed = double.tryParse(value);
                if (parsed == null) return;
                final clamped = parsed.clamp(widget.min, widget.max).toDouble();
                widget.onChanged(clamped, widget.source);
              },
            ),
          ),
        ),
        SizedBox(
          width: 120,
          child: Select<InputSource>(
            value: widget.source,
            itemBuilder: (context, value) => Text(_sourceName(value)),
            onChanged: (source) {
              if (source != null) {
                final parsed =
                    double.tryParse(_controller.text) ?? widget.value;
                widget.onChanged(
                  parsed.clamp(widget.min, widget.max).toDouble(),
                  source,
                );
              }
            },
            popup: SelectPopup(
              items: SelectItemList(
                children: [
                  for (final source in InputSource.values)
                    SelectItemButton(
                      value: source,
                      child: Text(_sourceName(source)),
                    ),
                ],
              ),
            ).call,
          ),
        ),
      ],
    );
  }

  String _sourceName(InputSource source) {
    switch (source) {
      case InputSource.constant:
        return 'Const';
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
