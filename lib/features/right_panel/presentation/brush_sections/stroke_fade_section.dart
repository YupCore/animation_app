import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_panel_section_descriptor.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_panel_sections_shared.dart';

const BrushPanelSectionDescriptor strokeFadeBrushSection =
    BrushPanelSectionDescriptor(
      id: 'stroke_fade',
      build: _buildStrokeFadeBrushSection,
    );

Widget _buildStrokeFadeBrushSection(BrushPanelContext ctx) {
  final settings = brushPanelSelect(
    ctx,
    (s) => (sizeFade: s.sizeFade, opacityFade: s.opacityFade),
  );
  return BrushSection(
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
                onChanged: (next) => brushPanelUpdateDebounced(
                  ctx,
                  (current) => current.copyWith(
                    sizeFade: current.sizeFade.copyWith(start: next),
                  ),
                ),
                onChangeCommitted: (next) => brushPanelUpdate(
                  ctx,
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
                onChanged: (next) => brushPanelUpdateDebounced(
                  ctx,
                  (current) => current.copyWith(
                    sizeFade: current.sizeFade.copyWith(end: next),
                  ),
                ),
                onChangeCommitted: (next) => brushPanelUpdate(
                  ctx,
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
                onChanged: (next) => brushPanelUpdateDebounced(
                  ctx,
                  (current) => current.copyWith(
                    sizeFade: current.sizeFade.copyWith(fadeDistance: next),
                  ),
                ),
                onChangeCommitted: (next) => brushPanelUpdate(
                  ctx,
                  (current) => current.copyWith(
                    sizeFade: current.sizeFade.copyWith(fadeDistance: next),
                  ),
                ),
              ),
              BrushBoolField(
                label: 'Force Fade Out',
                value: settings.sizeFade.forceFadeOut,
                onChanged: (next) => brushPanelUpdate(
                  ctx,
                  (current) => current.copyWith(
                    sizeFade: current.sizeFade.copyWith(forceFadeOut: next),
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
                onChanged: (next) => brushPanelUpdateDebounced(
                  ctx,
                  (current) => current.copyWith(
                    opacityFade: current.opacityFade.copyWith(start: next),
                  ),
                ),
                onChangeCommitted: (next) => brushPanelUpdate(
                  ctx,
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
                onChanged: (next) => brushPanelUpdateDebounced(
                  ctx,
                  (current) => current.copyWith(
                    opacityFade: current.opacityFade.copyWith(end: next),
                  ),
                ),
                onChangeCommitted: (next) => brushPanelUpdate(
                  ctx,
                  (current) => current.copyWith(
                    opacityFade: current.opacityFade.copyWith(end: next),
                  ),
                ),
              ),
              BrushFloatField(
                fieldId: 'opacityFade-fadeDistance',
                label: 'Fade Distance',
                value: settings.opacityFade.fadeDistance,
                spec: BrushControlSpecs.resolve('opacityFade.fadeDistance'),
                onChanged: (next) => brushPanelUpdateDebounced(
                  ctx,
                  (current) => current.copyWith(
                    opacityFade: current.opacityFade.copyWith(
                      fadeDistance: next,
                    ),
                  ),
                ),
                onChangeCommitted: (next) => brushPanelUpdate(
                  ctx,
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
                onChanged: (next) => brushPanelUpdate(
                  ctx,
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
  );
}
