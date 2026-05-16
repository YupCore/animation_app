import 'dart:async';

import 'package:animation_app/shared/engine/engine_project_settings.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/color_picker/color_picker_panel.dart';
import 'package:animation_app/shared/ui/app_tooltip.dart';
import 'package:flutter/material.dart' as m;
import 'package:flutter/services.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

const _customPresetId = 'custom';

const _compositionPresets =
    <
      ({
        String id,
        String label,
        String description,
        EngineProjectSettings settings,
      })
    >[
      (
        id: 'hd_1080_24',
        label: 'HD 1080p / 24 fps',
        description: '1920 x 1080, cinematic timing',
        settings: EngineProjectSettings(
          width: 1920,
          height: 1080,
          fpsNumerator: 24,
          fpsDenominator: 1,
          durationFrames: 240,
          backgroundR: 0.0,
          backgroundG: 0.0,
          backgroundB: 0.0,
          backgroundA: 1.0,
        ),
      ),
      (
        id: 'hd_1080_30',
        label: 'HD 1080p / 30 fps',
        description: '1920 x 1080, general video',
        settings: EngineProjectSettings(
          width: 1920,
          height: 1080,
          fpsNumerator: 30,
          fpsDenominator: 1,
          durationFrames: 300,
          backgroundR: 0.0,
          backgroundG: 0.0,
          backgroundB: 0.0,
          backgroundA: 1.0,
        ),
      ),
      (
        id: 'hd_1080_60',
        label: 'HD 1080p / 60 fps',
        description: '1920 x 1080, smooth motion',
        settings: EngineProjectSettings(
          width: 1920,
          height: 1080,
          fpsNumerator: 60,
          fpsDenominator: 1,
          durationFrames: 600,
          backgroundR: 0.0,
          backgroundG: 0.0,
          backgroundB: 0.0,
          backgroundA: 1.0,
        ),
      ),
      (
        id: 'uhd_4k_30',
        label: 'UHD 4K / 30 fps',
        description: '3840 x 2160, high detail',
        settings: EngineProjectSettings(
          width: 3840,
          height: 2160,
          fpsNumerator: 30,
          fpsDenominator: 1,
          durationFrames: 300,
          backgroundR: 0.0,
          backgroundG: 0.0,
          backgroundB: 0.0,
          backgroundA: 1.0,
        ),
      ),
      (
        id: 'square_1080_24',
        label: 'Square 1080 / 24 fps',
        description: '1080 x 1080, social loops',
        settings: EngineProjectSettings(
          width: 1080,
          height: 1080,
          fpsNumerator: 24,
          fpsDenominator: 1,
          durationFrames: 240,
          backgroundR: 0.0,
          backgroundG: 0.0,
          backgroundB: 0.0,
          backgroundA: 1.0,
        ),
      ),
      (
        id: 'vertical_1080_30',
        label: 'Vertical 1080 / 30 fps',
        description: '1080 x 1920, portrait output',
        settings: EngineProjectSettings(
          width: 1080,
          height: 1920,
          fpsNumerator: 30,
          fpsDenominator: 1,
          durationFrames: 300,
          backgroundR: 0.0,
          backgroundG: 0.0,
          backgroundB: 0.0,
          backgroundA: 1.0,
        ),
      ),
    ];

class ProjectSettingsForm extends StatefulWidget {
  const ProjectSettingsForm({
    required this.initialSettings,
    required this.submitLabel,
    required this.onSubmit,
    required this.onCancel,
    this.cancelLabel = 'Cancel',
    this.errorMessage,
    this.busy = false,
    this.enabled = true,
    this.showPresets = false,
    super.key,
  });

  final EngineProjectSettings initialSettings;
  final String submitLabel;
  final String cancelLabel;
  final String? errorMessage;
  final bool busy;
  final bool enabled;
  final bool showPresets;
  final Future<void> Function(EngineProjectSettings settings) onSubmit;
  final VoidCallback onCancel;

  @override
  State<ProjectSettingsForm> createState() => _ProjectSettingsFormState();
}

class _ProjectSettingsFormState extends State<ProjectSettingsForm> {
  late final ScrollController _scrollController;
  late final TextEditingController _widthController;
  late final TextEditingController _heightController;
  late final TextEditingController _fpsController;
  late final TextEditingController _durationController;
  late ColorDerivative _backgroundColor;
  late String _selectedPresetId;
  String? _draftError;

  @override
  void initState() {
    super.initState();
    _scrollController = ScrollController();
    _widthController = TextEditingController();
    _heightController = TextEditingController();
    _fpsController = TextEditingController();
    _durationController = TextEditingController();
    _writeSettings(widget.initialSettings);
  }

  @override
  void didUpdateWidget(covariant ProjectSettingsForm oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (oldWidget.initialSettings != widget.initialSettings) {
      _writeSettings(widget.initialSettings);
      _draftError = null;
    }
  }

  @override
  void dispose() {
    _scrollController.dispose();
    _widthController.dispose();
    _heightController.dispose();
    _fpsController.dispose();
    _durationController.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final errorMessage = _draftError ?? widget.errorMessage;
    final draftSettings = _readDraftSettings(showError: false);

    return Column(
      key: const ValueKey('project-settings-form'),
      mainAxisSize: MainAxisSize.min,
      crossAxisAlignment: CrossAxisAlignment.stretch,
      spacing: AppDims.panelPadMd,
      children: [
        Flexible(
          child: Scrollbar(
            controller: _scrollController,
            thumbVisibility: true,
            child: SingleChildScrollView(
              controller: _scrollController,
              padding: const EdgeInsets.only(
                right: AppDims.panelPadMd,
                bottom: AppDims.panelPadMd,
              ),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.stretch,
                spacing: AppDims.panelPadMd,
                children: [
                  if (widget.showPresets)
                    _PresetSelect(
                      selectedPresetId: _selectedPresetId,
                      onChanged: _applyPreset,
                    ),
                  _SummaryStrip(settings: draftSettings),
                  _SectionSurface(
                    title: 'Format',
                    child: Column(
                      crossAxisAlignment: CrossAxisAlignment.stretch,
                      spacing: AppDims.gapMd,
                      children: [
                        _ProjectNumberField(
                          key: const ValueKey('project-width-field'),
                          label: 'Width',
                          suffix: 'px',
                          controller: _widthController,
                          onEdited: _markCustom,
                        ),
                        _ProjectNumberField(
                          key: const ValueKey('project-height-field'),
                          label: 'Height',
                          suffix: 'px',
                          controller: _heightController,
                          onEdited: _markCustom,
                        ),
                        _ProjectNumberField(
                          key: const ValueKey('project-fps-field'),
                          label: 'Frame rate',
                          suffix: 'fps',
                          controller: _fpsController,
                          onEdited: _markCustom,
                        ),
                        _ProjectNumberField(
                          key: const ValueKey('project-duration-field'),
                          label: 'Duration',
                          suffix: 'H:MM:SS:FF',
                          suffixWidth: 74,
                          controller: _durationController,
                          keyboardType: TextInputType.datetime,
                          inputFormatters: [
                            FilteringTextInputFormatter.allow(
                              RegExp(r'[0-9:]'),
                            ),
                          ],
                          onEdited: _markCustom,
                        ),
                      ],
                    ),
                  ),
                  _SectionSurface(
                    title: 'Background',
                    child: _ProjectBackgroundPicker(
                      color: _backgroundColor,
                      onChanging: _setBackgroundColor,
                      onChanged: _setBackgroundColor,
                    ),
                  ),
                ],
              ),
            ),
          ),
        ),
        if (errorMessage != null)
          DecoratedBox(
            decoration: BoxDecoration(
              color: colors.destructive.withValues(alpha: 0.12),
              border: Border.all(
                color: colors.destructive.withValues(alpha: 0.42),
              ),
              borderRadius: BorderRadius.circular(AppDims.radius),
            ),
            child: Padding(
              padding: const EdgeInsets.all(AppDims.gapMd),
              child: Text(
                errorMessage,
                style: TextStyle(color: colors.destructive),
              ).small(),
            ),
          ),
        Row(
          mainAxisAlignment: MainAxisAlignment.end,
          children: [
            Button.primary(
              key: const ValueKey('project-settings-submit'),
              enabled: widget.enabled && !widget.busy,
              onPressed: _submit,
              child: Text(widget.submitLabel),
            ),
          ],
        ),
      ],
    );
  }

  void _writeSettings(EngineProjectSettings settings) {
    _widthController.text = settings.width.toString();
    _heightController.text = settings.height.toString();
    _fpsController.text = settings.fpsNumerator.toString();
    _durationController.text = _formatDurationTimecode(settings);
    _backgroundColor = _colorFromSettings(settings);
    _selectedPresetId = _presetForSettings(settings) ?? _customPresetId;
  }

  void _applyPreset(String presetId) {
    final settings = _settingsForPreset(presetId);
    if (settings == null) {
      setState(() => _selectedPresetId = _customPresetId);
      return;
    }
    setState(() {
      _widthController.text = settings.width.toString();
      _heightController.text = settings.height.toString();
      _fpsController.text = settings.fpsNumerator.toString();
      _durationController.text = _formatDurationTimecode(settings);
      _backgroundColor = _colorFromSettings(settings);
      _selectedPresetId = presetId;
      _draftError = null;
    });
  }

  void _markCustom() {
    if (_selectedPresetId == _customPresetId) {
      return;
    }
    setState(() => _selectedPresetId = _customPresetId);
  }

  void _setBackgroundColor(ColorDerivative color) {
    setState(() {
      _backgroundColor = color;
      _selectedPresetId = _customPresetId;
    });
  }

  Future<void> _submit() async {
    final settings = _readDraftSettings(showError: true);
    if (settings == null) {
      return;
    }
    await widget.onSubmit(settings);
  }

  EngineProjectSettings? _readDraftSettings({required bool showError}) {
    final width = _readPositiveInt(_widthController.text);
    final height = _readPositiveInt(_heightController.text);
    final fps = _readPositiveInt(_fpsController.text);
    if (width == null || height == null || fps == null) {
      if (showError) {
        setState(() {
          _draftError = 'Use positive whole numbers for format settings.';
        });
      }
      return null;
    }
    final duration = _parseDurationTimecode(_durationController.text, fps);
    if (duration == null) {
      if (showError) {
        setState(() {
          _draftError =
              'Use duration as H:MM:SS:FF with frames below the frame rate.';
        });
      }
      return null;
    }

    if (showError) {
      setState(() => _draftError = null);
    }
    return EngineProjectSettings(
      width: width,
      height: height,
      fpsNumerator: fps,
      fpsDenominator: 1,
      durationFrames: duration,
      backgroundR: _backgroundColor.red / 255.0,
      backgroundG: _backgroundColor.green / 255.0,
      backgroundB: _backgroundColor.blue / 255.0,
      backgroundA: _backgroundColor.opacity.clamp(0.0, 1.0),
    );
  }
}

class _PresetSelect extends StatelessWidget {
  const _PresetSelect({
    required this.selectedPresetId,
    required this.onChanged,
  });

  final String selectedPresetId;
  final ValueChanged<String> onChanged;

  @override
  Widget build(BuildContext context) {
    return _SectionSurface(
      title: 'Preset',
      child: Select<String>(
        filled: true,
        value: selectedPresetId,
        itemBuilder: (context, value) => _PresetLabel(
          label: _presetLabel(value),
          description: _presetDescription(value),
        ),
        onChanged: (value) {
          if (value != null) {
            onChanged(value);
          }
        },
        popup: SelectPopup(
          items: SelectItemList(
            children: [
              const SelectItemButton(
                value: _customPresetId,
                child: _PresetLabel(
                  label: 'Custom',
                  description: 'Use the values below',
                ),
              ),
              for (final preset in _compositionPresets)
                SelectItemButton(
                  value: preset.id,
                  child: _PresetLabel(
                    label: preset.label,
                    description: preset.description,
                  ),
                ),
            ],
          ),
        ).call,
      ),
    );
  }
}

class _PresetLabel extends StatelessWidget {
  const _PresetLabel({required this.label, required this.description});

  final String label;
  final String description;

  @override
  Widget build(BuildContext context) {
    return Column(
      mainAxisSize: MainAxisSize.min,
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [Text(label).small.foreground, Text(description).xSmall.muted],
    );
  }
}

class _SummaryStrip extends StatelessWidget {
  const _SummaryStrip({required this.settings});

  final EngineProjectSettings? settings;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final textColor = colors.mutedForeground;
    final current = settings;
    final summary = current == null
        ? 'Invalid draft'
        : '${current.width} x ${current.height}  |  '
              '${_formatFps(current)}  |  '
              '${_formatDuration(current)}';

    return DecoratedBox(
      decoration: BoxDecoration(
        color: colors.editorControlSurface.withValues(alpha: 0.72),
        border: Border.all(color: colors.border),
        borderRadius: BorderRadius.circular(AppDims.radius),
      ),
      child: Padding(
        padding: const EdgeInsets.symmetric(
          horizontal: AppDims.panelPadMd,
          vertical: AppDims.gapSm,
        ),
        child: Text(summary, style: TextStyle(color: textColor)).small(),
      ),
    );
  }
}

class _SectionSurface extends StatelessWidget {
  const _SectionSurface({required this.title, required this.child});

  final String title;
  final Widget child;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return DecoratedBox(
      decoration: BoxDecoration(
        color: colors.card.withValues(alpha: 0.55),
        border: Border.all(color: colors.border),
        borderRadius: BorderRadius.circular(AppDims.radius),
      ),
      child: Padding(
        padding: const EdgeInsets.all(AppDims.panelPadMd),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          spacing: AppDims.gapSm,
          children: [
            Text(
              title,
              style: TextStyle(
                color: colors.mutedForeground,
                fontSize: 11,
                fontWeight: FontWeight.w700,
              ),
            ),
            child,
          ],
        ),
      ),
    );
  }
}

class _ProjectNumberField extends StatelessWidget {
  const _ProjectNumberField({
    required this.label,
    required this.suffix,
    required this.controller,
    required this.onEdited,
    this.inputFormatters,
    this.keyboardType = TextInputType.number,
    this.suffixWidth = 48,
    super.key,
  });

  final String label;
  final String suffix;
  final TextEditingController controller;
  final VoidCallback onEdited;
  final List<TextInputFormatter>? inputFormatters;
  final TextInputType keyboardType;
  final double suffixWidth;

  @override
  Widget build(BuildContext context) {
    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      spacing: 4,
      children: [
        Text(label).xSmall.muted,
        Row(
          spacing: AppDims.gapSm,
          children: [
            Expanded(
              child: TextField(
                controller: controller,
                inputFormatters:
                    inputFormatters ?? [FilteringTextInputFormatter.digitsOnly],
                keyboardType: keyboardType,
                onChanged: (_) => onEdited(),
              ),
            ),
            SizedBox(width: suffixWidth, child: Text(suffix).xSmall.muted),
          ],
        ),
      ],
    );
  }
}

class _ProjectBackgroundPicker extends StatefulWidget {
  const _ProjectBackgroundPicker({
    required this.color,
    required this.onChanging,
    required this.onChanged,
  });

  final ColorDerivative color;
  final ValueChanged<ColorDerivative> onChanging;
  final ValueChanged<ColorDerivative> onChanged;

  @override
  State<_ProjectBackgroundPicker> createState() =>
      _ProjectBackgroundPickerState();
}

class _ProjectBackgroundPickerState extends State<_ProjectBackgroundPicker> {
  static const String _regionGroupId = 'project-background-picker';

  final GlobalKey<OverlayHandlerStateMixin> _pickerOverlayKey =
      GlobalKey<OverlayHandlerStateMixin>(
        debugLabel: 'project-background-picker',
      );
  OverlayCompleter<void>? _pickerCompleter;

  @override
  void dispose() {
    unawaited(_pickerOverlayKey.currentState?.close(true) ?? Future.value());
    super.dispose();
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
      regionGroupId: _regionGroupId,
      handler: OverlayHandler.popover,
      builder: (context) {
        return ColorPickerPanel(
          value: widget.color,
          onChanging: widget.onChanging,
          onChanged: widget.onChanged,
        );
      },
    );

    unawaited(
      _pickerCompleter!.animationFuture.then((_) {
        _pickerCompleter = null;
      }),
    );
  }

  @override
  Widget build(BuildContext context) {
    return TapRegion(
      groupId: _regionGroupId,
      child: _ColorPreview(color: widget.color, onTap: _openColorPicker),
    );
  }
}

class _ColorPreview extends StatelessWidget {
  const _ColorPreview({required this.color, required this.onTap});

  final ColorDerivative color;
  final void Function(BuildContext context) onTap;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final colorLabel =
        color.red.round() == 0 &&
            color.green.round() == 0 &&
            color.blue.round() == 0
        ? 'Black'
        : '#${color.red.round().toRadixString(16).padLeft(2, '0')}'
              '${color.green.round().toRadixString(16).padLeft(2, '0')}'
              '${color.blue.round().toRadixString(16).padLeft(2, '0')}';

    return Row(
      key: const ValueKey('project-background-color-control'),
      mainAxisSize: MainAxisSize.min,
      spacing: AppDims.gapMd,
      children: [
        Text('Background Color:').xSmall.muted,
        AppTooltip(
          message: 'Background color',
          child: GestureDetector(
            onTap: () => onTap(context),
            child: Container(
              key: const ValueKey('project-background-color-swatch'),
              width: 40,
              height: 22,
              decoration: BoxDecoration(
                color: color.toColor(),
                border: Border.all(
                  color: colors.foreground.withValues(alpha: 0.38),
                ),
              ),
            ),
          ),
        ),
        SizedBox.square(
          dimension: 22,
          child: Button(
            onPressed: () => onTap(context),
            style: ButtonStyle(
              variance: ButtonVariance.ghost.copyWith(
                padding: (context, states, padding) => EdgeInsets.zero,
              ),
              density: ButtonDensity.icon,
            ),
            child: m.Icon(
              m.Icons.colorize,
              size: 14,
              color: colors.mutedForeground,
            ),
          ),
        ),
        Flexible(
          child: Text(colorLabel, overflow: TextOverflow.ellipsis).xSmall.muted,
        ),
      ],
    );
  }
}

int? _readPositiveInt(String raw) {
  final value = int.tryParse(raw.trim());
  if (value == null || value <= 0) {
    return null;
  }
  return value;
}

EngineProjectSettings? _settingsForPreset(String presetId) {
  for (final preset in _compositionPresets) {
    if (preset.id == presetId) {
      return preset.settings;
    }
  }
  return null;
}

String? _presetForSettings(EngineProjectSettings settings) {
  for (final preset in _compositionPresets) {
    if (preset.settings == settings) {
      return preset.id;
    }
  }
  return null;
}

String _presetLabel(String presetId) {
  if (presetId == _customPresetId) {
    return 'Custom';
  }
  for (final preset in _compositionPresets) {
    if (preset.id == presetId) {
      return preset.label;
    }
  }
  return 'Custom';
}

String _presetDescription(String presetId) {
  if (presetId == _customPresetId) {
    return 'Use the values below';
  }
  for (final preset in _compositionPresets) {
    if (preset.id == presetId) {
      return preset.description;
    }
  }
  return 'Use the values below';
}

String _formatFps(EngineProjectSettings settings) {
  return '${settings.framesPerSecond.toStringAsFixed(0)} fps';
}

String _formatDuration(EngineProjectSettings settings) {
  return _formatDurationTimecode(settings);
}

String _formatDurationTimecode(EngineProjectSettings settings) {
  final fps = settings.framesPerSecond.round().clamp(1, 999);
  final totalFrames = settings.durationFrames;
  final totalSeconds = totalFrames ~/ fps;
  final frame = totalFrames % fps;
  final hours = totalSeconds ~/ 3600;
  final minutes = (totalSeconds ~/ 60) % 60;
  final seconds = totalSeconds % 60;

  String twoDigits(int value) => value.toString().padLeft(2, '0');
  return '$hours:${twoDigits(minutes)}:${twoDigits(seconds)}:'
      '${twoDigits(frame)}';
}

int? _parseDurationTimecode(String raw, int fps) {
  if (fps <= 0) {
    return null;
  }
  final parts = raw.trim().split(':');
  if (parts.length != 4) {
    return null;
  }
  final hours = int.tryParse(parts[0]);
  final minutes = int.tryParse(parts[1]);
  final seconds = int.tryParse(parts[2]);
  final frame = int.tryParse(parts[3]);
  if (hours == null ||
      minutes == null ||
      seconds == null ||
      frame == null ||
      hours < 0 ||
      minutes < 0 ||
      minutes > 59 ||
      seconds < 0 ||
      seconds > 59 ||
      frame < 0 ||
      frame >= fps) {
    return null;
  }

  final totalFrames = ((hours * 3600) + (minutes * 60) + seconds) * fps + frame;
  return totalFrames > 0 ? totalFrames : null;
}

ColorDerivative _colorFromSettings(EngineProjectSettings settings) {
  int channel(double value) => (value.clamp(0.0, 1.0) * 255.0).round();
  return ColorDerivative.fromColor(
    Color.fromRGBO(
      channel(settings.backgroundR),
      channel(settings.backgroundG),
      channel(settings.backgroundB),
      settings.backgroundA.clamp(0.0, 1.0),
    ),
  );
}
