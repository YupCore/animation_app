import 'package:flutter/widgets.dart' as widgets;

double timelineScrollControllerOffset(
  widgets.ScrollController controller, {
  double fallback = 0,
}) {
  if (!controller.hasClients) {
    return fallback;
  }
  return controller.positions.first.pixels;
}

void timelineJumpScrollControllerTo(
  widgets.ScrollController controller,
  double offset,
) {
  if (!controller.hasClients) {
    return;
  }
  final position = controller.positions.first;
  controller.jumpTo(
    offset.clamp(position.minScrollExtent, position.maxScrollExtent).toDouble(),
  );
}
