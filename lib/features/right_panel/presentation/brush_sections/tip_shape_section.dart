import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_asset_control.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_panel_section_descriptor.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_specs.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_enum_field.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_float_field.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_section.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_fields.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_labels.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_updates.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:animation_app/shared/engine/brush_settings_service.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

const BrushPanelSectionDescriptor tipShapeBrushSection =
    BrushPanelSectionDescriptor(
      id: 'tip_shape',
      widget: _TipShapeBrushSection(),
    );

class _TipShapeBrushSection extends ConsumerWidget {
  const _TipShapeBrushSection();

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final settings = brushPanelSelect(
      ref,
      (s) => (
        size: s.size,
        opacity: s.opacity,
        flow: s.flow,
        hardness: s.hardness,
        sharpness: s.sharpness,
        spacing: s.spacing,
        ratio: s.ratio,
        softness: s.softness,
        dabShape: s.dabShape,
        hfade: s.hfade,
        vfade: s.vfade,
        density: s.density,
        randomness: s.randomness,
        superellipsePower: s.superellipsePower,
        spikeCount: s.spikeCount,
        spikeDepth: s.spikeDepth,
        dabsPerBasicRadius: s.dabsPerBasicRadius,
        dabsPerActualRadius: s.dabsPerActualRadius,
        dabsPerSecond: s.dabsPerSecond,
        sharpnessThreshold: s.sharpnessThreshold,
        textureScale: s.textureScale,
        brushTipUri: s.brushTipUri,
        tipColorMode: s.tipColorMode,
        smoothing: s.smoothing,
      ),
    );
    return BrushSection(
      key: const Key('brush-section-tip-shape'),
      title: 'Essentials & Tip',
      child: Column(
        spacing: AppDims.gapSm,
        children: [
          BrushSubsection(
            title: 'Essentials',
            child: Column(
              spacing: AppDims.gapSm,
              children: [
                brushPanelParam(
                  ref: ref,
                  fieldId: 'size',
                  label: 'Size',
                  value: settings.size,
                  baseSpec: BrushControlSpecs.resolve('size.baseValue'),
                  onChanged: (next) =>
                      (current) => current.copyWith(size: next),
                ),
                brushPanelParam(
                  ref: ref,
                  fieldId: 'opacity',
                  label: 'Opacity',
                  value: settings.opacity,
                  baseSpec: BrushControlSpecs.resolve('opacity.baseValue'),
                  onChanged: (next) =>
                      (current) => current.copyWith(opacity: next),
                ),
                brushPanelParam(
                  ref: ref,
                  fieldId: 'flow',
                  label: 'Flow',
                  value: settings.flow,
                  baseSpec: BrushControlSpecs.resolve('flow.baseValue'),
                  onChanged: (next) =>
                      (current) => current.copyWith(flow: next),
                ),
                brushPanelParam(
                  ref: ref,
                  fieldId: 'hardness',
                  label: 'Hardness',
                  value: settings.hardness,
                  baseSpec: BrushControlSpecs.resolve('hardness.baseValue'),
                  onChanged: (next) =>
                      (current) => current.copyWith(hardness: next),
                ),
                brushPanelParam(
                  ref: ref,
                  fieldId: 'spacing',
                  label: 'Spacing',
                  value: settings.spacing,
                  baseSpec: BrushControlSpecs.resolve('spacing.baseValue'),
                  onChanged: (next) =>
                      (current) => current.copyWith(spacing: next),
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
          ),
          BrushSubsection(
            title: 'Tip Shape',
            child: Column(
              spacing: AppDims.gapSm,
              children: [
                BrushAssetControl(
                  kind: BrushAssetKind.tip,
                  label: 'Brush Tip',
                  uri: settings.brushTipUri,
                  onUriChanged: (next) => brushPanelUpdate(
                    ref,
                    (current) => current.copyWith(brushTipUri: next),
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
                BrushEnumField<BrushTipColorMode>(
                  label: 'Tip Color',
                  value: settings.tipColorMode,
                  values: BrushTipColorMode.values,
                  labelBuilder: brushTipColorModeName,
                  onChanged: (next) => brushPanelUpdate(
                    ref,
                    (current) => current.copyWith(tipColorMode: next),
                  ),
                ),
                BrushEnumField<DabShape>(
                  label: 'Dab Shape',
                  value: settings.dabShape,
                  values: DabShape.values,
                  labelBuilder: dabShapeName,
                  onChanged: (next) => brushPanelUpdate(
                    ref,
                    (current) => current.copyWith(dabShape: next),
                  ),
                ),
                brushPanelParam(
                  ref: ref,
                  fieldId: 'ratio',
                  label: 'Ratio',
                  value: settings.ratio,
                  baseSpec: BrushControlSpecs.resolve('ratio.baseValue'),
                  onChanged: (next) =>
                      (current) => current.copyWith(ratio: next),
                ),
                brushPanelParam(
                  ref: ref,
                  fieldId: 'softness',
                  label: 'Softness',
                  value: settings.softness,
                  baseSpec: BrushControlSpecs.resolve('softness.baseValue'),
                  onChanged: (next) =>
                      (current) => current.copyWith(softness: next),
                ),
                brushPanelParam(
                  ref: ref,
                  fieldId: 'sharpness',
                  label: 'Sharpness',
                  value: settings.sharpness,
                  baseSpec: BrushControlSpecs.resolve('sharpness.baseValue'),
                  onChanged: (next) =>
                      (current) => current.copyWith(sharpness: next),
                ),
              ],
            ),
          ),
          BrushSubsection(
            title: 'Shape Modifiers',
            child: Column(
              spacing: AppDims.gapSm,
              children: [
                brushFloat(
                  ref,
                  fieldId: 'hfade',
                  label: 'Horizontal Fade',
                  value: settings.hfade,
                  specId: 'hfade',
                  set: (current, next) => current.copyWith(hfade: next),
                ),
                brushFloat(
                  ref,
                  fieldId: 'vfade',
                  label: 'Vertical Fade',
                  value: settings.vfade,
                  specId: 'vfade',
                  set: (current, next) => current.copyWith(vfade: next),
                ),
                brushFloat(
                  ref,
                  fieldId: 'density',
                  label: 'Density',
                  value: settings.density,
                  specId: 'density',
                  set: (current, next) => current.copyWith(density: next),
                ),
                brushFloat(
                  ref,
                  fieldId: 'randomness',
                  label: 'Randomness',
                  value: settings.randomness,
                  specId: 'randomness',
                  set: (current, next) => current.copyWith(randomness: next),
                ),
                brushFloat(
                  ref,
                  fieldId: 'superellipsePower',
                  label: 'Superellipse Power',
                  value: settings.superellipsePower,
                  specId: 'superellipsePower',
                  set: (current, next) =>
                      current.copyWith(superellipsePower: next),
                ),
                brushFloat(
                  ref,
                  fieldId: 'spikeCount',
                  label: 'Spike Count',
                  value: settings.spikeCount,
                  specId: 'spikeCount',
                  set: (current, next) => current.copyWith(spikeCount: next),
                ),
                brushFloat(
                  ref,
                  fieldId: 'spikeDepth',
                  label: 'Spike Depth',
                  value: settings.spikeDepth,
                  specId: 'spikeDepth',
                  set: (current, next) => current.copyWith(spikeDepth: next),
                ),
                BrushFloatField(
                  fieldId: 'sharpnessThreshold',
                  label: 'Sharpness Threshold',
                  value: settings.sharpnessThreshold,
                  spec: BrushControlSpecs.resolve('sharpnessThreshold'),
                  onChanged: (next) => brushPanelUpdateDebounced(
                    ref,
                    (current) => current.copyWith(sharpnessThreshold: next),
                  ),
                  onChangeCommitted: (next) => brushPanelUpdate(
                    ref,
                    (current) => current.copyWith(sharpnessThreshold: next),
                  ),
                ),
              ],
            ),
          ),
          BrushSubsection(
            title: 'Stamp Rate',
            child: Column(
              spacing: AppDims.gapSm,
              children: [
                brushFloat(
                  ref,
                  fieldId: 'dabsPerBasicRadius',
                  label: 'Dabs / Basic Radius',
                  value: settings.dabsPerBasicRadius,
                  specId: 'dabsPerBasicRadius',
                  set: (current, next) =>
                      current.copyWith(dabsPerBasicRadius: next),
                ),
                brushFloat(
                  ref,
                  fieldId: 'dabsPerActualRadius',
                  label: 'Dabs / Actual Radius',
                  value: settings.dabsPerActualRadius,
                  specId: 'dabsPerActualRadius',
                  set: (current, next) =>
                      current.copyWith(dabsPerActualRadius: next),
                ),
                brushFloat(
                  ref,
                  fieldId: 'dabsPerSecond',
                  label: 'Dabs / Second',
                  value: settings.dabsPerSecond,
                  specId: 'dabsPerSecond',
                  set: (current, next) => current.copyWith(dabsPerSecond: next),
                ),
              ],
            ),
          ),
        ],
      ),
    );
  }
}
