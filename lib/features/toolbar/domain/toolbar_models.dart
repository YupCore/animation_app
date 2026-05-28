import 'package:animation_app/shared/theme/icons.dart';

enum ToolId {
  cursor,
  transform,
  crop,
  brush,
  penTool,
  eraser,
  colorPicker,
  paintBucket,
  gradientRect,
  shapeRect,
  textLetter,
  lasso,
  selectArea,
  magnifyingGlass,
  droplet,
  liquify,
  handMovingRight,
  lightbulb,
  skeleton,
  ruler,
}

class ToolDefinition {
  final ToolId id;
  final String asset;
  final String tooltip;
  final bool preserveIconColors;

  const ToolDefinition({
    required this.id,
    required this.asset,
    required this.tooltip,
    this.preserveIconColors = false,
  });
}

const toolbarTools = <ToolDefinition>[
  ToolDefinition(
    id: ToolId.cursor,
    asset: CustomIcon.cursor,
    tooltip: 'Selection',
  ),
  ToolDefinition(
    id: ToolId.transform,
    asset: CustomIcon.transform,
    tooltip: 'Transform',
  ),
  ToolDefinition(id: ToolId.crop, asset: CustomIcon.crop, tooltip: 'Crop'),
  ToolDefinition(id: ToolId.brush, asset: CustomIcon.brush, tooltip: 'Paint'),
  ToolDefinition(id: ToolId.penTool, asset: CustomIcon.penTool, tooltip: 'Pen'),
  ToolDefinition(
    id: ToolId.eraser,
    asset: CustomIcon.eraser,
    tooltip: 'Eraser',
  ),
  ToolDefinition(
    id: ToolId.colorPicker,
    asset: CustomIcon.colorPicker,
    tooltip: 'Color Picker',
  ),
  ToolDefinition(
    id: ToolId.paintBucket,
    asset: CustomIcon.paintBucket,
    tooltip: 'Fill Bucket',
  ),
  ToolDefinition(
    id: ToolId.gradientRect,
    asset: CustomIcon.gradientRect,
    tooltip: 'Gradient',
    preserveIconColors: true,
  ),
  ToolDefinition(
    id: ToolId.shapeRect,
    asset: CustomIcon.shapeRect,
    tooltip: 'Shapes',
  ),
  ToolDefinition(
    id: ToolId.textLetter,
    asset: CustomIcon.textLetter,
    tooltip: 'Text',
  ),
  ToolDefinition(id: ToolId.lasso, asset: CustomIcon.lasso, tooltip: 'Lasso'),
  ToolDefinition(
    id: ToolId.selectArea,
    asset: CustomIcon.selectArea,
    tooltip: 'Area Select',
  ),
  ToolDefinition(
    id: ToolId.magnifyingGlass,
    asset: CustomIcon.magnifyingGlass,
    tooltip: 'Zoom',
  ),
  ToolDefinition(
    id: ToolId.droplet,
    asset: CustomIcon.droplet,
    tooltip: 'Blur',
  ),
  ToolDefinition(
    id: ToolId.liquify,
    asset: CustomIcon.liquify,
    tooltip: 'Liquify',
  ),
  ToolDefinition(
    id: ToolId.handMovingRight,
    asset: CustomIcon.handMovingRight,
    tooltip: 'Smudge',
  ),
  ToolDefinition(
    id: ToolId.lightbulb,
    asset: CustomIcon.lightbulb,
    tooltip: 'Auto-Lighting',
  ),
  ToolDefinition(
    id: ToolId.skeleton,
    asset: CustomIcon.skeleton,
    tooltip: 'Skeletal Mesh',
  ),
  ToolDefinition(id: ToolId.ruler, asset: CustomIcon.ruler, tooltip: 'Ruler'),
];
