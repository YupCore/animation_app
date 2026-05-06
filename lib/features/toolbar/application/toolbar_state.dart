import 'package:animation_app/features/toolbar/application/color_state.dart';
import 'package:animation_app/features/toolbar/application/toolbar_models.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class ToolbarState {
  final ToolId selectedTool;
  final ColorDerivative primary;
  final ColorDerivative secondary;
  final ColorSlot activeSlot;
  final List<ColorDerivative> lastUsed;

  const ToolbarState({
    required this.selectedTool,
    required this.primary,
    required this.secondary,
    required this.activeSlot,
    required this.lastUsed,
  });

  factory ToolbarState.initial() {
    return ToolbarState(
      selectedTool: ToolId.cursor,
      primary: ColorDerivative.fromColor(Colors.black),
      secondary: ColorDerivative.fromColor(Colors.white),
      activeSlot: ColorSlot.primary,
      lastUsed: const [],
    );
  }

  ToolbarColorSnapshot get colorSnapshot =>
      ToolbarColorSnapshot(primary: primary, secondary: secondary);

  ToolbarState copyWith({
    ToolId? selectedTool,
    ColorDerivative? primary,
    ColorDerivative? secondary,
    ColorSlot? activeSlot,
    List<ColorDerivative>? lastUsed,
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
