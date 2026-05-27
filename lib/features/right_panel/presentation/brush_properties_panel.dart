import 'package:animation_app/features/right_panel/application/right_panel_brush_controller.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_layout.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_panel_sections_registry.dart';
import 'package:animation_app/shared/engine/brush_preset_names.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class BrushPropertiesPanel extends StatelessWidget {
  const BrushPropertiesPanel({super.key});

  @override
  Widget build(BuildContext context) {
    return CustomScrollView(
      key: const ValueKey('brush-properties-scroll-view'),
      slivers: [
        SliverPadding(
          padding: const EdgeInsets.all(AppDims.gapXl),
          sliver: SliverList(
            delegate: SliverChildListDelegate.fixed([
              const _PresetRow(),
              const SizedBox(height: AppDims.gapLg),
            ]),
          ),
        ),
        SliverPadding(
          padding: const EdgeInsets.symmetric(horizontal: AppDims.gapXl),
          sliver: SliverList(
            delegate: SliverChildBuilderDelegate((context, index) {
              final section = brushPanelSections[index];
              return Padding(
                padding: EdgeInsets.only(
                  bottom: index == brushPanelSections.length - 1
                      ? 0
                      : AppDims.gapLg,
                ),
                child: KeyedSubtree(
                  key: ValueKey('brush-panel-section-${section.id}'),
                  child: section.widget,
                ),
              );
            }, childCount: brushPanelSections.length),
          ),
        ),
        const _BrushSyncIndicator(),
      ],
    );
  }
}

class _PresetRow extends ConsumerWidget {
  const _PresetRow();

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final selectedPresetName = ref.watch(
      rightPanelBrushControllerProvider.select(
        (state) => state.selectedPresetName,
      ),
    );
    final presets = ref.watch(
      rightPanelBrushControllerProvider.select((state) => state.presetNames),
    );
    final settingsName = ref.watch(
      rightPanelBrushControllerProvider.select((state) => state.settings.name),
    );
    final busy = ref.watch(
      rightPanelBrushControllerProvider.select((state) => state.busy),
    );
    final selectedPreset = presets.contains(selectedPresetName)
        ? selectedPresetName
        : (presets.isEmpty ? null : presets.first);
    final controller = ref.read(rightPanelBrushControllerProvider.notifier);
    return Row(
      spacing: 8,
      children: [
        Expanded(
          child: BrushControlFrame(
            child: Select<String>(
              filled: true,
              value: selectedPreset,
              itemBuilder: (context, value) =>
                  Text(_presetLabel(value)).small.foreground,
              onChanged: (next) {
                if (next != null) controller.loadPreset(next);
              },
              placeholder: const Text('Select preset').small.muted,
              popup: SelectPopup(
                items: SelectItemList(
                  children: [
                    for (final preset in presets)
                      SelectItemButton(
                        value: preset,
                        child: Text(_presetLabel(preset)).small.foreground,
                      ),
                  ],
                ),
              ).call,
            ),
          ),
        ),
        IconButton.ghost(
          enabled: !busy,
          onPressed: controller.resetSelectedPreset,
          icon: const Icon(Icons.refresh),
        ),
        IconButton.ghost(
          enabled: !busy,
          onPressed: () async {
            final name = await _showPresetNameDialog(
              context,
              title: 'Save Brush Preset',
              initialName: selectedPreset ?? settingsName,
              actionLabel: 'Save',
            );
            if (name != null) {
              await controller.savePreset(name);
            }
          },
          icon: const Icon(Icons.add),
        ),
        IconButton.ghost(
          enabled: !busy && selectedPreset != null,
          onPressed: selectedPreset == null
              ? null
              : () async {
                  final name = await _showPresetNameDialog(
                    context,
                    title: 'Rename Brush Preset',
                    initialName: selectedPreset,
                    actionLabel: 'Rename',
                  );
                  if (name != null) {
                    await controller.renamePreset(selectedPreset, name);
                  }
                },
          icon: const Icon(Icons.edit),
        ),
        IconButton.ghost(
          enabled: !busy && selectedPreset != null,
          onPressed: selectedPreset == null
              ? null
              : () async {
                  final confirmed = await showDialog<bool>(
                    context: context,
                    builder: (context) => AlertDialog(
                      title: const Text('Delete Brush Preset'),
                      content: Text('Delete "$selectedPreset"?'),
                      actions: [
                        Button.outline(
                          onPressed: () => Navigator.pop(context, false),
                          child: const Text('Cancel').xSmall,
                        ),
                        Button.primary(
                          onPressed: () => Navigator.pop(context, true),
                          child: const Text('Delete').xSmall,
                        ),
                      ],
                    ),
                  );
                  if (confirmed == true) {
                    await controller.deletePreset(selectedPreset);
                  }
                },
          icon: const Icon(Icons.delete_outline),
        ),
      ],
    );
  }
}

Future<String?> _showPresetNameDialog(
  BuildContext context, {
  required String title,
  required String initialName,
  required String actionLabel,
}) {
  return showDialog<String>(
    context: context,
    builder: (context) => _PresetNameDialog(
      title: title,
      initialName: initialName,
      actionLabel: actionLabel,
    ),
  );
}

class _PresetNameDialog extends StatefulWidget {
  const _PresetNameDialog({
    required this.title,
    required this.initialName,
    required this.actionLabel,
  });

  final String title;
  final String initialName;
  final String actionLabel;

  @override
  State<_PresetNameDialog> createState() => _PresetNameDialogState();
}

class _PresetNameDialogState extends State<_PresetNameDialog> {
  late final TextEditingController _controller;
  String? _error;

  @override
  void initState() {
    super.initState();
    _controller = TextEditingController(text: widget.initialName);
  }

  @override
  void dispose() {
    _controller.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return AlertDialog(
      title: Text(widget.title),
      content: SizedBox(
        width: 300,
        child: Column(
          mainAxisSize: MainAxisSize.min,
          crossAxisAlignment: CrossAxisAlignment.stretch,
          spacing: AppDims.gapSm,
          children: [
            TextField(
              key: const ValueKey('brush-preset-name-dialog-field'),
              controller: _controller,
              autofocus: true,
              filled: true,
              onChanged: (_) {
                if (_error != null) {
                  setState(() => _error = null);
                }
              },
              onSubmitted: (_) => _submit(),
            ),
            if (_error != null)
              Text(
                _error!,
                style: TextStyle(color: colors.destructive, fontSize: 12),
              ),
          ],
        ),
      ),
      actions: [
        Button.outline(
          onPressed: () => Navigator.pop(context),
          child: const Text('Cancel').xSmall,
        ),
        Button.primary(
          onPressed: _submit,
          child: Text(widget.actionLabel).xSmall,
        ),
      ],
    );
  }

  void _submit() {
    final name = _controller.text.trim();
    if (name.isEmpty) {
      setState(() => _error = 'Enter a preset name.');
      return;
    }
    Navigator.pop(context, name);
  }
}

String _presetLabel(String presetName) {
  switch (presetName) {
    case EngineBrushPresetNames.hardRound:
      return 'Hard Round';
    case 'SoftRound':
      return 'Soft Round';
    case 'StippleInk':
      return 'Stipple Ink';
    default:
      return presetName;
  }
}

class _BrushSyncIndicator extends ConsumerWidget {
  const _BrushSyncIndicator();

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final busy = ref.watch(
      rightPanelBrushControllerProvider.select((state) => state.busy),
    );
    if (!busy) {
      return const SliverToBoxAdapter(child: SizedBox(height: AppDims.gapXl));
    }
    return const SliverPadding(
      padding: EdgeInsets.fromLTRB(
        AppDims.gapXl,
        AppDims.gapLg,
        AppDims.gapXl,
        AppDims.gapXl,
      ),
      sliver: SliverToBoxAdapter(child: Text('Syncing brush with engine...')),
    );
  }
}
