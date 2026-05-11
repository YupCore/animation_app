import 'package:animation_app/features/toolbar/domain/editor_color.dart';

enum ColorSlot { primary, secondary }

class ToolbarColorSnapshot {
  final EditorColor primary;
  final EditorColor secondary;

  const ToolbarColorSnapshot({required this.primary, required this.secondary});
}
