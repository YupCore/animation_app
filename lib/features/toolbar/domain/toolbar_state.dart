import 'package:animation_app/features/toolbar/domain/color_state.dart';
import 'package:animation_app/features/toolbar/domain/editor_color.dart';
import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';

class ToolbarState {
  final ToolId selectedTool;
  final EditorColor primary;
  final EditorColor secondary;
  final ColorSlot activeSlot;
  final List<EditorColor> lastUsed;

  const ToolbarState({
    required this.selectedTool,
    required this.primary,
    required this.secondary,
    required this.activeSlot,
    required this.lastUsed,
  });

  factory ToolbarState.initial() {
    return ToolbarState(
      selectedTool: ToolId.transform,
      primary: EditorColor.black,
      secondary: EditorColor.white,
      activeSlot: ColorSlot.primary,
      lastUsed: const [],
    );
  }

  ToolbarColorSnapshot get colorSnapshot =>
      ToolbarColorSnapshot(primary: primary, secondary: secondary);

  ToolbarState copyWith({
    ToolId? selectedTool,
    EditorColor? primary,
    EditorColor? secondary,
    ColorSlot? activeSlot,
    List<EditorColor>? lastUsed,
  }) {
    return ToolbarState(
      selectedTool: selectedTool ?? this.selectedTool,
      primary: primary ?? this.primary,
      secondary: secondary ?? this.secondary,
      activeSlot: activeSlot ?? this.activeSlot,
      lastUsed: lastUsed ?? this.lastUsed,
    );
  }
}
