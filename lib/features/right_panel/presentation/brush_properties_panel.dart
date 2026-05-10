import 'package:animation_app/features/right_panel/application/right_panel_brush_controller.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_panel_section_descriptor.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_panel_sections_registry.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class BrushPropertiesPanel extends ConsumerWidget {
  const BrushPropertiesPanel({super.key});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final settings = ref.watch(
      rightPanelBrushControllerProvider.select((state) => state.settings),
    );
    final presets = ref.watch(
      rightPanelBrushControllerProvider.select((state) => state.presetNames),
    );
    final busy = ref.watch(
      rightPanelBrushControllerProvider.select((state) => state.busy),
    );
    final selectedPreset = presets.contains(settings.name)
        ? settings.name
        : (presets.isEmpty ? null : presets.first);
    final sectionContext = BrushPanelContext(ref: ref, settings: settings);

    return SingleChildScrollView(
      padding: const EdgeInsets.all(AppDims.gapXl),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        spacing: AppDims.gapLg,
        children: [
          _PresetRow(presets: presets, selectedPreset: selectedPreset),
          ...brushPanelSections.map((section) => section.build(sectionContext)),
          if (busy) const Text('Syncing brush with engine...'),
        ],
      ),
    );
  }
}

class _PresetRow extends ConsumerWidget {
  const _PresetRow({required this.presets, required this.selectedPreset});

  final List<String> presets;
  final String? selectedPreset;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final controller = ref.read(rightPanelBrushControllerProvider.notifier);
    return Row(
      spacing: 8,
      children: [
        Expanded(
          child: Select<String>(
            value: selectedPreset,
            itemBuilder: (context, value) => Text(value),
            onChanged: (next) {
              if (next != null) controller.loadPreset(next);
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
    );
  }
}
