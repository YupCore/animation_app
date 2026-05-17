import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_panel_section_descriptor.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/color_dynamics_mixing_section.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/general_section.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/masking_section.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/precision_airbrush_section.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/rotation_scatter_mirror_section.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/smudge_section.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/stroke_fade_section.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/tip_shape_section.dart';

const List<BrushPanelSectionDescriptor> brushPanelSections = [
  generalBrushSection,
  tipShapeBrushSection,
  rotationScatterMirrorBrushSection,
  strokeFadeBrushSection,
  colorDynamicsMixingBrushSection,
  smudgeBrushSection,
  maskingBrushSection,
  precisionAirbrushBrushSection,
];
