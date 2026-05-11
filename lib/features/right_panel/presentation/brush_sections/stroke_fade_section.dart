import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_panel_section_descriptor.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_widgets.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_fields.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_updates.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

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

  BrushSettings updateFade(
    BrushSettings current,
    FadeSettings Function(FadeSettings fade) set, {
    required bool sizeFade,
  }) {
    if (sizeFade) {
      return current.copyWith(sizeFade: set(current.sizeFade));
    }
    return current.copyWith(opacityFade: set(current.opacityFade));
  }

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
              brushFloat(
                ctx,
                fieldId: 'sizeFade-start',
                label: 'Start',
                value: settings.sizeFade.start,
                specId: 'sizeFade.start',
                set: (current, next) => updateFade(
                  current,
                  (fade) => fade.copyWith(start: next),
                  sizeFade: true,
                ),
              ),
              brushFloat(
                ctx,
                fieldId: 'sizeFade-end',
                label: 'End',
                value: settings.sizeFade.end,
                specId: 'sizeFade.end',
                set: (current, next) => updateFade(
                  current,
                  (fade) => fade.copyWith(end: next),
                  sizeFade: true,
                ),
              ),
              brushFloat(
                ctx,
                fieldId: 'sizeFade-fadeDistance',
                label: 'Fade Distance',
                value: settings.sizeFade.fadeDistance,
                specId: 'sizeFade.fadeDistance',
                set: (current, next) => updateFade(
                  current,
                  (fade) => fade.copyWith(fadeDistance: next),
                  sizeFade: true,
                ),
              ),
              brushBool(
                ctx,
                fieldId: 'sizeFade-forceFadeOut',
                label: 'Force Fade Out',
                value: settings.sizeFade.forceFadeOut,
                set: (current, next) => updateFade(
                  current,
                  (fade) => fade.copyWith(forceFadeOut: next),
                  sizeFade: true,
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
              brushFloat(
                ctx,
                fieldId: 'opacityFade-start',
                label: 'Start',
                value: settings.opacityFade.start,
                specId: 'opacityFade.start',
                set: (current, next) => updateFade(
                  current,
                  (fade) => fade.copyWith(start: next),
                  sizeFade: false,
                ),
              ),
              brushFloat(
                ctx,
                fieldId: 'opacityFade-end',
                label: 'End',
                value: settings.opacityFade.end,
                specId: 'opacityFade.end',
                set: (current, next) => updateFade(
                  current,
                  (fade) => fade.copyWith(end: next),
                  sizeFade: false,
                ),
              ),
              brushFloat(
                ctx,
                fieldId: 'opacityFade-fadeDistance',
                label: 'Fade Distance',
                value: settings.opacityFade.fadeDistance,
                specId: 'opacityFade.fadeDistance',
                set: (current, next) => updateFade(
                  current,
                  (fade) => fade.copyWith(fadeDistance: next),
                  sizeFade: false,
                ),
              ),
              brushBool(
                ctx,
                fieldId: 'opacityFade-forceFadeOut',
                label: 'Force Fade Out',
                value: settings.opacityFade.forceFadeOut,
                set: (current, next) => updateFade(
                  current,
                  (fade) => fade.copyWith(forceFadeOut: next),
                  sizeFade: false,
                ),
              ),
            ],
          ),
        ),
      ],
    ),
  );
}
