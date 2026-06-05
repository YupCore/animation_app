import 'dart:async';

import 'package:animation_app/features/editor_shell/application/editor_color_coordinator.dart';
import 'package:animation_app/features/editor_shell/application/editor_preferences_controller.dart';
import 'package:animation_app/features/editor_shell/application/global_color_picker_client.dart';
import 'package:animation_app/features/editor_shell/domain/editor_preferences_models.dart';
import 'package:animation_app/features/editor_shell/presentation/docked_editor_theme.dart';
import 'package:animation_app/features/toolbar/presentation/editor_color_adapter.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/color_picker/color_picker_panel.dart';
import 'package:animation_app/shared/ui/floating_editor_window.dart';
import 'package:flutter/widgets.dart' as widgets;
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';
import 'package:tabbed_view/tabbed_view.dart' as tv;

class EditorPreferencesWindowHost extends ConsumerWidget {
  const EditorPreferencesWindowHost({super.key});

  @override
  widgets.Widget build(widgets.BuildContext context, WidgetRef ref) {
    final window = ref.watch(
      editorPreferencesControllerProvider.select(
        (asyncState) => asyncState.when(
          data: (state) => (
            open: state.preferencesWindowOpen,
            requestId: state.preferencesWindowRequestId,
          ),
          error: (_, _) => (open: false, requestId: 0),
          loading: () => (open: false, requestId: 0),
        ),
      ),
    );
    if (!window.open) {
      return const widgets.SizedBox.shrink();
    }
    return widgets.Positioned.fill(
      child: FloatingEditorWindow(
        key: widgets.ValueKey('editor-preferences-window-${window.requestId}'),
        title: 'Preferences',
        preferredSize: const widgets.Size(540, 0),
        minSize: const widgets.Size(440, 0),
        margin: widgets.EdgeInsets.zero,
        shrinkWrapHeight: true,
        surfaceKey: const widgets.ValueKey('editor-preferences-window-surface'),
        titleBarKey: const widgets.ValueKey(
          'editor-preferences-window-titlebar',
        ),
        onClose: () {
          ref
              .read(editorPreferencesControllerProvider.notifier)
              .closePreferencesWindow();
        },
        child: const _EditorPreferencesForm(),
      ),
    );
  }
}

class _EditorPreferencesForm extends ConsumerStatefulWidget {
  const _EditorPreferencesForm();

  @override
  ConsumerState<_EditorPreferencesForm> createState() =>
      _EditorPreferencesFormState();
}

class _EditorPreferencesFormState
    extends ConsumerState<_EditorPreferencesForm> {
  late List<EditorLabelPaletteEntry> _palette;
  late Map<String, int> _defaults;
  late List<widgets.TextEditingController> _nameControllers;
  late widgets.TextEditingController _historyLimitController;
  late tv.TabbedViewController _tabs;
  late bool _allowPreviewFrameDropping;

  @override
  void initState() {
    super.initState();
    _resetDraft(ref.read(editorPreferencesValueProvider));
  }

  @override
  void dispose() {
    for (final controller in _nameControllers) {
      controller.dispose();
    }
    _historyLimitController.dispose();
    _tabs.dispose();
    super.dispose();
  }

  @override
  widgets.Widget build(widgets.BuildContext context) {
    final state = ref
        .watch(editorPreferencesControllerProvider)
        .when(
          data: (state) => state,
          error: (_, _) => null,
          loading: () => null,
        );
    final busy = state?.busy ?? false;
    final colors = ColorScheme.of(context);
    return widgets.Column(
      key: const widgets.ValueKey('editor-preferences-dialog'),
      mainAxisSize: widgets.MainAxisSize.min,
      crossAxisAlignment: widgets.CrossAxisAlignment.stretch,
      children: [
        widgets.SizedBox(
          height: 430,
          child: tv.TabbedViewTheme(
            data: buildTabbedTheme(colors),
            child: tv.TabbedView(
              controller: _tabs,
              tabReorderEnabled: false,
              contentClip: true,
              viewBuilder: (_, tab) {
                return widgets.Padding(
                  padding: const widgets.EdgeInsets.fromLTRB(16, 14, 16, 12),
                  child: switch (tab.id) {
                    'general' => _buildGeneralTab(busy),
                    _ => _buildLabelsTab(busy, state?.errorMessage, colors),
                  },
                );
              },
            ),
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
                  key: const widgets.ValueKey('editor-preferences-ok'),
                  enabled: !busy,
                  onPressed: () => unawaited(_submit(closeWindow: true)),
                  child: const widgets.Text('OK').xSmall,
                ),
                Button.outline(
                  key: const widgets.ValueKey('editor-preferences-apply'),
                  enabled: !busy,
                  onPressed: () => unawaited(_submit(closeWindow: false)),
                  child: const widgets.Text('Apply').xSmall,
                ),
                Button.outline(
                  key: const widgets.ValueKey('editor-preferences-cancel'),
                  enabled: !busy,
                  onPressed: () {
                    ref
                        .read(editorPreferencesControllerProvider.notifier)
                        .closePreferencesWindow();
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

  void _resetDraft(EditorPreferences preferences) {
    _palette = [
      for (final entry in preferences.labelPalette)
        EditorLabelPaletteEntry(
          slot: entry.slot,
          name: entry.name,
          colorArgb: entry.colorArgb,
        ),
    ];
    _defaults = Map<String, int>.of(preferences.labelDefaults);
    _nameControllers = [
      for (final entry in _palette)
        widgets.TextEditingController(text: entry.name),
    ];
    _historyLimitController = widgets.TextEditingController(
      text: preferences.historyLimit.toString(),
    );
    _allowPreviewFrameDropping = preferences.allowPreviewFrameDropping;
    _tabs = tv.TabbedViewController([
      tv.TabData(
        id: 'general',
        text: 'General',
        closable: false,
        draggable: false,
      ),
      tv.TabData(
        id: 'labels',
        text: 'Labels',
        closable: false,
        draggable: false,
      ),
    ]);
  }

  widgets.Widget _buildGeneralTab(bool busy) {
    final colors = ColorScheme.of(context);
    return widgets.Column(
      crossAxisAlignment: widgets.CrossAxisAlignment.stretch,
      children: [
        _GroupBox(
          title: 'History',
          child: widgets.Row(
            children: [
              widgets.SizedBox(
                width: 126,
                child: widgets.Text(
                  'Undo steps:',
                  textAlign: widgets.TextAlign.right,
                  style: widgets.TextStyle(
                    color: colors.mutedForeground,
                    fontSize: 11,
                  ),
                ),
              ),
              const widgets.SizedBox(width: 8),
              widgets.SizedBox(
                width: 96,
                height: 26,
                child: TextField(
                  key: const widgets.ValueKey('history-undo-limit'),
                  controller: _historyLimitController,
                  enabled: !busy,
                  filled: true,
                  border: widgets.Border.all(color: colors.editorControlBorder),
                  borderRadius: widgets.BorderRadius.circular(AppDims.radiusSm),
                  padding: const widgets.EdgeInsets.fromLTRB(6, 2, 6, 3),
                  style: widgets.TextStyle(
                    color: colors.foreground,
                    fontSize: 12,
                  ),
                  maxLines: 1,
                  keyboardType: widgets.TextInputType.number,
                ),
              ),
            ],
          ),
        ),
      ],
    );
  }

  widgets.Widget _buildLabelsTab(
    bool busy,
    String? errorMessage,
    ColorScheme colors,
  ) {
    return widgets.SingleChildScrollView(
      child: widgets.Column(
        spacing: 14,
        crossAxisAlignment: widgets.CrossAxisAlignment.stretch,
        children: [
          _GroupBox(
            title: 'Label Defaults',
            child: widgets.Wrap(
              spacing: 20,
              runSpacing: 8,
              children: [
                for (final key in defaultEditorLabelDefaults.keys)
                  _DefaultPicker(
                    label: _defaultLabel(key),
                    value: _defaults[key] ?? EditorPreferences.noneLabelSlot,
                    palette: _palette,
                    enabled: !busy,
                    onChanged: (value) {
                      setState(() => _defaults[key] = value);
                    },
                  ),
              ],
            ),
          ),
          _GroupBox(
            title: 'Label Colors',
            child: widgets.Column(
              spacing: 8,
              children: [
                for (var index = 0; index < _palette.length ~/ 2; index += 1)
                  widgets.Row(
                    spacing: 28,
                    children: [
                      widgets.Expanded(
                        child: _PaletteEntryRow(
                          entry: _palette[index],
                          controller: _nameControllers[index],
                          enabled: !busy,
                          onNameChanged: (name) =>
                              _updatePaletteName(index, name),
                          onColorChanged: (colorArgb) =>
                              _updatePaletteColor(index, colorArgb),
                        ),
                      ),
                      widgets.Expanded(
                        child: _PaletteEntryRow(
                          entry: _palette[index + 8],
                          controller: _nameControllers[index + 8],
                          enabled: !busy,
                          onNameChanged: (name) =>
                              _updatePaletteName(index + 8, name),
                          onColorChanged: (colorArgb) =>
                              _updatePaletteColor(index + 8, colorArgb),
                        ),
                      ),
                    ],
                  ),
              ],
            ),
          ),
          if (errorMessage != null)
            widgets.Text(
              errorMessage,
              style: widgets.TextStyle(color: colors.destructive, fontSize: 11),
            ),
        ],
      ),
    );
  }

  void _updatePaletteName(int index, String name) {
    final trimmed = name.trim();
    setState(() {
      _palette[index] = _palette[index].copyWith(
        name: trimmed.isEmpty ? defaultEditorLabelPalette[index].name : trimmed,
      );
    });
  }

  void _updatePaletteColor(int index, int colorArgb) {
    setState(() {
      _palette[index] = _palette[index].copyWith(colorArgb: colorArgb);
    });
  }

  Future<void> _submit({required bool closeWindow}) async {
    for (var index = 0; index < _nameControllers.length; index += 1) {
      _updatePaletteName(index, _nameControllers[index].text);
    }
    final preferences = EditorPreferences(
      labelPalette: List.unmodifiable(_palette),
      labelDefaults: Map.unmodifiable(_defaults),
      historyLimit: _parseHistoryLimit(_historyLimitController.text),
      allowPreviewFrameDropping: _allowPreviewFrameDropping,
    );
    try {
      await ref
          .read(editorPreferencesControllerProvider.notifier)
          .savePreferences(preferences, closeWindow: closeWindow);
    } catch (_) {
      // Controller owns visible error state.
    }
  }
}

class _DefaultPicker extends widgets.StatelessWidget {
  const _DefaultPicker({
    required this.label,
    required this.value,
    required this.palette,
    required this.enabled,
    required this.onChanged,
  });

  final String label;
  final int value;
  final List<EditorLabelPaletteEntry> palette;
  final bool enabled;
  final widgets.ValueChanged<int> onChanged;

  @override
  widgets.Widget build(widgets.BuildContext context) {
    final colors = ColorScheme.of(context);
    final items = <int>[
      EditorPreferences.noneLabelSlot,
      for (final entry in palette) entry.slot,
    ];
    final selected = items.contains(value)
        ? value
        : EditorPreferences.noneLabelSlot;
    return widgets.SizedBox(
      width: 230,
      child: widgets.Row(
        children: [
          widgets.SizedBox(
            width: 88,
            child: widgets.Text(
              '$label:',
              textAlign: widgets.TextAlign.right,
              style: widgets.TextStyle(
                color: colors.mutedForeground,
                fontSize: 11,
              ),
            ),
          ),
          const widgets.SizedBox(width: 8),
          widgets.Expanded(
            child: widgets.SizedBox(
              height: 26,
              child: Select<int>(
                filled: true,
                value: selected,
                itemBuilder: (context, item) => widgets.Text(
                  _labelNameForSlot(palette, item),
                  overflow: widgets.TextOverflow.ellipsis,
                ),
                onChanged: enabled
                    ? (next) {
                        if (next != null) {
                          onChanged(next);
                        }
                      }
                    : null,
                popup: SelectPopup(
                  items: SelectItemList(
                    children: [
                      for (final item in items)
                        SelectItemButton(
                          value: item,
                          child: widgets.SizedBox(
                            width: 120,
                            child: widgets.Text(
                              _labelNameForSlot(palette, item),
                              overflow: widgets.TextOverflow.ellipsis,
                            ),
                          ),
                        ),
                    ],
                  ),
                ).call,
              ),
            ),
          ),
        ],
      ),
    );
  }
}

class _PaletteEntryRow extends widgets.StatelessWidget {
  const _PaletteEntryRow({
    required this.entry,
    required this.controller,
    required this.enabled,
    required this.onNameChanged,
    required this.onColorChanged,
  });

  final EditorLabelPaletteEntry entry;
  final widgets.TextEditingController controller;
  final bool enabled;
  final widgets.ValueChanged<String> onNameChanged;
  final widgets.ValueChanged<int> onColorChanged;

  @override
  widgets.Widget build(widgets.BuildContext context) {
    final colors = ColorScheme.of(context);
    return widgets.Row(
      spacing: 8,
      children: [
        widgets.Expanded(
          child: widgets.SizedBox(
            height: 26,
            child: TextField(
              key: widgets.ValueKey('label-name-${entry.slot}'),
              controller: controller,
              enabled: enabled,
              filled: true,
              border: widgets.Border.all(color: colors.editorControlBorder),
              borderRadius: widgets.BorderRadius.circular(AppDims.radiusSm),
              padding: const widgets.EdgeInsets.fromLTRB(6, 2, 6, 3),
              style: widgets.TextStyle(color: colors.foreground, fontSize: 12),
              maxLines: 1,
              onChanged: onNameChanged,
            ),
          ),
        ),
        _ColorSwatchButton(
          key: widgets.ValueKey('label-color-${entry.slot}'),
          colorArgb: entry.colorArgb,
          enabled: enabled,
          onChanged: onColorChanged,
        ),
      ],
    );
  }
}

class _ColorSwatchButton extends widgets.StatelessWidget {
  const _ColorSwatchButton({
    required this.colorArgb,
    required this.enabled,
    required this.onChanged,
    super.key,
  });

  final int colorArgb;
  final bool enabled;
  final widgets.ValueChanged<int> onChanged;

  @override
  widgets.Widget build(widgets.BuildContext context) {
    final colors = ColorScheme.of(context);
    final color = _colorFromArgb(colorArgb);
    return widgets.GestureDetector(
      behavior: widgets.HitTestBehavior.opaque,
      onTap: enabled ? () => _openPicker(context) : null,
      child: widgets.Container(
        width: 56,
        height: 24,
        decoration: widgets.BoxDecoration(
          color: colors.editorControlSurfaceRaised,
          border: widgets.Border.all(color: colors.editorControlBorder),
          borderRadius: widgets.BorderRadius.circular(AppDims.radiusSm),
        ),
        padding: const widgets.EdgeInsets.all(3),
        child: widgets.DecoratedBox(
          decoration: widgets.BoxDecoration(
            color: color,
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
        regionGroupId: 'editor-label-color-picker',
        builder: (_) => Consumer(
          builder: (context, ref, child) => ColorPickerPanel(
            value: ColorDerivative.fromColor(_colorFromArgb(colorArgb)),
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
            onChanged: (color) => onChanged(_argbFromDerivative(color)),
          ),
        ),
      ).future,
    );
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

String _defaultLabel(String key) {
  return switch (key) {
    'nullObject' => 'Null Object',
    _ => key[0].toUpperCase() + key.substring(1),
  };
}

String _labelNameForSlot(List<EditorLabelPaletteEntry> palette, int slot) {
  if (slot == EditorPreferences.noneLabelSlot) {
    return EditorPreferences.noneLabelName;
  }
  for (final entry in palette) {
    if (entry.slot == slot) {
      return entry.name;
    }
  }
  return 'Label $slot';
}

widgets.Color _colorFromArgb(int argb) {
  return widgets.Color(argb);
}

int _argbFromDerivative(ColorDerivative color) {
  final alpha = (color.opacity.clamp(0.0, 1.0) * 255).round();
  final red = color.red.clamp(0, 255).round();
  final green = color.green.clamp(0, 255).round();
  final blue = color.blue.clamp(0, 255).round();
  return (alpha << 24) | (red << 16) | (green << 8) | blue;
}

int _parseHistoryLimit(String value) {
  return (int.tryParse(value.trim()) ?? EditorPreferences.defaultHistoryLimit)
      .clamp(
        EditorPreferences.minHistoryLimit,
        EditorPreferences.maxHistoryLimit,
      )
      .toInt();
}
