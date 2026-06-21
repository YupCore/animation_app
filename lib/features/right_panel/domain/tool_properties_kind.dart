import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';

enum ToolPropertiesKind {
  empty,
  brush,
  smudge,
  blur,
  liquify,
  eraser,
  fill,
  transform,
  generic,
}

ToolPropertiesKind resolveToolPropertiesKind(ToolId tool) {
  switch (tool) {
    case ToolId.cursor:
      return ToolPropertiesKind.empty;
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
    case ToolId.paintBucket:
      return ToolPropertiesKind.fill;
    case ToolId.transform:
      return ToolPropertiesKind.transform;
    default:
      return ToolPropertiesKind.generic;
  }
}
