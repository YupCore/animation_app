import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_panel_section_descriptor.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_panel_sections_shared.dart';

const BrushPanelSectionDescriptor colorDynamicsMixingBrushSection =
    BrushPanelSectionDescriptor(
      id: 'color_dynamics_mixing',
      build: _buildColorDynamicsMixingBrushSection,
    );

Widget _buildColorDynamicsMixingBrushSection(BrushPanelContext ctx) {
  final settings = brushPanelSelect(
    ctx,
    (s) =>
        (color: s.color, colorDynamics: s.colorDynamics, colorMix: s.colorMix),
  );
  return BrushSection(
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
                onChanged: (next) => brushPanelUpdateDebounced(
                  ctx,
                  (current) =>
                      current.copyWith(color: settings.color.copyWith(r: next)),
                ),
                onChangeCommitted: (next) => brushPanelUpdateColor(
                  ctx,
                  settings.color.copyWith(r: next),
                ),
              ),
              BrushFloatField(
                fieldId: 'color-g',
                label: 'Green',
                value: settings.color.g,
                spec: BrushControlSpecs.resolve('color.g'),
                onChanged: (next) => brushPanelUpdateDebounced(
                  ctx,
                  (current) =>
                      current.copyWith(color: settings.color.copyWith(g: next)),
                ),
                onChangeCommitted: (next) => brushPanelUpdateColor(
                  ctx,
                  settings.color.copyWith(g: next),
                ),
              ),
              BrushFloatField(
                fieldId: 'color-b',
                label: 'Blue',
                value: settings.color.b,
                spec: BrushControlSpecs.resolve('color.b'),
                onChanged: (next) => brushPanelUpdateDebounced(
                  ctx,
                  (current) =>
                      current.copyWith(color: settings.color.copyWith(b: next)),
                ),
                onChangeCommitted: (next) => brushPanelUpdateColor(
                  ctx,
                  settings.color.copyWith(b: next),
                ),
              ),
              BrushFloatField(
                fieldId: 'color-a',
                label: 'Alpha',
                value: settings.color.a,
                spec: BrushControlSpecs.resolve('color.a'),
                onChanged: (next) => brushPanelUpdateDebounced(
                  ctx,
                  (current) =>
                      current.copyWith(color: settings.color.copyWith(a: next)),
                ),
                onChangeCommitted: (next) => brushPanelUpdateColor(
                  ctx,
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
              brushPanelParam(
                ctx: ctx,
                fieldId: 'colorDynamics.hue',
                label: 'Hue Shift',
                value: settings.colorDynamics.hue,
                baseSpec: BrushControlSpecs.resolve(
                  'colorDynamics.hue.baseValue',
                ),
                onChanged: (next) =>
                    (current) => current.copyWith(
                      colorDynamics: current.colorDynamics.copyWith(hue: next),
                    ),
              ),
              brushPanelParam(
                ctx: ctx,
                fieldId: 'colorDynamics.saturation',
                label: 'Saturation Shift',
                value: settings.colorDynamics.saturation,
                baseSpec: BrushControlSpecs.resolve(
                  'colorDynamics.saturation.baseValue',
                ),
                onChanged: (next) =>
                    (current) => current.copyWith(
                      colorDynamics: current.colorDynamics.copyWith(
                        saturation: next,
                      ),
                    ),
              ),
              brushPanelParam(
                ctx: ctx,
                fieldId: 'colorDynamics.value',
                label: 'Value Shift',
                value: settings.colorDynamics.value,
                baseSpec: BrushControlSpecs.resolve(
                  'colorDynamics.value.baseValue',
                ),
                onChanged: (next) =>
                    (current) => current.copyWith(
                      colorDynamics: current.colorDynamics.copyWith(
                        value: next,
                      ),
                    ),
              ),
              BrushBoolField(
                label: 'Pressure Hue',
                value: settings.colorDynamics.pressureHue,
                onChanged: (next) => brushPanelUpdate(
                  ctx,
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
                onChanged: (next) => brushPanelUpdate(
                  ctx,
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
                onChanged: (next) => brushPanelUpdate(
                  ctx,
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
              brushPanelParam(
                ctx: ctx,
                fieldId: 'colorMix.darken',
                label: 'Darken',
                value: settings.colorMix.darken,
                baseSpec: BrushControlSpecs.resolve(
                  'colorMix.darken.baseValue',
                ),
                onChanged: (next) =>
                    (current) => current.copyWith(
                      colorMix: current.colorMix.copyWith(darken: next),
                    ),
              ),
              brushPanelParam(
                ctx: ctx,
                fieldId: 'colorMix.mix',
                label: 'Mix',
                value: settings.colorMix.mix,
                baseSpec: BrushControlSpecs.resolve('colorMix.mix.baseValue'),
                onChanged: (next) =>
                    (current) => current.copyWith(
                      colorMix: current.colorMix.copyWith(mix: next),
                    ),
              ),
              BrushBoolField(
                label: 'Pressure Darken',
                value: settings.colorMix.pressureDarken,
                onChanged: (next) => brushPanelUpdate(
                  ctx,
                  (current) => current.copyWith(
                    colorMix: current.colorMix.copyWith(pressureDarken: next),
                  ),
                ),
              ),
              BrushBoolField(
                label: 'Pressure Mix',
                value: settings.colorMix.pressureMix,
                onChanged: (next) => brushPanelUpdate(
                  ctx,
                  (current) => current.copyWith(
                    colorMix: current.colorMix.copyWith(pressureMix: next),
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
