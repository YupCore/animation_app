import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_panel_section_descriptor.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_panel_sections_shared.dart';

const BrushPanelSectionDescriptor maskingBrushSection =
    BrushPanelSectionDescriptor(
      id: 'masking',
      build: _buildMaskingBrushSection,
    );

Widget _buildMaskingBrushSection(BrushPanelContext ctx) {
  final settings = brushPanelSelect(ctx, (s) => s.maskingBrush);
  return BrushSection(
    key: const Key('brush-section-masking'),
    title: 'Masking Brush',
    child: Column(
      spacing: AppDims.gapSm,
      children: [
        BrushBoolField(
          label: 'Masking Enabled',
          value: settings.enabled,
          onChanged: (next) => brushPanelUpdate(
            ctx,
            (current) => current.copyWith(
              maskingBrush: current.maskingBrush.copyWith(enabled: next),
            ),
          ),
        ),
        BrushEnumField<MaskCompositeOp>(
          label: 'Composite Op',
          value: settings.compositeOp,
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
          value: settings.maskLayerSelection,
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
          value: settings.masterSizeCoeff,
          spec: BrushControlSpecs.resolve('masking.masterSizeCoeff'),
          onChanged: (next) => brushPanelUpdateDebounced(
            ctx,
            (current) => current.copyWith(
              maskingBrush: current.maskingBrush.copyWith(
                masterSizeCoeff: next,
              ),
            ),
          ),
          onChangeCommitted: (next) => brushPanelUpdate(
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
          value: settings.useMasterSize,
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
          value: settings.maskAngle,
          spec: BrushControlSpecs.resolve('masking.maskAngle'),
          onChanged: (next) => brushPanelUpdateDebounced(
            ctx,
            (current) => current.copyWith(
              maskingBrush: current.maskingBrush.copyWith(maskAngle: next),
            ),
          ),
          onChangeCommitted: (next) => brushPanelUpdate(
            ctx,
            (current) => current.copyWith(
              maskingBrush: current.maskingBrush.copyWith(maskAngle: next),
            ),
          ),
        ),
        BrushFloatField(
          fieldId: 'masking-maskSpacing',
          label: 'Mask Spacing',
          value: settings.maskSpacing,
          spec: BrushControlSpecs.resolve('masking.maskSpacing'),
          onChanged: (next) => brushPanelUpdateDebounced(
            ctx,
            (current) => current.copyWith(
              maskingBrush: current.maskingBrush.copyWith(maskSpacing: next),
            ),
          ),
          onChangeCommitted: (next) => brushPanelUpdate(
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
          value: settings.maskSize,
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
          value: settings.maskOpacity,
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
          value: settings.maskFlow,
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
          value: settings.maskRotation,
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
          value: settings.maskScatter,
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
          value: settings.maskRatio,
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
                value: settings.pressureSize,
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
                value: settings.pressureRotation,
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
                value: settings.pressureScatter,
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
                value: settings.pressureRatio,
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
                value: settings.pressureMirror,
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
                value: settings.maskMirror.horizontalEnabled,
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
                value: settings.maskMirror.verticalEnabled,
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
                value: settings.maskMirror.sensor,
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
