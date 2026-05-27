import 'dart:async';

import 'package:animation_app/features/editor_shell/application/editor_color_coordinator.dart';
import 'package:animation_app/features/editor_shell/application/global_color_picker_client.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/toolbar/presentation/editor_color_adapter.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/color_picker/color_picker_panel.dart';
import 'package:animation_app/shared/ui/floating_editor_window.dart';
import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart' as widgets;
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

const double _colorModeSelectWidth = 140;

class TimelineOnionSkinSettingsWindowHost extends ConsumerWidget {
  const TimelineOnionSkinSettingsWindowHost({super.key});

  @override
  widgets.Widget build(widgets.BuildContext context, WidgetRef ref) {
    final window = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => (
          open: state.onionSettingsOpen,
          requestId: state.onionSettingsRequestId,
        ),
      ),
    );
    if (!window.open) {
      return const widgets.SizedBox.shrink();
    }

    return widgets.Positioned.fill(
      child: FloatingEditorWindow(
        key: widgets.ValueKey('timeline-onion-window-${window.requestId}'),
        title: 'Onion skin settings',
        preferredSize: const widgets.Size(402, 0),
        minSize: const widgets.Size(360, 0),
        margin: widgets.EdgeInsets.zero,
        shrinkWrapHeight: true,
        surfaceKey: const widgets.ValueKey('timeline-onion-window-surface'),
        titleBarKey: const widgets.ValueKey('timeline-onion-window-titlebar'),
        onClose: () {
          ref
              .read(timelinePanelControllerProvider.notifier)
              .closeOnionSkinSettingsWindow();
        },
        child: const _OnionSkinSettingsForm(),
      ),
    );
  }
}

class _OnionSkinSettingsForm extends ConsumerStatefulWidget {
  const _OnionSkinSettingsForm();

  @override
  ConsumerState<_OnionSkinSettingsForm> createState() =>
      _OnionSkinSettingsFormState();
}

class _OnionSkinSettingsFormState
    extends ConsumerState<_OnionSkinSettingsForm> {
  late final widgets.TextEditingController _previousController;
  late final widgets.TextEditingController _nextController;
  late final widgets.TextEditingController _startController;
  late final widgets.TextEditingController _stepController;
  late EngineOnionSkinColorMode _colorMode;
  late bool _opacityLevelsEnabled;
  late List<double> _previousTintRgba;
  late List<double> _nextTintRgba;
  bool _busy = false;
  String? _errorMessage;

  @override
  void initState() {
    super.initState();
    final settings = ref.read(timelinePanelControllerProvider).onionSkin;
    _previousController = widgets.TextEditingController(
      text: settings.previousCount.toString(),
    );
    _nextController = widgets.TextEditingController(
      text: settings.nextCount.toString(),
    );
    _startController = widgets.TextEditingController(
      text: _percentText(settings.opacityStart),
    );
    _stepController = widgets.TextEditingController(
      text: _percentText(settings.opacityStep),
    );
    _colorMode = settings.colorMode;
    _opacityLevelsEnabled = settings.opacityLevelsEnabled;
    _previousTintRgba = List<double>.of(settings.previousTintRgba);
    _nextTintRgba = List<double>.of(settings.nextTintRgba);
  }

  @override
  void dispose() {
    _previousController.dispose();
    _nextController.dispose();
    _startController.dispose();
    _stepController.dispose();
    super.dispose();
  }

  @override
  widgets.Widget build(widgets.BuildContext context) {
    final colors = ColorScheme.of(context);
    final swatchesEnabled = _colorMode != EngineOnionSkinColorMode.color;
    return widgets.Column(
      key: const widgets.ValueKey('timeline-onion-settings-dialog'),
      mainAxisSize: widgets.MainAxisSize.min,
      crossAxisAlignment: widgets.CrossAxisAlignment.stretch,
      children: [
        widgets.Padding(
          padding: const widgets.EdgeInsets.fromLTRB(16, 14, 16, 12),
          child: widgets.Column(
            crossAxisAlignment: widgets.CrossAxisAlignment.stretch,
            spacing: 14,
            children: [
              _GroupBox(
                title: 'Number of skins',
                child: widgets.Column(
                  spacing: 8,
                  children: [
                    _FieldRow(
                      label: 'Previous frame:',
                      trailing: 'cels',
                      child: _NumberField(
                        key: const widgets.ValueKey(
                          'timeline-onion-previous-count',
                        ),
                        controller: _previousController,
                        enabled: !_busy,
                      ),
                    ),
                    _FieldRow(
                      label: 'Next frame:',
                      trailing: 'cels',
                      child: _NumberField(
                        key: const widgets.ValueKey(
                          'timeline-onion-next-count',
                        ),
                        controller: _nextController,
                        enabled: !_busy,
                      ),
                    ),
                  ],
                ),
              ),
              _GroupBox(
                title: 'View Settings',
                child: widgets.Column(
                  spacing: 8,
                  children: [
                    _FieldRow(
                      label: 'Color mode:',
                      childWidth: _colorModeSelectWidth,
                      child: widgets.SizedBox(
                        height: 28,
                        child: Select<EngineOnionSkinColorMode>(
                          key: const widgets.ValueKey(
                            'timeline-onion-color-mode',
                          ),
                          value: _colorMode,
                          itemBuilder: (context, item) => widgets.Text(
                            _colorModeLabel(item),
                            softWrap: false,
                            overflow: widgets.TextOverflow.ellipsis,
                          ),
                          onChanged: _busy
                              ? null
                              : (next) {
                                  if (next == null) {
                                    return;
                                  }
                                  setState(() => _colorMode = next);
                                },
                          popup: SelectPopup(
                            items: SelectItemList(
                              children: [
                                for (final mode
                                    in EngineOnionSkinColorMode.values)
                                  SelectItemButton(
                                    value: mode,
                                    child: widgets.SizedBox(
                                      width: _colorModeSelectWidth - 28,
                                      child: widgets.Text(
                                        _colorModeLabel(mode),
                                        softWrap: false,
                                        overflow: widgets.TextOverflow.visible,
                                      ),
                                    ),
                                  ),
                              ],
                            ),
                          ).call,
                        ),
                      ),
                    ),
                    _FieldRow(
                      label: 'Previous frame(C):',
                      child: _ColorSwatchButton(
                        key: const widgets.ValueKey(
                          'timeline-onion-previous-color',
                        ),
                        rgba: _previousTintRgba,
                        enabled: swatchesEnabled && !_busy,
                        onChanged: (rgba) {
                          setState(() => _previousTintRgba = rgba);
                        },
                      ),
                    ),
                    _FieldRow(
                      label: 'Next frame(L):',
                      child: _ColorSwatchButton(
                        key: const widgets.ValueKey(
                          'timeline-onion-next-color',
                        ),
                        rgba: _nextTintRgba,
                        enabled: swatchesEnabled && !_busy,
                        onChanged: (rgba) {
                          setState(() => _nextTintRgba = rgba);
                        },
                      ),
                    ),
                    _CheckboxRow(
                      key: const widgets.ValueKey(
                        'timeline-onion-opacity-enabled',
                      ),
                      checked: _opacityLevelsEnabled,
                      label: 'Specify opacity level',
                      enabled: !_busy,
                      onChanged: (value) {
                        setState(() => _opacityLevelsEnabled = value);
                      },
                    ),
                    _FieldRow(
                      label: 'Start:',
                      trailing: '%',
                      child: _NumberField(
                        key: const widgets.ValueKey(
                          'timeline-onion-opacity-start',
                        ),
                        controller: _startController,
                        enabled: !_busy,
                      ),
                    ),
                    _FieldRow(
                      label: 'Step opacity:',
                      trailing: '%',
                      child: _NumberField(
                        key: const widgets.ValueKey(
                          'timeline-onion-opacity-step',
                        ),
                        controller: _stepController,
                        enabled: !_busy,
                      ),
                    ),
                  ],
                ),
              ),
              if (_errorMessage != null)
                widgets.Text(
                  _errorMessage!,
                  style: widgets.TextStyle(
                    color: colors.destructive,
                    fontSize: 11,
                  ),
                ),
            ],
          ),
        ),
        widgets.DecoratedBox(
          decoration: widgets.BoxDecoration(
            border: widgets.Border(
              top: widgets.BorderSide(color: colors.border),
            ),
          ),
          child: widgets.Padding(
            padding: const widgets.EdgeInsets.fromLTRB(16, 12, 16, 12),
            child: widgets.Row(
              spacing: 8,
              children: [
                Button.primary(
                  key: const widgets.ValueKey('timeline-onion-submit'),
                  enabled: !_busy,
                  onPressed: _submit,
                  child: const widgets.Text('OK').xSmall,
                ),
                Button.outline(
                  key: const widgets.ValueKey('timeline-onion-cancel'),
                  enabled: !_busy,
                  onPressed: () {
                    ref
                        .read(timelinePanelControllerProvider.notifier)
                        .closeOnionSkinSettingsWindow();
                  },
                  child: const widgets.Text('Cancel').xSmall,
                ),
              ],
            ),
          ),
        ),
      ],
    );
  }

  Future<void> _submit() async {
    final previous = _parseInt(_previousController.text, min: 0, max: 8);
    final next = _parseInt(_nextController.text, min: 0, max: 8);
    final start = _parsePercent(_startController.text);
    final step = _parsePercent(_stepController.text);
    if (previous == null || next == null || start == null || step == null) {
      setState(() => _errorMessage = 'Enter valid numeric settings.');
      return;
    }

    setState(() {
      _busy = true;
      _errorMessage = null;
    });
    final current = ref.read(timelinePanelControllerProvider).onionSkin;
    await ref
        .read(timelinePanelControllerProvider.notifier)
        .applyOnionSkinSettings(
          EngineOnionSkinSettingsSnapshot(
            enabled: current.enabled,
            previousCount: previous,
            nextCount: next,
            colorMode: _colorMode,
            opacityLevelsEnabled: _opacityLevelsEnabled,
            opacityStart: start,
            opacityStep: step,
            previousTintRgba: List<double>.unmodifiable(_previousTintRgba),
            nextTintRgba: List<double>.unmodifiable(_nextTintRgba),
            sampling: current.sampling,
          ),
        );
    if (!mounted) {
      return;
    }
    final error = ref.read(timelinePanelControllerProvider).errorMessage;
    if (error == null) {
      ref
          .read(timelinePanelControllerProvider.notifier)
          .closeOnionSkinSettingsWindow();
      return;
    }
    setState(() {
      _busy = false;
      _errorMessage = error;
    });
  }
}

class _GroupBox extends widgets.StatelessWidget {
  const _GroupBox({required this.title, required this.child});

  final String title;
  final widgets.Widget child;

  @override
  widgets.Widget build(widgets.BuildContext context) {
    final colors = ColorScheme.of(context);
    return widgets.DecoratedBox(
      decoration: widgets.BoxDecoration(
        border: widgets.Border.all(color: colors.editorControlBorder),
      ),
      child: widgets.Stack(
        clipBehavior: widgets.Clip.none,
        children: [
          widgets.Positioned(
            left: 8,
            top: -7,
            child: widgets.DecoratedBox(
              decoration: widgets.BoxDecoration(color: colors.panel),
              child: widgets.Padding(
                padding: const widgets.EdgeInsets.symmetric(horizontal: 3),
                child: widgets.Text(
                  title,
                  style: widgets.TextStyle(
                    color: colors.mutedForeground,
                    fontSize: 11,
                  ),
                ),
              ),
            ),
          ),
          widgets.Padding(
            padding: const widgets.EdgeInsets.fromLTRB(10, 15, 10, 10),
            child: child,
          ),
        ],
      ),
    );
  }
}

class _FieldRow extends widgets.StatelessWidget {
  const _FieldRow({
    required this.label,
    required this.child,
    this.trailing,
    this.childWidth = 112,
  });

  final String label;
  final widgets.Widget child;
  final String? trailing;
  final double childWidth;

  @override
  widgets.Widget build(widgets.BuildContext context) {
    final colors = ColorScheme.of(context);
    return widgets.Row(
      mainAxisAlignment: widgets.MainAxisAlignment.end,
      children: [
        widgets.SizedBox(
          width: 120,
          child: widgets.Text(
            label,
            textAlign: widgets.TextAlign.right,
            style: widgets.TextStyle(
              color: colors.mutedForeground,
              fontSize: 11,
            ),
          ),
        ),
        const widgets.SizedBox(width: 8),
        widgets.SizedBox(width: childWidth, child: child),
        if (trailing != null) ...[
          const widgets.SizedBox(width: 8),
          widgets.SizedBox(
            width: 30,
            child: widgets.Text(
              trailing!,
              style: widgets.TextStyle(
                color: colors.mutedForeground,
                fontSize: 11,
              ),
            ),
          ),
        ],
      ],
    );
  }
}

class _NumberField extends widgets.StatelessWidget {
  const _NumberField({
    required this.controller,
    required this.enabled,
    super.key,
  });

  final widgets.TextEditingController controller;
  final bool enabled;

  @override
  widgets.Widget build(widgets.BuildContext context) {
    final colors = ColorScheme.of(context);
    return widgets.SizedBox(
      height: 26,
      child: TextField(
        controller: controller,
        enabled: enabled,
        filled: true,
        border: widgets.Border.all(color: colors.editorControlBorder),
        borderRadius: widgets.BorderRadius.circular(AppDims.radiusSm),
        padding: const widgets.EdgeInsets.symmetric(horizontal: 8, vertical: 4),
        style: widgets.TextStyle(color: colors.foreground, fontSize: 12),
        keyboardType: TextInputType.number,
        inputFormatters: [FilteringTextInputFormatter.digitsOnly],
      ),
    );
  }
}

class _CheckboxRow extends widgets.StatelessWidget {
  const _CheckboxRow({
    required this.checked,
    required this.label,
    required this.enabled,
    required this.onChanged,
    super.key,
  });

  final bool checked;
  final String label;
  final bool enabled;
  final widgets.ValueChanged<bool> onChanged;

  @override
  widgets.Widget build(widgets.BuildContext context) {
    final colors = ColorScheme.of(context);
    return widgets.GestureDetector(
      behavior: widgets.HitTestBehavior.opaque,
      onTap: enabled ? () => onChanged(!checked) : null,
      child: widgets.Row(
        children: [
          widgets.Container(
            width: 14,
            height: 14,
            decoration: widgets.BoxDecoration(
              color: checked
                  ? colors.primary.withValues(alpha: enabled ? 0.86 : 0.36)
                  : colors.editorControlSurface,
              border: widgets.Border.all(
                color: checked ? colors.primary : colors.editorControlBorder,
              ),
              borderRadius: widgets.BorderRadius.circular(2),
            ),
            child: checked
                ? widgets.Center(
                    child: widgets.Container(
                      width: 6,
                      height: 6,
                      color: colors.primaryForeground,
                    ),
                  )
                : null,
          ),
          const widgets.SizedBox(width: 8),
          widgets.Text(
            label,
            style: widgets.TextStyle(
              color: enabled
                  ? colors.foreground
                  : colors.mutedForeground.withValues(alpha: 0.62),
              fontSize: 12,
            ),
          ),
        ],
      ),
    );
  }
}

class _ColorSwatchButton extends widgets.StatelessWidget {
  const _ColorSwatchButton({
    required this.rgba,
    required this.enabled,
    required this.onChanged,
    super.key,
  });

  final List<double> rgba;
  final bool enabled;
  final widgets.ValueChanged<List<double>> onChanged;

  @override
  widgets.Widget build(widgets.BuildContext context) {
    final colors = ColorScheme.of(context);
    final color = _rgbaToColor(rgba);
    return widgets.GestureDetector(
      behavior: widgets.HitTestBehavior.opaque,
      onTap: enabled ? () => _openPicker(context) : null,
      child: widgets.Container(
        height: 24,
        decoration: widgets.BoxDecoration(
          color: enabled
              ? colors.editorControlSurfaceRaised
              : colors.editorControlSurface.withValues(alpha: 0.42),
          border: widgets.Border.all(color: colors.editorControlBorder),
          borderRadius: widgets.BorderRadius.circular(AppDims.radiusSm),
        ),
        padding: const widgets.EdgeInsets.all(3),
        child: widgets.DecoratedBox(
          decoration: widgets.BoxDecoration(
            color: color.withValues(alpha: enabled ? rgba[3] : 0.24),
            border: widgets.Border.all(
              color: colors.background.withValues(alpha: 0.65),
            ),
          ),
        ),
      ),
    );
  }

  void _openPicker(widgets.BuildContext context) {
    unawaited(
      showPopover<void>(
        context: context,
        alignment: Alignment.topLeft,
        anchorAlignment: Alignment.topRight,
        widthConstraint: PopoverConstraint.intrinsic,
        heightConstraint: PopoverConstraint.flexible,
        modal: false,
        regionGroupId: 'timeline-onion-color-picker',
        builder: (_) => Consumer(
          builder: (context, ref, child) => ColorPickerPanel(
            value: ColorDerivative.fromColor(_rgbaToColor(rgba)),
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
            onChanging: (_) {},
            onChanged: (color) => onChanged(_colorDerivativeToRgba(color)),
          ),
        ),
      ).future,
    );
  }
}

String _colorModeLabel(EngineOnionSkinColorMode mode) {
  return switch (mode) {
    EngineOnionSkinColorMode.color => 'Color',
    EngineOnionSkinColorMode.halfColor => 'Half color',
    EngineOnionSkinColorMode.monochrome => 'Monochrome',
  };
}

int? _parseInt(String text, {required int min, required int max}) {
  final parsed = int.tryParse(text);
  if (parsed == null) {
    return null;
  }
  return parsed.clamp(min, max).toInt();
}

double? _parsePercent(String text) {
  final parsed = int.tryParse(text);
  if (parsed == null) {
    return null;
  }
  return parsed.clamp(0, 100).toDouble() / 100.0;
}

String _percentText(double value) {
  return (value.clamp(0.0, 1.0) * 100).round().toString();
}

Color _rgbaToColor(List<double> rgba) {
  final safe = rgba.length == 4 ? rgba : const <double>[0, 0, 0, 1];
  return Color.fromRGBO(
    (safe[0].clamp(0.0, 1.0) * 255).round(),
    (safe[1].clamp(0.0, 1.0) * 255).round(),
    (safe[2].clamp(0.0, 1.0) * 255).round(),
    safe[3].clamp(0.0, 1.0).toDouble(),
  );
}

List<double> _colorDerivativeToRgba(ColorDerivative color) {
  return <double>[
    (color.red / 255.0).clamp(0.0, 1.0).toDouble(),
    (color.green / 255.0).clamp(0.0, 1.0).toDouble(),
    (color.blue / 255.0).clamp(0.0, 1.0).toDouble(),
    color.opacity.clamp(0.0, 1.0).toDouble(),
  ];
}
