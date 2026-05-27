import 'dart:async';
import 'dart:ui' as ui;

import 'package:animation_app/features/editor_shell/application/editor_color_coordinator.dart';
import 'package:animation_app/features/editor_shell/application/global_color_picker_client.dart';
import 'package:animation_app/features/toolbar/presentation/editor_color_adapter.dart';
import 'package:animation_app/shared/engine/engine_composition_settings.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/theme/icons.dart';
import 'package:animation_app/shared/ui/app_tooltip.dart';
import 'package:animation_app/shared/ui/color_picker/color_picker_panel.dart';
import 'package:animation_app/shared/ui/drag_input_field.dart';
import 'package:flutter/services.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_svg/flutter_svg.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

const _customPresetId = 'custom';
const _quickFpsValues = [24, 30, 60];

const _compositionPresets =
    <
      ({
        String id,
        String label,
        String description,
        EngineCompositionSettings settings,
      })
    >[
      (
        id: 'hd_1080_24',
        label: 'HD 1080p / 24 fps',
        description: '1920 x 1080, cinematic timing',
        settings: EngineCompositionSettings(
          width: 1920,
          height: 1080,
          fpsNumerator: 24,
          fpsDenominator: 1,
          durationFrames: 240,
          backgroundR: 1.0,
          backgroundG: 1.0,
          backgroundB: 1.0,
          backgroundA: 1.0,
        ),
      ),
      (
        id: 'hd_1080_30',
        label: 'HD 1080p / 30 fps',
        description: '1920 x 1080, general video',
        settings: EngineCompositionSettings(
          width: 1920,
          height: 1080,
          fpsNumerator: 30,
          fpsDenominator: 1,
          durationFrames: 300,
          backgroundR: 1.0,
          backgroundG: 1.0,
          backgroundB: 1.0,
          backgroundA: 1.0,
        ),
      ),
      (
        id: 'hd_1080_60',
        label: 'HD 1080p / 60 fps',
        description: '1920 x 1080, smooth motion',
        settings: EngineCompositionSettings(
          width: 1920,
          height: 1080,
          fpsNumerator: 60,
          fpsDenominator: 1,
          durationFrames: 600,
          backgroundR: 1.0,
          backgroundG: 1.0,
          backgroundB: 1.0,
          backgroundA: 1.0,
        ),
      ),
      (
        id: 'uhd_4k_30',
        label: 'UHD 4K / 30 fps',
        description: '3840 x 2160, high detail',
        settings: EngineCompositionSettings(
          width: 3840,
          height: 2160,
          fpsNumerator: 30,
          fpsDenominator: 1,
          durationFrames: 300,
          backgroundR: 1.0,
          backgroundG: 1.0,
          backgroundB: 1.0,
          backgroundA: 1.0,
        ),
      ),
      (
        id: 'square_1080_24',
        label: 'Square 1080 / 24 fps',
        description: '1080 x 1080, social loops',
        settings: EngineCompositionSettings(
          width: 1080,
          height: 1080,
          fpsNumerator: 24,
          fpsDenominator: 1,
          durationFrames: 240,
          backgroundR: 1.0,
          backgroundG: 1.0,
          backgroundB: 1.0,
          backgroundA: 1.0,
        ),
      ),
      (
        id: 'vertical_1080_30',
        label: 'Vertical 1080 / 30 fps',
        description: '1080 x 1920, portrait output',
        settings: EngineCompositionSettings(
          width: 1080,
          height: 1920,
          fpsNumerator: 30,
          fpsDenominator: 1,
          durationFrames: 300,
          backgroundR: 1.0,
          backgroundG: 1.0,
          backgroundB: 1.0,
          backgroundA: 1.0,
        ),
      ),
    ];

class CompositionSettingsForm extends StatefulWidget {
  const CompositionSettingsForm({
    required this.initialSettings,
    required this.submitLabel,
    required this.onSubmit,
    required this.onCancel,
    this.initialProjectName = '',
    this.cancelLabel = 'Cancel',
    this.errorMessage,
    this.busy = false,
    this.enabled = true,
    this.showPresets = false,
    this.showProjectName = false,
    this.popoverRegionGroupId,
    super.key,
  });

  final EngineCompositionSettings initialSettings;
  final String initialProjectName;
  final String submitLabel;
  final String cancelLabel;
  final String? errorMessage;
  final bool busy;
  final bool enabled;
  final bool showPresets;
  final bool showProjectName;
  final Object? popoverRegionGroupId;
  final Future<void> Function(
    EngineCompositionSettings settings,
    String projectName,
  )
  onSubmit;
  final VoidCallback onCancel;

  @override
  State<CompositionSettingsForm> createState() =>
      _CompositionSettingsFormState();
}

class _CompositionSettingsFormState extends State<CompositionSettingsForm> {
  late final TextEditingController _projectNameController;
  late final TextEditingController _widthController;
  late final TextEditingController _heightController;
  late final TextEditingController _fpsController;
  late final TextEditingController _fpsNumeratorController;
  late final TextEditingController _fpsDenominatorController;
  late final TextEditingController _durationController;
  late ColorDerivative _backgroundColor;
  late String _selectedPresetId;
  bool _advancedSelected = false;
  bool _syncingFpsControllers = false;
  String? _draftError;

  @override
  void initState() {
    super.initState();
    _projectNameController = TextEditingController(
      text: widget.initialProjectName,
    );
    _widthController = TextEditingController();
    _heightController = TextEditingController();
    _fpsController = TextEditingController();
    _fpsNumeratorController = TextEditingController();
    _fpsDenominatorController = TextEditingController();
    _durationController = TextEditingController();
    _writeSettings(widget.initialSettings);
  }

  @override
  void didUpdateWidget(covariant CompositionSettingsForm oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (oldWidget.initialProjectName != widget.initialProjectName &&
        !widget.showProjectName) {
      _projectNameController.text = widget.initialProjectName;
    }
    if (oldWidget.initialSettings != widget.initialSettings) {
      _writeSettings(widget.initialSettings);
      _draftError = null;
    }
  }

  @override
  void dispose() {
    _projectNameController.dispose();
    _widthController.dispose();
    _heightController.dispose();
    _fpsController.dispose();
    _fpsNumeratorController.dispose();
    _fpsDenominatorController.dispose();
    _durationController.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final errorMessage = _draftError ?? widget.errorMessage;

    return Column(
      key: const ValueKey('project-settings-form'),
      mainAxisSize: MainAxisSize.min,
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        if (widget.showPresets)
          Padding(
            padding: const EdgeInsets.fromLTRB(16, 14, 16, 0),
            child: _PresetSelect(
              selectedPresetId: _selectedPresetId,
              onChanged: _applyPreset,
            ),
          ),
        Padding(
          padding: const EdgeInsets.fromLTRB(16, 14, 16, 0),
          child: Row(
            children: [
              _CompositionTabButton(
                label: 'Basic',
                selected: !_advancedSelected,
                onPressed: () => setState(() => _advancedSelected = false),
              ),
              _CompositionTabButton(
                label: 'Advanced',
                selected: _advancedSelected,
                onPressed: () => setState(() => _advancedSelected = true),
              ),
            ],
          ),
        ),
        Divider(color: colors.border, height: 1),
        Padding(
          padding: const EdgeInsets.fromLTRB(16, 14, 16, 12),
          child: _advancedSelected
              ? _AdvancedCompositionSettingsTab(
                  fpsNumeratorController: _fpsNumeratorController,
                  fpsDenominatorController: _fpsDenominatorController,
                  onEdited: _syncFpsFromAdvanced,
                )
              : _BasicCompositionSettingsTab(
                  projectNameController: _projectNameController,
                  widthController: _widthController,
                  heightController: _heightController,
                  fpsController: _fpsController,
                  durationController: _durationController,
                  backgroundColor: _backgroundColor,
                  showProjectName: widget.showProjectName,
                  onProjectNameEdited: _clearDraftError,
                  onEdited: _markCustom,
                  onFpsEdited: _syncFpsFromBasic,
                  onFpsSelected: _setQuickFps,
                  onBackgroundChanging: _setBackgroundColor,
                  onBackgroundChanged: _setBackgroundColor,
                  popoverRegionGroupId: widget.popoverRegionGroupId,
                ),
        ),
        if (errorMessage != null)
          Padding(
            padding: const EdgeInsets.fromLTRB(16, 0, 16, 12),
            child: DecoratedBox(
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
          ),
        DecoratedBox(
          decoration: BoxDecoration(
            border: Border(top: BorderSide(color: colors.border)),
          ),
          child: Padding(
            padding: const EdgeInsets.fromLTRB(16, 12, 16, 12),
            child: _CompositionActions(
              submitLabel: widget.submitLabel,
              cancelLabel: widget.cancelLabel,
              enabled: widget.enabled,
              busy: widget.busy,
              onSubmit: _submit,
              onCancel: widget.onCancel,
            ),
          ),
        ),
      ],
    );
  }

  void _writeSettings(EngineCompositionSettings settings) {
    _widthController.text = settings.width.toString();
    _heightController.text = settings.height.toString();
    _writeFpsControllers(settings.fpsNumerator, settings.fpsDenominator);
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
      _writeFpsControllers(settings.fpsNumerator, settings.fpsDenominator);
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

  void _clearDraftError() {
    if (_draftError == null) {
      return;
    }
    setState(() => _draftError = null);
  }

  void _setBackgroundColor(ColorDerivative color) {
    if (!mounted) {
      return;
    }
    setState(() {
      _backgroundColor = color;
      _selectedPresetId = _customPresetId;
    });
  }

  void _setQuickFps(int fps) {
    setState(() {
      _writeFpsControllers(fps, 1);
      _selectedPresetId = _customPresetId;
      _draftError = null;
    });
  }

  void _syncFpsFromBasic(String value) {
    if (_syncingFpsControllers) {
      return;
    }
    final parsed = _parseFpsValue(value);
    setState(() {
      if (parsed != null) {
        _writeAdvancedFpsControllers(parsed.numerator, parsed.denominator);
      }
      _selectedPresetId = _customPresetId;
      _draftError = null;
    });
  }

  void _syncFpsFromAdvanced() {
    if (_syncingFpsControllers) {
      return;
    }
    final numerator = _readPositiveInt(_fpsNumeratorController.text);
    final denominator = _readPositiveInt(_fpsDenominatorController.text);
    setState(() {
      if (numerator != null && denominator != null) {
        _writeBasicFpsController(numerator, denominator);
      }
      _selectedPresetId = _customPresetId;
      _draftError = null;
    });
  }

  void _writeFpsControllers(int numerator, int denominator) {
    _syncingFpsControllers = true;
    _fpsNumeratorController.text = numerator.toString();
    _fpsDenominatorController.text = denominator.toString();
    _fpsController.text = _formatFpsValue(numerator, denominator);
    _syncingFpsControllers = false;
  }

  void _writeAdvancedFpsControllers(int numerator, int denominator) {
    _syncingFpsControllers = true;
    _fpsNumeratorController.text = numerator.toString();
    _fpsDenominatorController.text = denominator.toString();
    _syncingFpsControllers = false;
  }

  void _writeBasicFpsController(int numerator, int denominator) {
    _syncingFpsControllers = true;
    _fpsController.text = _formatFpsValue(numerator, denominator);
    _syncingFpsControllers = false;
  }

  Future<void> _submit() async {
    final settings = _readDraftSettings(showError: true);
    if (settings == null) {
      return;
    }
    await widget.onSubmit(settings, _projectNameController.text.trim());
  }

  EngineCompositionSettings? _readDraftSettings({required bool showError}) {
    final width = _readPositiveInt(_widthController.text);
    final height = _readPositiveInt(_heightController.text);
    final basicFps = _parseFpsValue(_fpsController.text);
    final fpsNumerator = _readPositiveInt(_fpsNumeratorController.text);
    final fpsDenominator = _readPositiveInt(_fpsDenominatorController.text);
    if (width == null ||
        height == null ||
        basicFps == null ||
        fpsNumerator == null ||
        fpsDenominator == null) {
      if (showError) {
        setState(() {
          _draftError = 'Use positive numbers for format settings.';
        });
      }
      return null;
    }
    final fps = _roundedFps(fpsNumerator, fpsDenominator);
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
    return EngineCompositionSettings(
      width: width,
      height: height,
      fpsNumerator: fpsNumerator,
      fpsDenominator: fpsDenominator,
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
    return _CompositionFieldRow(
      label: 'Preset',
      child: Select<String>(
        filled: true,
        value: selectedPresetId,
        itemBuilder: (context, value) => Text(_presetLabel(value)).xSmall,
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

class _CompositionFieldRow extends StatelessWidget {
  const _CompositionFieldRow({
    required this.label,
    required this.child,
    super.key,
  });

  final String label;
  final Widget child;

  @override
  Widget build(BuildContext context) {
    return Row(
      crossAxisAlignment: CrossAxisAlignment.center,
      children: [
        SizedBox(
          width: 120,
          child: Text(
            label,
            style: TextStyle(
              color: ColorScheme.of(context).mutedForeground,
              fontSize: 12,
            ),
          ),
        ),
        Expanded(child: child),
      ],
    );
  }
}

class _CompositionTextInput extends StatelessWidget {
  const _CompositionTextInput({
    required this.controller,
    required this.onEdited,
    this.onTextChanged,
    this.suffix,
    this.inputFormatters,
    this.keyboardType = TextInputType.text,
    this.monospace = false,
    this.draggable = false,
  });

  final TextEditingController controller;
  final VoidCallback onEdited;
  final ValueChanged<String>? onTextChanged;
  final String? suffix;
  final List<TextInputFormatter>? inputFormatters;
  final TextInputType keyboardType;
  final bool monospace;
  final bool draggable;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final suffix = this.suffix;
    final textStyle = TextStyle(
      color: colors.foreground,
      fontSize: 12,
      fontFamily: monospace ? 'monospace' : null,
    );
    final padding = EdgeInsets.fromLTRB(8, 5, suffix == null ? 8 : 34, 5);
    final border = Border.all(color: colors.editorControlBorder);
    final borderRadius = BorderRadius.circular(AppDims.radiusSm);
    final field = draggable
        ? DragInputField(
            controller: controller,
            onChanged: _handleChanged,
            min: 1,
            step: 1,
            wholeNumbers: true,
            filled: true,
            border: border,
            borderRadius: borderRadius,
            padding: padding,
            inputFormatters: inputFormatters,
            keyboardType: keyboardType,
            style: textStyle,
          )
        : TextField(
            controller: controller,
            filled: true,
            border: border,
            borderRadius: borderRadius,
            padding: padding,
            inputFormatters: inputFormatters,
            keyboardType: keyboardType,
            style: textStyle,
            onChanged: _handleChanged,
          );
    return SizedBox(
      height: 28,
      child: Stack(
        alignment: Alignment.centerRight,
        children: [
          field,
          if (suffix != null)
            Positioned(
              right: 8,
              child: IgnorePointer(
                child: Text(
                  suffix,
                  style: TextStyle(
                    color: colors.mutedForeground.withValues(alpha: 0.68),
                    fontSize: 11,
                  ),
                ),
              ),
            ),
        ],
      ),
    );
  }

  void _handleChanged(String value) {
    onEdited();
    onTextChanged?.call(value);
  }
}

class _CompositionTabButton extends StatelessWidget {
  const _CompositionTabButton({
    required this.label,
    required this.selected,
    required this.onPressed,
  });

  final String label;
  final bool selected;
  final VoidCallback onPressed;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return GestureDetector(
      behavior: HitTestBehavior.opaque,
      onTap: onPressed,
      child: Container(
        padding: const EdgeInsets.fromLTRB(12, 8, 12, 6),
        decoration: BoxDecoration(
          border: Border(
            bottom: BorderSide(
              color: selected ? colors.primary : Colors.transparent,
              width: 2,
            ),
          ),
        ),
        child: Text(
          label,
          style: TextStyle(
            color: selected ? colors.foreground : colors.mutedForeground,
            fontSize: 12,
            fontWeight: selected ? FontWeight.w600 : FontWeight.w400,
          ),
        ),
      ),
    );
  }
}

class _BasicCompositionSettingsTab extends StatelessWidget {
  const _BasicCompositionSettingsTab({
    required this.projectNameController,
    required this.widthController,
    required this.heightController,
    required this.fpsController,
    required this.durationController,
    required this.backgroundColor,
    required this.showProjectName,
    required this.onProjectNameEdited,
    required this.onEdited,
    required this.onFpsEdited,
    required this.onFpsSelected,
    required this.onBackgroundChanging,
    required this.onBackgroundChanged,
    required this.popoverRegionGroupId,
  });

  final TextEditingController projectNameController;
  final TextEditingController widthController;
  final TextEditingController heightController;
  final TextEditingController fpsController;
  final TextEditingController durationController;
  final ColorDerivative backgroundColor;
  final bool showProjectName;
  final VoidCallback onProjectNameEdited;
  final VoidCallback onEdited;
  final ValueChanged<String> onFpsEdited;
  final ValueChanged<int> onFpsSelected;
  final ValueChanged<ColorDerivative> onBackgroundChanging;
  final ValueChanged<ColorDerivative> onBackgroundChanged;
  final Object? popoverRegionGroupId;

  @override
  Widget build(BuildContext context) {
    final parsedFps = _parseFpsValue(fpsController.text.trim());
    final quickFps = parsedFps != null && parsedFps.denominator == 1
        ? parsedFps.numerator
        : null;
    return Column(
      key: const ValueKey('project-basic-settings-tab'),
      crossAxisAlignment: CrossAxisAlignment.start,
      spacing: 9,
      children: [
        if (showProjectName)
          _CompositionFieldRow(
            key: const ValueKey('project-name-field'),
            label: 'Name',
            child: _CompositionTextInput(
              controller: projectNameController,
              onEdited: onProjectNameEdited,
            ),
          ),
        _CompositionFieldRow(
          key: const ValueKey('project-width-field'),
          label: 'Width',
          child: _CompositionTextInput(
            controller: widthController,
            suffix: 'px',
            keyboardType: TextInputType.number,
            inputFormatters: [FilteringTextInputFormatter.digitsOnly],
            onEdited: onEdited,
            draggable: true,
          ),
        ),
        _CompositionFieldRow(
          key: const ValueKey('project-height-field'),
          label: 'Height',
          child: _CompositionTextInput(
            controller: heightController,
            suffix: 'px',
            keyboardType: TextInputType.number,
            inputFormatters: [FilteringTextInputFormatter.digitsOnly],
            onEdited: onEdited,
            draggable: true,
          ),
        ),
        _CompositionFieldRow(
          key: const ValueKey('project-fps-field'),
          label: 'Frame Rate',
          child: Row(
            spacing: 6,
            children: [
              Expanded(
                child: _CompositionTextInput(
                  controller: fpsController,
                  suffix: 'fps',
                  keyboardType: const TextInputType.numberWithOptions(
                    decimal: true,
                  ),
                  inputFormatters: [
                    FilteringTextInputFormatter.allow(RegExp(r'[0-9.]')),
                  ],
                  onEdited: onEdited,
                  onTextChanged: onFpsEdited,
                  draggable: true,
                ),
              ),
              _ProjectQuickFpsButtons(
                currentFps: quickFps,
                onSelected: onFpsSelected,
              ),
            ],
          ),
        ),
        _CompositionFieldRow(
          key: const ValueKey('project-duration-field'),
          label: 'Duration',
          child: Row(
            spacing: 8,
            children: [
              Expanded(
                child: _CompositionTextInput(
                  controller: durationController,
                  monospace: true,
                  keyboardType: TextInputType.datetime,
                  inputFormatters: [
                    FilteringTextInputFormatter.allow(RegExp(r'[0-9:]')),
                  ],
                  onEdited: onEdited,
                ),
              ),
              Text(
                'H:MM:SS:FF',
                style: TextStyle(
                  color: ColorScheme.of(
                    context,
                  ).mutedForeground.withValues(alpha: 0.58),
                  fontSize: 10,
                  fontFamily: 'monospace',
                ),
              ),
            ],
          ),
        ),
        _CompositionFieldRow(
          label: 'Background Color',
          child: _CompositionBackgroundPicker(
            color: backgroundColor,
            onChanging: onBackgroundChanging,
            onChanged: onBackgroundChanged,
            regionGroupId: popoverRegionGroupId,
          ),
        ),
      ],
    );
  }
}

class _ProjectQuickFpsButtons extends StatelessWidget {
  const _ProjectQuickFpsButtons({
    required this.currentFps,
    required this.onSelected,
  });

  final int? currentFps;
  final ValueChanged<int> onSelected;

  @override
  Widget build(BuildContext context) {
    return Row(
      mainAxisSize: MainAxisSize.min,
      spacing: 4,
      children: [
        for (final fps in _quickFpsValues)
          _QuickFpsButton(
            fps: fps,
            selected: currentFps == fps,
            onPressed: () => onSelected(fps),
          ),
      ],
    );
  }
}

class _QuickFpsButton extends StatelessWidget {
  const _QuickFpsButton({
    required this.fps,
    required this.selected,
    required this.onPressed,
  });

  final int fps;
  final bool selected;
  final VoidCallback onPressed;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return GestureDetector(
      behavior: HitTestBehavior.opaque,
      onTap: onPressed,
      child: Container(
        height: 24,
        alignment: Alignment.center,
        padding: const EdgeInsets.symmetric(horizontal: 8),
        decoration: BoxDecoration(
          color: selected
              ? colors.primary.withValues(alpha: 0.24)
              : colors.editorControlSurface,
          border: Border.all(
            color: selected
                ? colors.primary.withValues(alpha: 0.72)
                : colors.editorControlBorder,
          ),
          borderRadius: BorderRadius.circular(AppDims.radiusSm),
        ),
        child: Text(
          fps.toString(),
          style: TextStyle(
            color: selected ? colors.primary : colors.mutedForeground,
            fontSize: 11,
            fontWeight: FontWeight.w600,
            height: 1,
          ),
        ),
      ),
    );
  }
}

class _AdvancedCompositionSettingsTab extends StatelessWidget {
  const _AdvancedCompositionSettingsTab({
    required this.fpsNumeratorController,
    required this.fpsDenominatorController,
    required this.onEdited,
  });

  final TextEditingController fpsNumeratorController;
  final TextEditingController fpsDenominatorController;
  final VoidCallback onEdited;

  @override
  Widget build(BuildContext context) {
    return Column(
      key: const ValueKey('project-advanced-settings-tab'),
      crossAxisAlignment: CrossAxisAlignment.start,
      spacing: 9,
      children: [
        _CompositionFieldRow(
          key: const ValueKey('project-fps-numerator-field'),
          label: 'FPS Numerator',
          child: _CompositionTextInput(
            controller: fpsNumeratorController,
            keyboardType: TextInputType.number,
            inputFormatters: [FilteringTextInputFormatter.digitsOnly],
            onEdited: onEdited,
            draggable: true,
          ),
        ),
        _CompositionFieldRow(
          key: const ValueKey('project-fps-denominator-field'),
          label: 'FPS Denominator',
          child: _CompositionTextInput(
            controller: fpsDenominatorController,
            keyboardType: TextInputType.number,
            inputFormatters: [FilteringTextInputFormatter.digitsOnly],
            onEdited: onEdited,
            draggable: true,
          ),
        ),
      ],
    );
  }
}

class _CompositionActions extends StatelessWidget {
  const _CompositionActions({
    required this.submitLabel,
    required this.cancelLabel,
    required this.enabled,
    required this.busy,
    required this.onSubmit,
    required this.onCancel,
  });

  final String submitLabel;
  final String cancelLabel;
  final bool enabled;
  final bool busy;
  final VoidCallback onSubmit;
  final VoidCallback onCancel;

  @override
  Widget build(BuildContext context) {
    return Row(
      spacing: 8,
      children: [
        Button.primary(
          key: const ValueKey('project-settings-submit'),
          enabled: enabled && !busy,
          onPressed: onSubmit,
          child: Text(submitLabel).xSmall,
        ),
        Button.outline(
          key: const ValueKey('project-settings-cancel'),
          enabled: !busy,
          onPressed: onCancel,
          child: Text(cancelLabel).xSmall,
        ),
      ],
    );
  }
}

class _CompositionBackgroundPicker extends StatefulWidget {
  const _CompositionBackgroundPicker({
    required this.color,
    required this.onChanging,
    required this.onChanged,
    this.regionGroupId,
  });

  final ColorDerivative color;
  final ValueChanged<ColorDerivative> onChanging;
  final ValueChanged<ColorDerivative> onChanged;
  final Object? regionGroupId;

  @override
  State<_CompositionBackgroundPicker> createState() =>
      _CompositionBackgroundPickerState();
}

class _CompositionBackgroundPickerState
    extends State<_CompositionBackgroundPicker> {
  final Object _pickerRegionGroupId = Object();

  final GlobalKey<OverlayHandlerStateMixin> _pickerOverlayKey =
      GlobalKey<OverlayHandlerStateMixin>(
        debugLabel: 'project-background-picker',
      );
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
      builder: (context) {
        final parentRegionGroupId = widget.regionGroupId;
        final panel = Consumer(
          builder: (context, ref, _) => ColorPickerPanel(
            value: widget.color,
            pickColor: () async {
              final picked = await ref
                  .read(globalColorPickerClientProvider)
                  .pickGlobalColor();
              return picked?.toColorDerivative().toColor();
            },
            onPicked: (color) => unawaited(
              ref
                  .read(editorColorCoordinatorProvider)
                  .commitGlobalPickedPrimaryColor(color.toEditorColor()),
            ),
            onChanging: widget.onChanging,
            onChanged: widget.onChanged,
          ),
        );
        if (parentRegionGroupId == null) {
          return panel;
        }
        return TapRegion(groupId: parentRegionGroupId, child: panel);
      },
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

  @override
  Widget build(BuildContext context) {
    final preview = TapRegion(
      groupId: _pickerRegionGroupId,
      child: _ColorPreview(color: widget.color, onTap: _openColorPicker),
    );
    final parentRegionGroupId = widget.regionGroupId;
    if (parentRegionGroupId == null) {
      return preview;
    }
    return TapRegion(groupId: parentRegionGroupId, child: preview);
  }
}

class _ColorPreview extends StatelessWidget {
  const _ColorPreview({required this.color, required this.onTap});

  final ColorDerivative color;
  final void Function(BuildContext context) onTap;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);

    return Row(
      key: const ValueKey('project-background-color-control'),
      mainAxisSize: MainAxisSize.min,
      spacing: 7,
      children: [
        AppTooltip(
          message: 'Background color',
          child: GestureDetector(
            onTap: () => onTap(context),
            child: Container(
              key: const ValueKey('project-background-color-swatch'),
              width: 64,
              height: 22,
              decoration: BoxDecoration(
                border: Border.all(color: colors.editorControlBorderStrong),
                borderRadius: BorderRadius.circular(AppDims.radiusSm),
              ),
              clipBehavior: Clip.antiAlias,
              child: Stack(
                fit: StackFit.expand,
                children: [
                  const CustomPaint(painter: _TransparencyGridPainter()),
                  ColoredBox(color: color.toColor()),
                ],
              ),
            ),
          ),
        ),
        DecoratedBox(
          decoration: BoxDecoration(
            color: colors.background,
            shape: BoxShape.rectangle,
            borderRadius: BorderRadius.circular(AppDims.radiusSm),
          ),
          child: SizedBox(
            width: 22,
            height: 22,
            child: Button(
              onPressed: () => onTap(context),
              style: ButtonStyle(
                variance: ButtonVariance.ghost.copyWith(
                  padding: (context, states, padding) => EdgeInsets.zero,
                ),
                density: ButtonDensity.icon,
              ),
              child: Center(
                child: SvgPicture.asset(
                  CustomIcon.colorPicker,
                  width: 18,
                  height: 18,
                  fit: BoxFit.contain,
                  colorFilter: ui.ColorFilter.mode(
                    colors.mutedForeground,
                    ui.BlendMode.srcIn,
                  ),
                ),
              ),
            ),
          ),
        ),
      ],
    );
  }
}

class _TransparencyGridPainter extends CustomPainter {
  const _TransparencyGridPainter();

  static const double _cellSize = 5;

  @override
  void paint(ui.Canvas canvas, ui.Size size) {
    final light = ui.Paint()..color = const ui.Color(0xffd8dbe4);
    final dark = ui.Paint()..color = const ui.Color(0xff7b8190);

    canvas.drawRect(ui.Offset.zero & size, light);
    for (double y = 0; y < size.height; y += _cellSize) {
      for (double x = 0; x < size.width; x += _cellSize) {
        final xi = (x / _cellSize).floor();
        final yi = (y / _cellSize).floor();
        if ((xi + yi).isEven) {
          canvas.drawRect(ui.Rect.fromLTWH(x, y, _cellSize, _cellSize), dark);
        }
      }
    }
  }

  @override
  bool shouldRepaint(covariant _TransparencyGridPainter oldDelegate) => false;
}

int? _readPositiveInt(String raw) {
  final value = int.tryParse(raw.trim());
  if (value == null || value <= 0) {
    return null;
  }
  return value;
}

({int numerator, int denominator})? _parseFpsValue(String raw) {
  final text = raw.trim();
  if (text.isEmpty) {
    return null;
  }
  if (!text.contains('.')) {
    final value = _readPositiveInt(text);
    return value == null ? null : (numerator: value, denominator: 1);
  }

  final parts = text.split('.');
  if (parts.length != 2 || parts[0].isEmpty || parts[1].isEmpty) {
    return null;
  }
  final whole = int.tryParse(parts[0]);
  final fraction = int.tryParse(parts[1]);
  if (whole == null || fraction == null || whole < 0 || fraction < 0) {
    return null;
  }
  final scale = _pow10(parts[1].length);
  final numerator = whole * scale + fraction;
  if (numerator <= 0) {
    return null;
  }
  final divisor = _gcd(numerator, scale);
  return (numerator: numerator ~/ divisor, denominator: scale ~/ divisor);
}

String _formatFpsValue(int numerator, int denominator) {
  if (denominator <= 0) {
    return numerator.toString();
  }
  if (numerator % denominator == 0) {
    return (numerator ~/ denominator).toString();
  }
  final value = numerator / denominator;
  var text = value.toStringAsFixed(3);
  while (text.contains('.') && text.endsWith('0')) {
    text = text.substring(0, text.length - 1);
  }
  if (text.endsWith('.')) {
    text = text.substring(0, text.length - 1);
  }
  return text;
}

int _roundedFps(int numerator, int denominator) {
  if (denominator <= 0) {
    return 1;
  }
  return (numerator / denominator).round().clamp(1, 999);
}

int _pow10(int exponent) {
  var value = 1;
  for (var i = 0; i < exponent; i += 1) {
    value *= 10;
  }
  return value;
}

int _gcd(int a, int b) {
  var x = a.abs();
  var y = b.abs();
  while (y != 0) {
    final remainder = x % y;
    x = y;
    y = remainder;
  }
  return x == 0 ? 1 : x;
}

EngineCompositionSettings? _settingsForPreset(String presetId) {
  for (final preset in _compositionPresets) {
    if (preset.id == presetId) {
      return preset.settings;
    }
  }
  return null;
}

String? _presetForSettings(EngineCompositionSettings settings) {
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

String _formatDurationTimecode(EngineCompositionSettings settings) {
  final fps = _roundedFps(settings.fpsNumerator, settings.fpsDenominator);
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

ColorDerivative _colorFromSettings(EngineCompositionSettings settings) {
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
