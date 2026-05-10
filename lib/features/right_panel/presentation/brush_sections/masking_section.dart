import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_panel_section_descriptor.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_panel_sections_shared.dart';

const BrushPanelSectionDescriptor maskingBrushSection =
    BrushPanelSectionDescriptor(
      id: 'masking',
      build: _buildMaskingBrushSection,
    );

Widget _buildMaskingBrushSection(BrushPanelContext ctx) {
  final settings = ctx.settings;
  return BrushSection(
    key: const Key('brush-section-masking'),
    title: 'Masking Brush',
    child: Column(
      spacing: AppDims.gapSm,
      children: [
        BrushBoolField(
          label: 'Masking Enabled',
          value: settings.maskingBrush.enabled,
          onChanged: (next) => brushPanelUpdate(
            ctx,
            (current) => current.copyWith(
              maskingBrush: current.maskingBrush.copyWith(enabled: next),
            ),
          ),
        ),
        BrushEnumField<MaskCompositeOp>(
          label: 'Composite Op',
          value: settings.maskingBrush.compositeOp,
          values: MaskCompositeOp.values,
          labelBuilder: maskCompositeName,
          onChanged: (next) => brushPanelUpdate(
            ctx,
            (current) => current.copyWith(
              maskingBrush: current.maskingBrush.copyWith(compositeOp: next),
            ),
          ),
        ),
        BrushEnumField<LayerSelectionMode>(
          label: 'Layer Selection',
          value: settings.maskingBrush.maskLayerSelection,
          values: LayerSelectionMode.values,
          labelBuilder: layerSelectionName,
          onChanged: (next) => brushPanelUpdate(
            ctx,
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
          onChanged: (next) => brushPanelUpdate(
            ctx,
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
          onChanged: (next) => brushPanelUpdate(
            ctx,
            (current) => current.copyWith(
              maskingBrush: current.maskingBrush.copyWith(useMasterSize: next),
            ),
          ),
        ),
        BrushFloatField(
          fieldId: 'masking-maskAngle',
          label: 'Mask Angle',
          value: settings.maskingBrush.maskAngle,
          spec: BrushControlSpecs.resolve('masking.maskAngle'),
          onChanged: (next) => brushPanelUpdate(
            ctx,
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
          onChanged: (next) => brushPanelUpdate(
            ctx,
            (current) => current.copyWith(
              maskingBrush: current.maskingBrush.copyWith(maskSpacing: next),
            ),
          ),
        ),
        brushPanelParam(
          ctx: ctx,
          fieldId: 'masking.maskSize',
          label: 'Mask Size',
          value: settings.maskingBrush.maskSize,
          baseSpec: BrushControlSpecs.resolve('masking.maskSize.baseValue'),
          onChanged: (next) =>
              (current) => current.copyWith(
                maskingBrush: current.maskingBrush.copyWith(maskSize: next),
              ),
        ),
        brushPanelParam(
          ctx: ctx,
          fieldId: 'masking.maskOpacity',
          label: 'Mask Opacity',
          value: settings.maskingBrush.maskOpacity,
          baseSpec: BrushControlSpecs.resolve('masking.maskOpacity.baseValue'),
          onChanged: (next) =>
              (current) => current.copyWith(
                maskingBrush: current.maskingBrush.copyWith(maskOpacity: next),
              ),
        ),
        brushPanelParam(
          ctx: ctx,
          fieldId: 'masking.maskFlow',
          label: 'Mask Flow',
          value: settings.maskingBrush.maskFlow,
          baseSpec: BrushControlSpecs.resolve('masking.maskFlow.baseValue'),
          onChanged: (next) =>
              (current) => current.copyWith(
                maskingBrush: current.maskingBrush.copyWith(maskFlow: next),
              ),
        ),
        brushPanelParam(
          ctx: ctx,
          fieldId: 'masking.maskRotation',
          label: 'Mask Rotation',
          value: settings.maskingBrush.maskRotation,
          baseSpec: BrushControlSpecs.resolve('masking.maskRotation.baseValue'),
          onChanged: (next) =>
              (current) => current.copyWith(
                maskingBrush: current.maskingBrush.copyWith(maskRotation: next),
              ),
        ),
        brushPanelParam(
          ctx: ctx,
          fieldId: 'masking.maskScatter',
          label: 'Mask Scatter',
          value: settings.maskingBrush.maskScatter,
          baseSpec: BrushControlSpecs.resolve('masking.maskScatter.baseValue'),
          onChanged: (next) =>
              (current) => current.copyWith(
                maskingBrush: current.maskingBrush.copyWith(maskScatter: next),
              ),
        ),
        brushPanelParam(
          ctx: ctx,
          fieldId: 'masking.maskRatio',
          label: 'Mask Ratio',
          value: settings.maskingBrush.maskRatio,
          baseSpec: BrushControlSpecs.resolve('masking.maskRatio.baseValue'),
          onChanged: (next) =>
              (current) => current.copyWith(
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
                onChanged: (next) => brushPanelUpdate(
                  ctx,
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
                onChanged: (next) => brushPanelUpdate(
                  ctx,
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
                onChanged: (next) => brushPanelUpdate(
                  ctx,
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
                onChanged: (next) => brushPanelUpdate(
                  ctx,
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
                onChanged: (next) => brushPanelUpdate(
                  ctx,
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
                onChanged: (next) => brushPanelUpdate(
                  ctx,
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
                onChanged: (next) => brushPanelUpdate(
                  ctx,
                  (current) => current.copyWith(
                    maskingBrush: current.maskingBrush.copyWith(
                      maskMirror: current.maskingBrush.maskMirror.copyWith(
                        verticalEnabled: next,
                      ),
                    ),
                  ),
                ),
              ),
              brushPanelParam(
                ctx: ctx,
                fieldId: 'masking.maskMirror.sensor',
                label: 'Sensor',
                value: settings.maskingBrush.maskMirror.sensor,
                baseSpec: BrushControlSpecs.resolve(
                  'masking.maskMirror.sensor.baseValue',
                ),
                onChanged: (next) =>
                    (current) => current.copyWith(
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
  );
}
