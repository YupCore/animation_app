import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_section.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_fields.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_updates.dart';
import 'package:animation_app/features/right_panel/presentation/source_tool_shared_sections.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class BlurToolPropertiesPanel extends ConsumerWidget {
  const BlurToolPropertiesPanel({super.key});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final blur = brushPanelSelect(ref, (s) => s.blur);

    BrushSettings updateBlur(
      BrushSettings current,
      BlurSettings Function(BlurSettings blur) set,
    ) {
      return current.copyWith(blur: set(current.blur));
    }

    return CustomScrollView(
      slivers: [
        SliverPadding(
          padding: const EdgeInsets.all(AppDims.gapXl),
          sliver: SliverList(
            delegate: SliverChildListDelegate.fixed([
              BrushSection(
                key: const Key('blur-tool-section-blur'),
                title: 'Blur',
                child: Column(
                  spacing: AppDims.gapSm,
                  children: [
                    brushParam(
                      ref,
                      fieldId: 'blurTool.strength',
                      label: 'Strength',
                      value: blur.strength,
                      specId: 'blur.strength.baseValue',
                      set: (current, next) => updateBlur(
                        current,
                        (blur) => blur.copyWith(strength: next),
                      ),
                    ),
                    brushParam(
                      ref,
                      fieldId: 'blurTool.radius',
                      label: 'Radius',
                      value: blur.radius,
                      specId: 'blur.radius.baseValue',
                      set: (current, next) => updateBlur(
                        current,
                        (blur) => blur.copyWith(radius: next),
                      ),
                    ),
                  ],
                ),
              ),
              for (final section in sourceToolSharedSections(
                ref: ref,
                toolId: 'blurTool',
              )) ...[const SizedBox(height: AppDims.gapLg), section],
            ]),
          ),
        ),
      ],
    );
  }
}
