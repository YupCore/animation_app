import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_panel_section_descriptor.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_panel_sections_shared.dart';

const BrushPanelSectionDescriptor precisionAirbrushBrushSection =
    BrushPanelSectionDescriptor(
      id: 'precision_airbrush',
      build: _buildPrecisionAirbrushBrushSection,
    );

Widget _buildPrecisionAirbrushBrushSection(BrushPanelContext ctx) {
  final settings = brushPanelSelect(
    ctx,
    (s) => (precision: s.precision, airbrush: s.airbrush),
  );
  return BrushSection(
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
                spec: BrushControlSpecs.resolve('precision.maxPressureDelta'),
                onChanged: (next) => brushPanelUpdateDebounced(
                  ctx,
                  (current) => current.copyWith(
                    precision: current.precision.copyWith(
                      maxPressureDelta: next,
                    ),
                  ),
                ),
                onChangeCommitted: (next) => brushPanelUpdate(
                  ctx,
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
                onChanged: (next) => brushPanelUpdateDebounced(
                  ctx,
                  (current) => current.copyWith(
                    precision: current.precision.copyWith(antiAliasing: next),
                  ),
                ),
                onChangeCommitted: (next) => brushPanelUpdate(
                  ctx,
                  (current) => current.copyWith(
                    precision: current.precision.copyWith(antiAliasing: next),
                  ),
                ),
              ),
              BrushBoolField(
                label: 'Auto Smoothing',
                value: settings.precision.autoSmoothing,
                onChanged: (next) => brushPanelUpdate(
                  ctx,
                  (current) => current.copyWith(
                    precision: current.precision.copyWith(autoSmoothing: next),
                  ),
                ),
              ),
              BrushBoolField(
                label: 'Weighted Smoothing',
                value: settings.precision.useWeightedSmoothing,
                onChanged: (next) => brushPanelUpdate(
                  ctx,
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
                onChanged: (next) => brushPanelUpdate(
                  ctx,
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
                onChanged: (next) => brushPanelUpdateDebounced(
                  ctx,
                  (current) => current.copyWith(
                    airbrush: current.airbrush.copyWith(rate: next),
                  ),
                ),
                onChangeCommitted: (next) => brushPanelUpdate(
                  ctx,
                  (current) => current.copyWith(
                    airbrush: current.airbrush.copyWith(rate: next),
                  ),
                ),
              ),
              BrushBoolField(
                label: 'Ignore Spacing',
                value: settings.airbrush.ignoreSpacing,
                onChanged: (next) => brushPanelUpdate(
                  ctx,
                  (current) => current.copyWith(
                    airbrush: current.airbrush.copyWith(ignoreSpacing: next),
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
