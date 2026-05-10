import 'dart:math' as math;

import 'package:flutter/widgets.dart';

class EditorScale {
  EditorScale._();

  static const Size baseline = Size(1920, 1080);
  static const double minScale = 0.75;

  static double fromSize(Size size) {
    if (size.width <= 0 || size.height <= 0) {
      return 1.0;
    }
    final widthScale = size.width / baseline.width;
    final heightScale = size.height / baseline.height;
    return math.min(1.0, math.max(minScale, math.min(widthScale, heightScale)));
  }
}
