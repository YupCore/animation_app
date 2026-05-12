import 'package:animation_app/features/right_panel/application/right_panel_brush_controller.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_layout.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_panel_sections_registry.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class BrushPropertiesPanel extends StatelessWidget {
  const BrushPropertiesPanel({super.key});

  @override
  Widget build(BuildContext context) {
    return CustomScrollView(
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
    final activePresetName = ref.watch(
      rightPanelBrushControllerProvider.select((state) => state.settings.name),
    );
    final presets = ref.watch(
      rightPanelBrushControllerProvider.select((state) => state.presetNames),
    );
    final selectedPreset = presets.contains(activePresetName)
        ? activePresetName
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
              itemBuilder: (context, value) => Text(value).small.foreground,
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
                        child: Text(preset).small.foreground,
                      ),
                  ],
                ),
              ).call,
            ),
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
