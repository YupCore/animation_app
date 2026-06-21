import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_layout.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_section.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_fields.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_updates.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class FillToolPropertiesPanel extends ConsumerWidget {
  const FillToolPropertiesPanel({super.key});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final fill = brushPanelSelect(ref, (s) => s.fill);

    return CustomScrollView(
      slivers: [
        SliverPadding(
          padding: const EdgeInsets.all(AppDims.gapXl),
          sliver: SliverList(
            delegate: SliverChildListDelegate.fixed([
              BrushSection(
                key: const Key('fill-tool-section-mode'),
                title: 'Fill',
                child: Column(
                  spacing: AppDims.gapLg,
                  children: [
                    _FillModeToggle(
                      contiguous: fill.contiguous,
                      onChanged: (next) => brushPanelUpdate(
                        ref,
                        (current) => current.copyWith(
                          fill: current.fill.copyWith(contiguous: next),
                        ),
                      ),
                    ),
                    brushFloat(
                      ref,
                      fieldId: 'fillTool.tolerance',
                      label: 'Tolerance',
                      value: fill.tolerance,
                      specId: 'fill.tolerance',
                      set: (current, next) => current.copyWith(
                        fill: current.fill.copyWith(tolerance: next),
                      ),
                    ),
                  ],
                ),
              ),
            ]),
          ),
        ),
      ],
    );
  }
}

class _FillModeToggle extends StatelessWidget {
  const _FillModeToggle({
    required this.contiguous,
    required this.onChanged,
  });

  final bool contiguous;
  final ValueChanged<bool> onChanged;

  @override
  Widget build(BuildContext context) {
    return BrushControlRow(
      label: 'Mode',
      child: BrushControlFrame(
        child: Row(
          children: [
            _Segment(
              label: 'Contiguous',
              selected: contiguous,
              onTap: () {
                if (!contiguous) onChanged(true);
              },
            ),
            _Segment(
              label: 'Global',
              selected: !contiguous,
              onTap: () {
                if (contiguous) onChanged(false);
              },
            ),
          ],
        ),
      ),
    );
  }
}

class _Segment extends StatelessWidget {
  const _Segment({
    required this.label,
    required this.selected,
    required this.onTap,
  });

  final String label;
  final bool selected;
  final VoidCallback onTap;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Expanded(
      child: GestureDetector(
        behavior: HitTestBehavior.opaque,
        onTap: onTap,
        child: Container(
          alignment: Alignment.center,
          height: brushControlHeight,
          decoration: BoxDecoration(
            color: selected ? colors.primary.scaleAlpha(0.18) : null,
          ),
          child: Text(
            label,
            maxLines: 1,
            overflow: TextOverflow.ellipsis,
            style: TextStyle(
              color: selected ? colors.primary : colors.mutedForeground,
              fontSize: 12,
              fontWeight: FontWeight.w700,
            ),
          ),
        ),
      ),
    );
  }
}