import 'package:animation_app/features/right_panel/application/right_panel_brush_controller.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_specs.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_widgets.dart';
import 'package:animation_app/features/toolbar/application/toolbar_controller.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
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

    return SingleChildScrollView(
      padding: const EdgeInsets.all(AppDims.gapXl),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        spacing: AppDims.gapLg,
        children: [
          _PresetRow(presets: presets, selectedPreset: selectedPreset),
          BrushSection(
            key: const Key('brush-section-general'),
            title: 'General',
            child: Column(
              spacing: AppDims.gapSm,
              children: [
                BrushTextField(
                  label: 'Preset Name',
                  value: settings.name,
                  onChanged: (next) => _update(
                    ref,
                    (current) => current.copyWith(name: next),
                  ),
                ),
                BrushEnumField<BrushType>(
                  label: 'Brush Type',
                  value: settings.type,
                  values: BrushType.values,
                  labelBuilder: _brushTypeName,
                  onChanged: (next) => _update(
                    ref,
                    (current) => current.copyWith(type: next),
                  ),
                ),
                BrushEnumField<BrushBlendMode>(
                  label: 'Blend Mode',
                  value: settings.blendMode,
                  values: BrushBlendMode.values,
                  labelBuilder: _brushBlendName,
                  onChanged: (next) => _update(
                    ref,
                    (current) => current.copyWith(blendMode: next),
                  ),
                ),
                BrushEnumField<AccumulationMode>(
                  label: 'Accumulation',
                  value: settings.accumulationMode,
                  values: AccumulationMode.values,
                  labelBuilder: _accumulationName,
                  onChanged: (next) => _update(
                    ref,
                    (current) => current.copyWith(accumulationMode: next),
                  ),
                ),
                BrushFloatField(
                  fieldId: 'textureScale',
                  label: 'Texture Scale',
                  value: settings.textureScale,
                  spec: BrushControlSpecs.resolve('textureScale'),
                  onChanged: (next) => _update(
                    ref,
                    (current) => current.copyWith(textureScale: next),
                  ),
                ),
                BrushFloatField(
                  fieldId: 'smoothing',
                  label: 'Smoothing',
                  value: settings.smoothing,
                  spec: BrushControlSpecs.resolve('smoothing'),
                  onChanged: (next) => _update(
                    ref,
                    (current) => current.copyWith(smoothing: next),
                  ),
                ),
              ],
            ),
          ),
          BrushSection(
            key: const Key('brush-section-tip-shape'),
            title: 'Tip & Shape',
            child: Column(
              spacing: AppDims.gapSm,
              children: [
                _param(
                  ref: ref,
                  fieldId: 'size',
                  label: 'Size',
                  value: settings.size,
                  baseSpec: BrushControlSpecs.resolve('size.baseValue'),
                  onChanged: (next) => (current) => current.copyWith(size: next),
                ),
                _param(
                  ref: ref,
                  fieldId: 'opacity',
                  label: 'Opacity',
                  value: settings.opacity,
                  baseSpec: BrushControlSpecs.resolve('opacity.baseValue'),
                  onChanged: (next) =>
                      (current) => current.copyWith(opacity: next),
                ),
                _param(
                  ref: ref,
                  fieldId: 'flow',
                  label: 'Flow',
                  value: settings.flow,
                  baseSpec: BrushControlSpecs.resolve('flow.baseValue'),
                  onChanged: (next) => (current) => current.copyWith(flow: next),
                ),
                _param(
                  ref: ref,
                  fieldId: 'hardness',
                  label: 'Hardness',
                  value: settings.hardness,
                  baseSpec: BrushControlSpecs.resolve('hardness.baseValue'),
                  onChanged: (next) =>
                      (current) => current.copyWith(hardness: next),
                ),
                _param(
                  ref: ref,
                  fieldId: 'sharpness',
                  label: 'Sharpness',
                  value: settings.sharpness,
                  baseSpec: BrushControlSpecs.resolve('sharpness.baseValue'),
                  onChanged: (next) =>
                      (current) => current.copyWith(sharpness: next),
                ),
                _param(
                  ref: ref,
                  fieldId: 'spacing',
                  label: 'Spacing',
                  value: settings.spacing,
                  baseSpec: BrushControlSpecs.resolve('spacing.baseValue'),
                  onChanged: (next) =>
                      (current) => current.copyWith(spacing: next),
                ),
                _param(
                  ref: ref,
                  fieldId: 'ratio',
                  label: 'Ratio',
                  value: settings.ratio,
                  baseSpec: BrushControlSpecs.resolve('ratio.baseValue'),
                  onChanged: (next) =>
                      (current) => current.copyWith(ratio: next),
                ),
                _param(
                  ref: ref,
                  fieldId: 'softness',
                  label: 'Softness',
                  value: settings.softness,
                  baseSpec: BrushControlSpecs.resolve('softness.baseValue'),
                  onChanged: (next) =>
                      (current) => current.copyWith(softness: next),
                ),
                BrushFloatField(
                  fieldId: 'sharpnessThreshold',
                  label: 'Sharpness Threshold',
                  value: settings.sharpnessThreshold,
                  spec: BrushControlSpecs.resolve('sharpnessThreshold'),
                  onChanged: (next) => _update(
                    ref,
                    (current) => current.copyWith(sharpnessThreshold: next),
                  ),
                ),
              ],
            ),
          ),
          BrushSection(
            key: const Key('brush-section-rotation-scatter-mirror'),
            title: 'Rotation / Scatter / Mirror',
            child: Column(
              spacing: AppDims.gapSm,
              children: [
                BrushFloatField(
                  fieldId: 'angle',
                  label: 'Angle',
                  value: settings.angle,
                  spec: BrushControlSpecs.resolve('angle'),
                  onChanged: (next) =>
                      _update(ref, (current) => current.copyWith(angle: next)),
                ),
                BrushEnumField<RotationMode>(
                  label: 'Rotation Mode',
                  value: settings.rotationMode,
                  values: RotationMode.values,
                  labelBuilder: _rotationModeName,
                  onChanged: (next) => _update(
                    ref,
                    (current) => current.copyWith(rotationMode: next),
                  ),
                ),
                _param(
                  ref: ref,
                  fieldId: 'rotationAmount',
                  label: 'Rotation Amount',
                  value: settings.rotationAmount,
                  baseSpec: BrushControlSpecs.resolve('rotationAmount.baseValue'),
                  onChanged: (next) =>
                      (current) => current.copyWith(rotationAmount: next),
                ),
                BrushSubsection(
                  title: 'Scatter',
                  child: Column(
                    spacing: AppDims.gapSm,
                    children: [
                      BrushBoolField(
                        label: 'Scatter X Axis',
                        value: settings.scatter.axisX,
                        onChanged: (next) => _update(
                          ref,
                          (current) => current.copyWith(
                            scatter: current.scatter.copyWith(axisX: next),
                          ),
                        ),
                      ),
                      BrushBoolField(
                        label: 'Scatter Y Axis',
                        value: settings.scatter.axisY,
                        onChanged: (next) => _update(
                          ref,
                          (current) => current.copyWith(
                            scatter: current.scatter.copyWith(axisY: next),
                          ),
                        ),
                      ),
                      _param(
                        ref: ref,
                        fieldId: 'scatter.amount',
                        label: 'Scatter Amount',
                        value: settings.scatter.amount,
                        baseSpec: BrushControlSpecs.resolve(
                          'scatter.amount.baseValue',
                        ),
                        onChanged: (next) => (current) => current.copyWith(
                          scatter: current.scatter.copyWith(amount: next),
                        ),
                      ),
                    ],
                  ),
                ),
                BrushSubsection(
                  title: 'Mirror',
                  child: Column(
                    spacing: AppDims.gapSm,
                    children: [
                      BrushBoolField(
                        label: 'Mirror Horizontal',
                        value: settings.mirror.horizontalEnabled,
                        onChanged: (next) => _update(
                          ref,
                          (current) => current.copyWith(
                            mirror: current.mirror.copyWith(
                              horizontalEnabled: next,
                            ),
                          ),
                        ),
                      ),
                      BrushBoolField(
                        label: 'Mirror Vertical',
                        value: settings.mirror.verticalEnabled,
                        onChanged: (next) => _update(
                          ref,
                          (current) => current.copyWith(
                            mirror: current.mirror.copyWith(
                              verticalEnabled: next,
                            ),
                          ),
                        ),
                      ),
                      _param(
                        ref: ref,
                        fieldId: 'mirror.sensor',
                        label: 'Mirror Sensor',
                        value: settings.mirror.sensor,
                        baseSpec: BrushControlSpecs.resolve(
                          'mirror.sensor.baseValue',
                        ),
                        onChanged: (next) => (current) => current.copyWith(
                          mirror: current.mirror.copyWith(sensor: next),
                        ),
                      ),
                    ],
                  ),
                ),
              ],
            ),
          ),
          BrushSection(
            key: const Key('brush-section-color-mix'),
            title: 'Color Dynamics & Mixing',
            child: Column(
              spacing: AppDims.gapSm,
              children: [
                BrushSubsection(
                  title: 'Base Color',
                  child: Column(
                    spacing: AppDims.gapSm,
                    children: [
                      BrushFloatField(
                        fieldId: 'color-r',
                        label: 'Red',
                        value: settings.color.r,
                        spec: BrushControlSpecs.resolve('color.r'),
                        onChanged: (next) => _updateColor(
                          ref,
                          settings.color.copyWith(r: next),
                        ),
                      ),
                      BrushFloatField(
                        fieldId: 'color-g',
                        label: 'Green',
                        value: settings.color.g,
                        spec: BrushControlSpecs.resolve('color.g'),
                        onChanged: (next) => _updateColor(
                          ref,
                          settings.color.copyWith(g: next),
                        ),
                      ),
                      BrushFloatField(
                        fieldId: 'color-b',
                        label: 'Blue',
                        value: settings.color.b,
                        spec: BrushControlSpecs.resolve('color.b'),
                        onChanged: (next) => _updateColor(
                          ref,
                          settings.color.copyWith(b: next),
                        ),
                      ),
                      BrushFloatField(
                        fieldId: 'color-a',
                        label: 'Alpha',
                        value: settings.color.a,
                        spec: BrushControlSpecs.resolve('color.a'),
                        onChanged: (next) => _updateColor(
                          ref,
                          settings.color.copyWith(a: next),
                        ),
                      ),
                    ],
                  ),
                ),
                BrushSubsection(
                  title: 'Color Dynamics',
                  child: Column(
                    spacing: AppDims.gapSm,
                    children: [
                      _param(
                        ref: ref,
                        fieldId: 'colorDynamics.hue',
                        label: 'Hue Shift',
                        value: settings.colorDynamics.hue,
                        baseSpec: BrushControlSpecs.resolve(
                          'colorDynamics.hue.baseValue',
                        ),
                        onChanged: (next) => (current) => current.copyWith(
                          colorDynamics: current.colorDynamics.copyWith(
                            hue: next,
                          ),
                        ),
                      ),
                      _param(
                        ref: ref,
                        fieldId: 'colorDynamics.saturation',
                        label: 'Saturation Shift',
                        value: settings.colorDynamics.saturation,
                        baseSpec: BrushControlSpecs.resolve(
                          'colorDynamics.saturation.baseValue',
                        ),
                        onChanged: (next) => (current) => current.copyWith(
                          colorDynamics: current.colorDynamics.copyWith(
                            saturation: next,
                          ),
                        ),
                      ),
                      _param(
                        ref: ref,
                        fieldId: 'colorDynamics.value',
                        label: 'Value Shift',
                        value: settings.colorDynamics.value,
                        baseSpec: BrushControlSpecs.resolve(
                          'colorDynamics.value.baseValue',
                        ),
                        onChanged: (next) => (current) => current.copyWith(
                          colorDynamics: current.colorDynamics.copyWith(
                            value: next,
                          ),
                        ),
                      ),
                      BrushBoolField(
                        label: 'Pressure Hue',
                        value: settings.colorDynamics.pressureHue,
                        onChanged: (next) => _update(
                          ref,
                          (current) => current.copyWith(
                            colorDynamics: current.colorDynamics.copyWith(
                              pressureHue: next,
                            ),
                          ),
                        ),
                      ),
                      BrushBoolField(
                        label: 'Pressure Saturation',
                        value: settings.colorDynamics.pressureSaturation,
                        onChanged: (next) => _update(
                          ref,
                          (current) => current.copyWith(
                            colorDynamics: current.colorDynamics.copyWith(
                              pressureSaturation: next,
                            ),
                          ),
                        ),
                      ),
                      BrushBoolField(
                        label: 'Pressure Value',
                        value: settings.colorDynamics.pressureValue,
                        onChanged: (next) => _update(
                          ref,
                          (current) => current.copyWith(
                            colorDynamics: current.colorDynamics.copyWith(
                              pressureValue: next,
                            ),
                          ),
                        ),
                      ),
                    ],
                  ),
                ),
                BrushSubsection(
                  title: 'Color Mix',
                  child: Column(
                    spacing: AppDims.gapSm,
                    children: [
                      _param(
                        ref: ref,
                        fieldId: 'colorMix.darken',
                        label: 'Darken',
                        value: settings.colorMix.darken,
                        baseSpec: BrushControlSpecs.resolve(
                          'colorMix.darken.baseValue',
                        ),
                        onChanged: (next) => (current) => current.copyWith(
                          colorMix: current.colorMix.copyWith(darken: next),
                        ),
                      ),
                      _param(
                        ref: ref,
                        fieldId: 'colorMix.mix',
                        label: 'Mix',
                        value: settings.colorMix.mix,
                        baseSpec: BrushControlSpecs.resolve(
                          'colorMix.mix.baseValue',
                        ),
                        onChanged: (next) => (current) => current.copyWith(
                          colorMix: current.colorMix.copyWith(mix: next),
                        ),
                      ),
                      BrushBoolField(
                        label: 'Pressure Darken',
                        value: settings.colorMix.pressureDarken,
                        onChanged: (next) => _update(
                          ref,
                          (current) => current.copyWith(
                            colorMix: current.colorMix.copyWith(
                              pressureDarken: next,
                            ),
                          ),
                        ),
                      ),
                      BrushBoolField(
                        label: 'Pressure Mix',
                        value: settings.colorMix.pressureMix,
                        onChanged: (next) => _update(
                          ref,
                          (current) => current.copyWith(
                            colorMix: current.colorMix.copyWith(
                              pressureMix: next,
                            ),
                          ),
                        ),
                      ),
                    ],
                  ),
                ),
              ],
            ),
          ),
          BrushSection(
            key: const Key('brush-section-stroke-fade'),
            title: 'Stroke Fade',
            child: Column(
              spacing: AppDims.gapSm,
              children: [
                BrushSubsection(
                  title: 'Size Fade',
                  child: Column(
                    spacing: AppDims.gapSm,
                    children: [
                      BrushFloatField(
                        fieldId: 'sizeFade-start',
                        label: 'Start',
                        value: settings.sizeFade.start,
                        spec: BrushControlSpecs.resolve('sizeFade.start'),
                        onChanged: (next) => _update(
                          ref,
                          (current) => current.copyWith(
                            sizeFade: current.sizeFade.copyWith(start: next),
                          ),
                        ),
                      ),
                      BrushFloatField(
                        fieldId: 'sizeFade-end',
                        label: 'End',
                        value: settings.sizeFade.end,
                        spec: BrushControlSpecs.resolve('sizeFade.end'),
                        onChanged: (next) => _update(
                          ref,
                          (current) => current.copyWith(
                            sizeFade: current.sizeFade.copyWith(end: next),
                          ),
                        ),
                      ),
                      BrushFloatField(
                        fieldId: 'sizeFade-fadeDistance',
                        label: 'Fade Distance',
                        value: settings.sizeFade.fadeDistance,
                        spec: BrushControlSpecs.resolve('sizeFade.fadeDistance'),
                        onChanged: (next) => _update(
                          ref,
                          (current) => current.copyWith(
                            sizeFade: current.sizeFade.copyWith(
                              fadeDistance: next,
                            ),
                          ),
                        ),
                      ),
                      BrushBoolField(
                        label: 'Force Fade Out',
                        value: settings.sizeFade.forceFadeOut,
                        onChanged: (next) => _update(
                          ref,
                          (current) => current.copyWith(
                            sizeFade: current.sizeFade.copyWith(
                              forceFadeOut: next,
                            ),
                          ),
                        ),
                      ),
                    ],
                  ),
                ),
                BrushSubsection(
                  title: 'Opacity Fade',
                  child: Column(
                    spacing: AppDims.gapSm,
                    children: [
                      BrushFloatField(
                        fieldId: 'opacityFade-start',
                        label: 'Start',
                        value: settings.opacityFade.start,
                        spec: BrushControlSpecs.resolve('opacityFade.start'),
                        onChanged: (next) => _update(
                          ref,
                          (current) => current.copyWith(
                            opacityFade: current.opacityFade.copyWith(start: next),
                          ),
                        ),
                      ),
                      BrushFloatField(
                        fieldId: 'opacityFade-end',
                        label: 'End',
                        value: settings.opacityFade.end,
                        spec: BrushControlSpecs.resolve('opacityFade.end'),
                        onChanged: (next) => _update(
                          ref,
                          (current) => current.copyWith(
                            opacityFade: current.opacityFade.copyWith(end: next),
                          ),
                        ),
                      ),
                      BrushFloatField(
                        fieldId: 'opacityFade-fadeDistance',
                        label: 'Fade Distance',
                        value: settings.opacityFade.fadeDistance,
                        spec: BrushControlSpecs.resolve(
                          'opacityFade.fadeDistance',
                        ),
                        onChanged: (next) => _update(
                          ref,
                          (current) => current.copyWith(
                            opacityFade: current.opacityFade.copyWith(
                              fadeDistance: next,
                            ),
                          ),
                        ),
                      ),
                      BrushBoolField(
                        label: 'Force Fade Out',
                        value: settings.opacityFade.forceFadeOut,
                        onChanged: (next) => _update(
                          ref,
                          (current) => current.copyWith(
                            opacityFade: current.opacityFade.copyWith(
                              forceFadeOut: next,
                            ),
                          ),
                        ),
                      ),
                    ],
                  ),
                ),
              ],
            ),
          ),
          BrushSection(
            key: const Key('brush-section-masking'),
            title: 'Masking Brush',
            child: Column(
              spacing: AppDims.gapSm,
              children: [
                BrushBoolField(
                  label: 'Masking Enabled',
                  value: settings.maskingBrush.enabled,
                  onChanged: (next) => _update(
                    ref,
                    (current) => current.copyWith(
                      maskingBrush: current.maskingBrush.copyWith(enabled: next),
                    ),
                  ),
                ),
                BrushEnumField<MaskCompositeOp>(
                  label: 'Composite Op',
                  value: settings.maskingBrush.compositeOp,
                  values: MaskCompositeOp.values,
                  labelBuilder: _maskCompositeName,
                  onChanged: (next) => _update(
                    ref,
                    (current) => current.copyWith(
                      maskingBrush: current.maskingBrush.copyWith(
                        compositeOp: next,
                      ),
                    ),
                  ),
                ),
                BrushEnumField<LayerSelectionMode>(
                  label: 'Layer Selection',
                  value: settings.maskingBrush.maskLayerSelection,
                  values: LayerSelectionMode.values,
                  labelBuilder: _layerSelectionName,
                  onChanged: (next) => _update(
                    ref,
                    (current) => current.copyWith(
                      maskingBrush: current.maskingBrush.copyWith(
                        maskLayerSelection: next,
                      ),
                    ),
                  ),
                ),
                BrushFloatField(
                  fieldId: 'masking-masterSizeCoeff',
                  label: 'Master Size Coeff',
                  value: settings.maskingBrush.masterSizeCoeff,
                  spec: BrushControlSpecs.resolve('masking.masterSizeCoeff'),
                  onChanged: (next) => _update(
                    ref,
                    (current) => current.copyWith(
                      maskingBrush: current.maskingBrush.copyWith(
                        masterSizeCoeff: next,
                      ),
                    ),
                  ),
                ),
                BrushBoolField(
                  label: 'Use Master Size',
                  value: settings.maskingBrush.useMasterSize,
                  onChanged: (next) => _update(
                    ref,
                    (current) => current.copyWith(
                      maskingBrush: current.maskingBrush.copyWith(
                        useMasterSize: next,
                      ),
                    ),
                  ),
                ),
                BrushFloatField(
                  fieldId: 'masking-maskAngle',
                  label: 'Mask Angle',
                  value: settings.maskingBrush.maskAngle,
                  spec: BrushControlSpecs.resolve('masking.maskAngle'),
                  onChanged: (next) => _update(
                    ref,
                    (current) => current.copyWith(
                      maskingBrush: current.maskingBrush.copyWith(maskAngle: next),
                    ),
                  ),
                ),
                BrushFloatField(
                  fieldId: 'masking-maskSpacing',
                  label: 'Mask Spacing',
                  value: settings.maskingBrush.maskSpacing,
                  spec: BrushControlSpecs.resolve('masking.maskSpacing'),
                  onChanged: (next) => _update(
                    ref,
                    (current) => current.copyWith(
                      maskingBrush: current.maskingBrush.copyWith(
                        maskSpacing: next,
                      ),
                    ),
                  ),
                ),
                _param(
                  ref: ref,
                  fieldId: 'masking.maskSize',
                  label: 'Mask Size',
                  value: settings.maskingBrush.maskSize,
                  baseSpec: BrushControlSpecs.resolve(
                    'masking.maskSize.baseValue',
                  ),
                  onChanged: (next) => (current) => current.copyWith(
                    maskingBrush: current.maskingBrush.copyWith(maskSize: next),
                  ),
                ),
                _param(
                  ref: ref,
                  fieldId: 'masking.maskOpacity',
                  label: 'Mask Opacity',
                  value: settings.maskingBrush.maskOpacity,
                  baseSpec: BrushControlSpecs.resolve(
                    'masking.maskOpacity.baseValue',
                  ),
                  onChanged: (next) => (current) => current.copyWith(
                    maskingBrush: current.maskingBrush.copyWith(maskOpacity: next),
                  ),
                ),
                _param(
                  ref: ref,
                  fieldId: 'masking.maskFlow',
                  label: 'Mask Flow',
                  value: settings.maskingBrush.maskFlow,
                  baseSpec: BrushControlSpecs.resolve(
                    'masking.maskFlow.baseValue',
                  ),
                  onChanged: (next) => (current) => current.copyWith(
                    maskingBrush: current.maskingBrush.copyWith(maskFlow: next),
                  ),
                ),
                _param(
                  ref: ref,
                  fieldId: 'masking.maskRotation',
                  label: 'Mask Rotation',
                  value: settings.maskingBrush.maskRotation,
                  baseSpec: BrushControlSpecs.resolve(
                    'masking.maskRotation.baseValue',
                  ),
                  onChanged: (next) => (current) => current.copyWith(
                    maskingBrush: current.maskingBrush.copyWith(maskRotation: next),
                  ),
                ),
                _param(
                  ref: ref,
                  fieldId: 'masking.maskScatter',
                  label: 'Mask Scatter',
                  value: settings.maskingBrush.maskScatter,
                  baseSpec: BrushControlSpecs.resolve(
                    'masking.maskScatter.baseValue',
                  ),
                  onChanged: (next) => (current) => current.copyWith(
                    maskingBrush: current.maskingBrush.copyWith(maskScatter: next),
                  ),
                ),
                _param(
                  ref: ref,
                  fieldId: 'masking.maskRatio',
                  label: 'Mask Ratio',
                  value: settings.maskingBrush.maskRatio,
                  baseSpec: BrushControlSpecs.resolve(
                    'masking.maskRatio.baseValue',
                  ),
                  onChanged: (next) => (current) => current.copyWith(
                    maskingBrush: current.maskingBrush.copyWith(maskRatio: next),
                  ),
                ),
                BrushSubsection(
                  title: 'Mask Pressure Flags',
                  child: Column(
                    spacing: AppDims.gapSm,
                    children: [
                      BrushBoolField(
                        label: 'Pressure Size',
                        value: settings.maskingBrush.pressureSize,
                        onChanged: (next) => _update(
                          ref,
                          (current) => current.copyWith(
                            maskingBrush: current.maskingBrush.copyWith(
                              pressureSize: next,
                            ),
                          ),
                        ),
                      ),
                      BrushBoolField(
                        label: 'Pressure Rotation',
                        value: settings.maskingBrush.pressureRotation,
                        onChanged: (next) => _update(
                          ref,
                          (current) => current.copyWith(
                            maskingBrush: current.maskingBrush.copyWith(
                              pressureRotation: next,
                            ),
                          ),
                        ),
                      ),
                      BrushBoolField(
                        label: 'Pressure Scatter',
                        value: settings.maskingBrush.pressureScatter,
                        onChanged: (next) => _update(
                          ref,
                          (current) => current.copyWith(
                            maskingBrush: current.maskingBrush.copyWith(
                              pressureScatter: next,
                            ),
                          ),
                        ),
                      ),
                      BrushBoolField(
                        label: 'Pressure Ratio',
                        value: settings.maskingBrush.pressureRatio,
                        onChanged: (next) => _update(
                          ref,
                          (current) => current.copyWith(
                            maskingBrush: current.maskingBrush.copyWith(
                              pressureRatio: next,
                            ),
                          ),
                        ),
                      ),
                      BrushBoolField(
                        label: 'Pressure Mirror',
                        value: settings.maskingBrush.pressureMirror,
                        onChanged: (next) => _update(
                          ref,
                          (current) => current.copyWith(
                            maskingBrush: current.maskingBrush.copyWith(
                              pressureMirror: next,
                            ),
                          ),
                        ),
                      ),
                    ],
                  ),
                ),
                BrushSubsection(
                  title: 'Mask Mirror',
                  child: Column(
                    spacing: AppDims.gapSm,
                    children: [
                      BrushBoolField(
                        label: 'Horizontal',
                        value: settings.maskingBrush.maskMirror.horizontalEnabled,
                        onChanged: (next) => _update(
                          ref,
                          (current) => current.copyWith(
                            maskingBrush: current.maskingBrush.copyWith(
                              maskMirror: current.maskingBrush.maskMirror.copyWith(
                                horizontalEnabled: next,
                              ),
                            ),
                          ),
                        ),
                      ),
                      BrushBoolField(
                        label: 'Vertical',
                        value: settings.maskingBrush.maskMirror.verticalEnabled,
                        onChanged: (next) => _update(
                          ref,
                          (current) => current.copyWith(
                            maskingBrush: current.maskingBrush.copyWith(
                              maskMirror: current.maskingBrush.maskMirror.copyWith(
                                verticalEnabled: next,
                              ),
                            ),
                          ),
                        ),
                      ),
                      _param(
                        ref: ref,
                        fieldId: 'masking.maskMirror.sensor',
                        label: 'Sensor',
                        value: settings.maskingBrush.maskMirror.sensor,
                        baseSpec: BrushControlSpecs.resolve(
                          'masking.maskMirror.sensor.baseValue',
                        ),
                        onChanged: (next) => (current) => current.copyWith(
                          maskingBrush: current.maskingBrush.copyWith(
                            maskMirror: current.maskingBrush.maskMirror.copyWith(
                              sensor: next,
                            ),
                          ),
                        ),
                      ),
                    ],
                  ),
                ),
              ],
            ),
          ),
          BrushSection(
            key: const Key('brush-section-precision-airbrush'),
            title: 'Precision & Airbrush',
            child: Column(
              spacing: AppDims.gapSm,
              children: [
                BrushSubsection(
                  title: 'Precision',
                  child: Column(
                    spacing: AppDims.gapSm,
                    children: [
                      BrushFloatField(
                        fieldId: 'precision-maxPressureDelta',
                        label: 'Max Pressure Delta',
                        value: settings.precision.maxPressureDelta,
                        spec: BrushControlSpecs.resolve(
                          'precision.maxPressureDelta',
                        ),
                        onChanged: (next) => _update(
                          ref,
                          (current) => current.copyWith(
                            precision: current.precision.copyWith(
                              maxPressureDelta: next,
                            ),
                          ),
                        ),
                      ),
                      BrushFloatField(
                        fieldId: 'precision-antiAliasing',
                        label: 'Anti Aliasing',
                        value: settings.precision.antiAliasing,
                        spec: BrushControlSpecs.resolve('precision.antiAliasing'),
                        onChanged: (next) => _update(
                          ref,
                          (current) => current.copyWith(
                            precision: current.precision.copyWith(
                              antiAliasing: next,
                            ),
                          ),
                        ),
                      ),
                      BrushBoolField(
                        label: 'Auto Smoothing',
                        value: settings.precision.autoSmoothing,
                        onChanged: (next) => _update(
                          ref,
                          (current) => current.copyWith(
                            precision: current.precision.copyWith(
                              autoSmoothing: next,
                            ),
                          ),
                        ),
                      ),
                      BrushBoolField(
                        label: 'Weighted Smoothing',
                        value: settings.precision.useWeightedSmoothing,
                        onChanged: (next) => _update(
                          ref,
                          (current) => current.copyWith(
                            precision: current.precision.copyWith(
                              useWeightedSmoothing: next,
                            ),
                          ),
                        ),
                      ),
                    ],
                  ),
                ),
                BrushSubsection(
                  title: 'Airbrush',
                  child: Column(
                    spacing: AppDims.gapSm,
                    children: [
                      BrushBoolField(
                        label: 'Enabled',
                        value: settings.airbrush.enabled,
                        onChanged: (next) => _update(
                          ref,
                          (current) => current.copyWith(
                            airbrush: current.airbrush.copyWith(enabled: next),
                          ),
                        ),
                      ),
                      BrushFloatField(
                        fieldId: 'airbrush-rate',
                        label: 'Rate (stamps/sec)',
                        value: settings.airbrush.rate,
                        spec: BrushControlSpecs.resolve('airbrush.rate'),
                        onChanged: (next) => _update(
                          ref,
                          (current) => current.copyWith(
                            airbrush: current.airbrush.copyWith(rate: next),
                          ),
                        ),
                      ),
                      BrushBoolField(
                        label: 'Ignore Spacing',
                        value: settings.airbrush.ignoreSpacing,
                        onChanged: (next) => _update(
                          ref,
                          (current) => current.copyWith(
                            airbrush: current.airbrush.copyWith(
                              ignoreSpacing: next,
                            ),
                          ),
                        ),
                      ),
                    ],
                  ),
                ),
              ],
            ),
          ),
          if (busy) const Text('Syncing brush with engine...'),
        ],
      ),
    );
  }

  static BrushParameterField _param({
    required WidgetRef ref,
    required String fieldId,
    required String label,
    required ParameterSettings value,
    required NumericFieldSpec baseSpec,
    required BrushSettings Function(BrushSettings current) Function(
      ParameterSettings next,
    )
    onChanged,
  }) {
    return BrushParameterField(
      fieldId: fieldId,
      label: label,
      value: value,
      baseSpec: baseSpec,
      onChanged: (next) => _update(ref, onChanged(next)),
    );
  }

  static void _update(
    WidgetRef ref,
    BrushSettings Function(BrushSettings current) updater,
  ) {
    ref.read(rightPanelBrushControllerProvider.notifier).updateSetting(updater);
  }

  static void _updateColor(WidgetRef ref, BrushColor color) {
    _update(ref, (current) => current.copyWith(color: color));
    final nextColor = ColorDerivative.fromColor(Colors.black)
        .changeToColorRed((color.r * 255).clamp(0.0, 255.0))
        .changeToColorGreen((color.g * 255).clamp(0.0, 255.0))
        .changeToColorBlue((color.b * 255).clamp(0.0, 255.0))
        .changeToOpacity(color.a.clamp(0.0, 1.0));
    ref
        .read(toolbarControllerProvider.notifier)
        .applyToActiveSlot(nextColor, commit: true);
  }

  static String _brushTypeName(BrushType value) {
    switch (value) {
      case BrushType.standard:
        return 'Standard';
      case BrushType.texture:
        return 'Texture';
    }
  }

  static String _accumulationName(AccumulationMode value) {
    switch (value) {
      case AccumulationMode.normal:
        return 'Normal';
      case AccumulationMode.smoothAdditive:
        return 'Smooth Additive';
    }
  }

  static String _rotationModeName(RotationMode value) {
    switch (value) {
      case RotationMode.fixed:
        return 'Fixed';
      case RotationMode.random:
        return 'Random';
      case RotationMode.strokeDirection:
        return 'Stroke Direction';
    }
  }

  static String _maskCompositeName(MaskCompositeOp value) {
    switch (value) {
      case MaskCompositeOp.multiply:
        return 'Multiply';
      case MaskCompositeOp.subtract:
        return 'Subtract';
      case MaskCompositeOp.intersect:
        return 'Intersect';
    }
  }

  static String _layerSelectionName(LayerSelectionMode value) {
    switch (value) {
      case LayerSelectionMode.random:
        return 'Random';
      case LayerSelectionMode.incremental:
        return 'Incremental';
      case LayerSelectionMode.pressure:
        return 'Pressure';
      case LayerSelectionMode.velocity:
        return 'Velocity';
      case LayerSelectionMode.angular:
        return 'Angular';
    }
  }

  static String _brushBlendName(BrushBlendMode value) {
    switch (value) {
      case BrushBlendMode.normal:
        return 'Normal';
      case BrushBlendMode.dissolve:
        return 'Dissolve';
      case BrushBlendMode.darken:
        return 'Darken';
      case BrushBlendMode.multiply:
        return 'Multiply';
      case BrushBlendMode.colorBurn:
        return 'Color Burn';
      case BrushBlendMode.linearBurn:
        return 'Linear Burn';
      case BrushBlendMode.darkerColor:
        return 'Darker Color';
      case BrushBlendMode.lighten:
        return 'Lighten';
      case BrushBlendMode.screen:
        return 'Screen';
      case BrushBlendMode.colorDodge:
        return 'Color Dodge';
      case BrushBlendMode.linearDodge:
        return 'Linear Dodge';
      case BrushBlendMode.lighterColor:
        return 'Lighter Color';
      case BrushBlendMode.overlay:
        return 'Overlay';
      case BrushBlendMode.softLight:
        return 'Soft Light';
      case BrushBlendMode.hardLight:
        return 'Hard Light';
      case BrushBlendMode.vividLight:
        return 'Vivid Light';
      case BrushBlendMode.linearLight:
        return 'Linear Light';
      case BrushBlendMode.pinLight:
        return 'Pin Light';
      case BrushBlendMode.hardMix:
        return 'Hard Mix';
      case BrushBlendMode.difference:
        return 'Difference';
      case BrushBlendMode.exclusion:
        return 'Exclusion';
      case BrushBlendMode.subtract:
        return 'Subtract';
      case BrushBlendMode.divide:
        return 'Divide';
      case BrushBlendMode.hue:
        return 'Hue';
      case BrushBlendMode.saturation:
        return 'Saturation';
      case BrushBlendMode.color:
        return 'Color';
      case BrushBlendMode.luminosity:
        return 'Luminosity';
    }
  }
}

class _PresetRow extends ConsumerWidget {
  const _PresetRow({
    required this.presets,
    required this.selectedPreset,
  });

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
