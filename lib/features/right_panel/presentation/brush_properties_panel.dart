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
    final activePresetName = ref.watch(
      rightPanelBrushControllerProvider.select((state) => state.settings.name),
    );
    final presets = ref.watch(
      rightPanelBrushControllerProvider.select((state) => state.presetNames),
    );
    final busy = ref.watch(
      rightPanelBrushControllerProvider.select((state) => state.busy),
    );
    final selectedPreset = presets.contains(activePresetName)
        ? activePresetName
        : (presets.isEmpty ? null : presets.first);
    final sectionContext = BrushPanelContext(ref: ref);

    return RepaintBoundary(
      child: CustomScrollView(
        slivers: [
          SliverPadding(
            padding: const EdgeInsets.all(AppDims.gapXl),
            sliver: SliverList(
              delegate: SliverChildListDelegate.fixed([
                _PresetRow(presets: presets, selectedPreset: selectedPreset),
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
                    child: section.build(sectionContext),
                  ),
                );
              }, childCount: brushPanelSections.length),
            ),
          ),
          if (busy)
            const SliverPadding(
              padding: EdgeInsets.fromLTRB(
                AppDims.gapXl,
                AppDims.gapLg,
                AppDims.gapXl,
                AppDims.gapXl,
              ),
              sliver: SliverToBoxAdapter(
                child: Text('Syncing brush with engine...'),
              ),
            )
          else
            const SliverToBoxAdapter(child: SizedBox(height: AppDims.gapXl)),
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
