import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_specs.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_float_field.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_section.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_updates.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class BlurToolPropertiesPanel extends ConsumerWidget {
  const BlurToolPropertiesPanel({super.key});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final settings = brushPanelSelect(
      ref,
      (s) => (
        size: s.size,
        blur: s.blur,
        hardness: s.hardness,
        spacing: s.spacing,
      ),
    );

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
                key: const Key('blur-tool-section-size'),
                title: 'Size',
                child: Column(
                  spacing: AppDims.gapSm,
                  children: [
                    BrushFloatField(
                      fieldId: 'blurTool.size.base',
                      label: 'Size',
                      value: settings.size.baseValue,
                      spec: BrushControlSpecs.resolve('size.baseValue'),
                      onChanged: (next) => brushPanelUpdateDebounced(
                        ref,
                        (current) => current.copyWith(
                          size: current.size.copyWith(baseValue: next),
                        ),
                      ),
                      onChangeCommitted: (next) => brushPanelUpdate(
                        ref,
                        (current) => current.copyWith(
                          size: current.size.copyWith(baseValue: next),
                        ),
                      ),
                    ),
                  ],
                ),
              ),
              const SizedBox(height: AppDims.gapLg),
              BrushSection(
                key: const Key('blur-tool-section-blur'),
                title: 'Blur',
                child: Column(
                  spacing: AppDims.gapSm,
                  children: [
                    BrushFloatField(
                      fieldId: 'blurTool.strength.base',
                      label: 'Strength',
                      value: settings.blur.strength.baseValue,
                      spec: BrushControlSpecs.resolve(
                        'blur.strength.baseValue',
                      ),
                      onChanged: (next) => brushPanelUpdateDebounced(
                        ref,
                        (current) => updateBlur(
                          current,
                          (blur) => blur.copyWith(
                            strength: blur.strength.copyWith(baseValue: next),
                          ),
                        ),
                      ),
                      onChangeCommitted: (next) => brushPanelUpdate(
                        ref,
                        (current) => updateBlur(
                          current,
                          (blur) => blur.copyWith(
                            strength: blur.strength.copyWith(baseValue: next),
                          ),
                        ),
                      ),
                    ),
                    BrushFloatField(
                      fieldId: 'blurTool.radius.base',
                      label: 'Radius',
                      value: settings.blur.radius.baseValue,
                      spec: BrushControlSpecs.resolve('blur.radius.baseValue'),
                      onChanged: (next) => brushPanelUpdateDebounced(
                        ref,
                        (current) => updateBlur(
                          current,
                          (blur) => blur.copyWith(
                            radius: blur.radius.copyWith(baseValue: next),
                          ),
                        ),
                      ),
                      onChangeCommitted: (next) => brushPanelUpdate(
                        ref,
                        (current) => updateBlur(
                          current,
                          (blur) => blur.copyWith(
                            radius: blur.radius.copyWith(baseValue: next),
                          ),
                        ),
                      ),
                    ),
                    BrushFloatField(
                      fieldId: 'blurTool.hardness.base',
                      label: 'Hardness',
                      value: settings.hardness.baseValue,
                      spec: BrushControlSpecs.resolve('hardness.baseValue'),
                      onChanged: (next) => brushPanelUpdateDebounced(
                        ref,
                        (current) => current.copyWith(
                          hardness: current.hardness.copyWith(baseValue: next),
                        ),
                      ),
                      onChangeCommitted: (next) => brushPanelUpdate(
                        ref,
                        (current) => current.copyWith(
                          hardness: current.hardness.copyWith(baseValue: next),
                        ),
                      ),
                    ),
                    BrushFloatField(
                      fieldId: 'blurTool.spacing.base',
                      label: 'Spacing',
                      value: settings.spacing.baseValue,
                      spec: BrushControlSpecs.resolve('spacing.baseValue'),
                      onChanged: (next) => brushPanelUpdateDebounced(
                        ref,
                        (current) => current.copyWith(
                          spacing: current.spacing.copyWith(baseValue: next),
                        ),
                      ),
                      onChangeCommitted: (next) => brushPanelUpdate(
                        ref,
                        (current) => current.copyWith(
                          spacing: current.spacing.copyWith(baseValue: next),
                        ),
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
