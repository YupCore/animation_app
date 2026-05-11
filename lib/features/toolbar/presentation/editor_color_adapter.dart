import 'package:animation_app/features/toolbar/domain/editor_color.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

extension EditorColorUiAdapter on EditorColor {
  ColorDerivative toColorDerivative() {
    return ColorDerivative.fromColor(Color(argb));
  }
}

extension ColorDerivativeUiAdapter on ColorDerivative {
  EditorColor toEditorColor() {
    return EditorColor(toColor().toARGB32());
  }
}
