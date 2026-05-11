import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_panel_section_descriptor.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_specs.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_enum_field.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_float_field.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_section.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_text_field.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_labels.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_updates.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

const BrushPanelSectionDescriptor generalBrushSection =
    BrushPanelSectionDescriptor(id: 'general', widget: _GeneralBrushSection());

class _GeneralBrushSection extends ConsumerWidget {
  const _GeneralBrushSection();

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final settings = brushPanelSelect(
      ref,
      (s) => (
        name: s.name,
        type: s.type,
        blendMode: s.blendMode,
        accumulationMode: s.accumulationMode,
        textureScale: s.textureScale,
        smoothing: s.smoothing,
      ),
    );
    return BrushSection(
      key: const Key('brush-section-general'),
      title: 'General',
      child: Column(
        spacing: AppDims.gapSm,
        children: [
          BrushTextField(
            label: 'Preset Name',
            value: settings.name,
            onChanged: (next) => brushPanelUpdate(
              ref,
              (current) => current.copyWith(name: next),
            ),
          ),
          BrushEnumField<BrushType>(
            label: 'Brush Type',
            value: settings.type,
            values: BrushType.values,
            labelBuilder: brushTypeName,
            onChanged: (next) => brushPanelUpdate(
              ref,
              (current) => current.copyWith(type: next),
            ),
          ),
          BrushEnumField<BrushBlendMode>(
            label: 'Blend Mode',
            value: settings.blendMode,
            values: BrushBlendMode.values,
            labelBuilder: brushBlendName,
            onChanged: (next) => brushPanelUpdate(
              ref,
              (current) => current.copyWith(blendMode: next),
            ),
          ),
          BrushEnumField<AccumulationMode>(
            label: 'Accumulation',
            value: settings.accumulationMode,
            values: AccumulationMode.values,
            labelBuilder: accumulationName,
            onChanged: (next) => brushPanelUpdate(
              ref,
              (current) => current.copyWith(accumulationMode: next),
            ),
          ),
          BrushFloatField(
            fieldId: 'textureScale',
            label: 'Texture Scale',
            value: settings.textureScale,
            spec: BrushControlSpecs.resolve('textureScale'),
            onChanged: (next) => brushPanelUpdateDebounced(
              ref,
              (current) => current.copyWith(textureScale: next),
            ),
            onChangeCommitted: (next) => brushPanelUpdate(
              ref,
              (current) => current.copyWith(textureScale: next),
            ),
          ),
          BrushFloatField(
            fieldId: 'smoothing',
            label: 'Smoothing',
            value: settings.smoothing,
            spec: BrushControlSpecs.resolve('smoothing'),
            onChanged: (next) => brushPanelUpdateDebounced(
              ref,
              (current) => current.copyWith(smoothing: next),
            ),
            onChangeCommitted: (next) => brushPanelUpdate(
              ref,
              (current) => current.copyWith(smoothing: next),
            ),
          ),
        ],
      ),
    );
  }
}
