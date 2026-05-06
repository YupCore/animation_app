import 'package:shadcn_flutter/shadcn_flutter.dart';

enum ColorSlot { primary, secondary }

@immutable
class ToolbarColorSnapshot {
  final ColorDerivative primary;
  final ColorDerivative secondary;

  const ToolbarColorSnapshot({required this.primary, required this.secondary});
}

