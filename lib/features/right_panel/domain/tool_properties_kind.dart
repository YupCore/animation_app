import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';

enum ToolPropertiesKind { brush, eraser, generic }

ToolPropertiesKind resolveToolPropertiesKind(ToolId tool) {
  switch (tool) {
    case ToolId.brush:
    case ToolId.handMovingRight:
      return ToolPropertiesKind.brush;
    case ToolId.eraser:
      return ToolPropertiesKind.eraser;
    default:
      return ToolPropertiesKind.generic;
  }
}
