import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_panel_section_descriptor.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_panel_sections_shared.dart';

const BrushPanelSectionDescriptor maskingBrushSection =
    BrushPanelSectionDescriptor(
      id: 'masking',
      build: _buildMaskingBrushSection,
    );

Widget _buildMaskingBrushSection(BrushPanelContext ctx) {
  final settings = brushPanelSelect(ctx, (s) => s.maskingBrush);

  BrushSettings updateMasking(
    BrushSettings current,
    MaskingBrushSettings Function(MaskingBrushSettings masking) set,
  ) {
    return current.copyWith(maskingBrush: set(current.maskingBrush));
  }

  BrushSettings updateMaskMirror(
    BrushSettings current,
    MirrorSettings Function(MirrorSettings mirror) set,
  ) {
    return updateMasking(
      current,
      (masking) => masking.copyWith(maskMirror: set(masking.maskMirror)),
    );
  }

  return BrushSection(
    key: const Key('brush-section-masking'),
    title: 'Masking Brush',
    child: Column(
      spacing: AppDims.gapSm,
      children: [
        brushBool(
          ctx,
          label: 'Masking Enabled',
          value: settings.enabled,
          set: (current, next) => updateMasking(
            current,
            (masking) => masking.copyWith(enabled: next),
          ),
        ),
        brushEnum<MaskCompositeOp>(
          ctx,
          label: 'Composite Op',
          value: settings.compositeOp,
          values: MaskCompositeOp.values,
          labelBuilder: maskCompositeName,
          set: (current, next) => updateMasking(
            current,
            (masking) => masking.copyWith(compositeOp: next),
          ),
        ),
        brushEnum<LayerSelectionMode>(
          ctx,
          label: 'Layer Selection',
          value: settings.maskLayerSelection,
          values: LayerSelectionMode.values,
          labelBuilder: layerSelectionName,
          set: (current, next) => updateMasking(
            current,
            (masking) => masking.copyWith(maskLayerSelection: next),
          ),
        ),
        brushFloat(
          ctx,
          fieldId: 'masking-masterSizeCoeff',
          label: 'Master Size Coeff',
          value: settings.masterSizeCoeff,
          specId: 'masking.masterSizeCoeff',
          set: (current, next) => updateMasking(
            current,
            (masking) => masking.copyWith(masterSizeCoeff: next),
          ),
        ),
        brushBool(
          ctx,
          label: 'Use Master Size',
          value: settings.useMasterSize,
          set: (current, next) => updateMasking(
            current,
            (masking) => masking.copyWith(useMasterSize: next),
          ),
        ),
        brushFloat(
          ctx,
          fieldId: 'masking-maskAngle',
          label: 'Mask Angle',
          value: settings.maskAngle,
          specId: 'masking.maskAngle',
          set: (current, next) => updateMasking(
            current,
            (masking) => masking.copyWith(maskAngle: next),
          ),
        ),
        brushFloat(
          ctx,
          fieldId: 'masking-maskSpacing',
          label: 'Mask Spacing',
          value: settings.maskSpacing,
          specId: 'masking.maskSpacing',
          set: (current, next) => updateMasking(
            current,
            (masking) => masking.copyWith(maskSpacing: next),
          ),
        ),
        brushParam(
          ctx,
          fieldId: 'masking.maskSize',
          label: 'Mask Size',
          value: settings.maskSize,
          specId: 'masking.maskSize.baseValue',
          set: (current, next) => updateMasking(
            current,
            (masking) => masking.copyWith(maskSize: next),
          ),
        ),
        brushParam(
          ctx,
          fieldId: 'masking.maskOpacity',
          label: 'Mask Opacity',
          value: settings.maskOpacity,
          specId: 'masking.maskOpacity.baseValue',
          set: (current, next) => updateMasking(
            current,
            (masking) => masking.copyWith(maskOpacity: next),
          ),
        ),
        brushParam(
          ctx,
          fieldId: 'masking.maskFlow',
          label: 'Mask Flow',
          value: settings.maskFlow,
          specId: 'masking.maskFlow.baseValue',
          set: (current, next) => updateMasking(
            current,
            (masking) => masking.copyWith(maskFlow: next),
          ),
        ),
        brushParam(
          ctx,
          fieldId: 'masking.maskRotation',
          label: 'Mask Rotation',
          value: settings.maskRotation,
          specId: 'masking.maskRotation.baseValue',
          set: (current, next) => updateMasking(
            current,
            (masking) => masking.copyWith(maskRotation: next),
          ),
        ),
        brushParam(
          ctx,
          fieldId: 'masking.maskScatter',
          label: 'Mask Scatter',
          value: settings.maskScatter,
          specId: 'masking.maskScatter.baseValue',
          set: (current, next) => updateMasking(
            current,
            (masking) => masking.copyWith(maskScatter: next),
          ),
        ),
        brushParam(
          ctx,
          fieldId: 'masking.maskRatio',
          label: 'Mask Ratio',
          value: settings.maskRatio,
          specId: 'masking.maskRatio.baseValue',
          set: (current, next) => updateMasking(
            current,
            (masking) => masking.copyWith(maskRatio: next),
          ),
        ),
        BrushSubsection(
          title: 'Mask Pressure Flags',
          child: Column(
            spacing: AppDims.gapSm,
            children: [
              brushBool(
                ctx,
                label: 'Pressure Size',
                value: settings.pressureSize,
                set: (current, next) => updateMasking(
                  current,
                  (masking) => masking.copyWith(pressureSize: next),
                ),
              ),
              brushBool(
                ctx,
                label: 'Pressure Rotation',
                value: settings.pressureRotation,
                set: (current, next) => updateMasking(
                  current,
                  (masking) => masking.copyWith(pressureRotation: next),
                ),
              ),
              brushBool(
                ctx,
                label: 'Pressure Scatter',
                value: settings.pressureScatter,
                set: (current, next) => updateMasking(
                  current,
                  (masking) => masking.copyWith(pressureScatter: next),
                ),
              ),
              brushBool(
                ctx,
                label: 'Pressure Ratio',
                value: settings.pressureRatio,
                set: (current, next) => updateMasking(
                  current,
                  (masking) => masking.copyWith(pressureRatio: next),
                ),
              ),
              brushBool(
                ctx,
                label: 'Pressure Mirror',
                value: settings.pressureMirror,
                set: (current, next) => updateMasking(
                  current,
                  (masking) => masking.copyWith(pressureMirror: next),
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
              brushBool(
                ctx,
                label: 'Horizontal',
                value: settings.maskMirror.horizontalEnabled,
                set: (current, next) => updateMaskMirror(
                  current,
                  (mirror) => mirror.copyWith(horizontalEnabled: next),
                ),
              ),
              brushBool(
                ctx,
                label: 'Vertical',
                value: settings.maskMirror.verticalEnabled,
                set: (current, next) => updateMaskMirror(
                  current,
                  (mirror) => mirror.copyWith(verticalEnabled: next),
                ),
              ),
              brushParam(
                ctx,
                fieldId: 'masking.maskMirror.sensor',
                label: 'Sensor',
                value: settings.maskMirror.sensor,
                specId: 'masking.maskMirror.sensor.baseValue',
                set: (current, next) => updateMaskMirror(
                  current,
                  (mirror) => mirror.copyWith(sensor: next),
                ),
              ),
            ],
          ),
        ),
      ],
    ),
  );
}
