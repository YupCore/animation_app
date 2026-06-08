import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';

enum ToolPropertiesKind {
  brush,
  smudge,
  blur,
  liquify,
  eraser,
  transform,
  generic,
}

ToolPropertiesKind resolveToolPropertiesKind(
  ToolId tool, {
  bool cursorHasTransformPanel = false,
}) {
  switch (tool) {
    case ToolId.cursor:
      return cursorHasTransformPanel
          ? ToolPropertiesKind.transform
          : ToolPropertiesKind.generic;
    case ToolId.brush:
      return ToolPropertiesKind.brush;
    case ToolId.handMovingRight:
      return ToolPropertiesKind.smudge;
    case ToolId.droplet:
      return ToolPropertiesKind.blur;
    case ToolId.liquify:
      return ToolPropertiesKind.liquify;
    case ToolId.eraser:
      return ToolPropertiesKind.eraser;
    case ToolId.transform:
      return ToolPropertiesKind.transform;
    default:
      return ToolPropertiesKind.generic;
  }
}
