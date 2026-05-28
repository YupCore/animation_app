import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';

enum ToolPropertiesKind { brush, smudge, blur, liquify, eraser, generic }

ToolPropertiesKind resolveToolPropertiesKind(ToolId tool) {
  switch (tool) {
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
    default:
      return ToolPropertiesKind.generic;
  }
}
