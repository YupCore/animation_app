import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_panel_section_descriptor.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_widgets.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_fields.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_updates.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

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

  BrushSettings updatePrecision(
    BrushSettings current,
    PrecisionSettings Function(PrecisionSettings precision) set,
  ) {
    return current.copyWith(precision: set(current.precision));
  }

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
              brushFloat(
                ctx,
                fieldId: 'precision-maxPressureDelta',
                label: 'Max Pressure Delta',
                value: settings.precision.maxPressureDelta,
                specId: 'precision.maxPressureDelta',
                set: (current, next) => updatePrecision(
                  current,
                  (precision) => precision.copyWith(maxPressureDelta: next),
                ),
              ),
              brushFloat(
                ctx,
                fieldId: 'precision-antiAliasing',
                label: 'Anti Aliasing',
                value: settings.precision.antiAliasing,
                specId: 'precision.antiAliasing',
                set: (current, next) => updatePrecision(
                  current,
                  (precision) => precision.copyWith(antiAliasing: next),
                ),
              ),
              brushBool(
                ctx,
                fieldId: 'precision-autoSmoothing',
                label: 'Auto Smoothing',
                value: settings.precision.autoSmoothing,
                set: (current, next) => updatePrecision(
                  current,
                  (precision) => precision.copyWith(autoSmoothing: next),
                ),
              ),
              brushBool(
                ctx,
                fieldId: 'precision-weightedSmoothing',
                label: 'Weighted Smoothing',
                value: settings.precision.useWeightedSmoothing,
                set: (current, next) => updatePrecision(
                  current,
                  (precision) => precision.copyWith(useWeightedSmoothing: next),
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
              brushBool(
                ctx,
                fieldId: 'airbrush-enabled',
                label: 'Enabled',
                value: settings.airbrush.enabled,
                set: (current, next) => current.copyWith(
                  airbrush: current.airbrush.copyWith(enabled: next),
                ),
              ),
              brushFloat(
                ctx,
                fieldId: 'airbrush-rate',
                label: 'Rate (stamps/sec)',
                value: settings.airbrush.rate,
                specId: 'airbrush.rate',
                set: (current, next) => current.copyWith(
                  airbrush: current.airbrush.copyWith(rate: next),
                ),
              ),
              brushBool(
                ctx,
                fieldId: 'airbrush-ignoreSpacing',
                label: 'Ignore Spacing',
                value: settings.airbrush.ignoreSpacing,
                set: (current, next) => current.copyWith(
                  airbrush: current.airbrush.copyWith(ignoreSpacing: next),
                ),
              ),
            ],
          ),
        ),
      ],
    ),
  );
}
