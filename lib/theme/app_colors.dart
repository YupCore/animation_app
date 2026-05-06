import 'package:shadcn_flutter/shadcn_flutter.dart';

/// Extension on [ColorScheme] for editor-specific color tokens that don't map
/// to standard shadcn semantic tokens.
extension EditorColors on ColorScheme {
  // Panels and surfaces.
  Color get panel => muted;
  Color get topBar => secondary;
  Color get bottomBar => secondary;
  Color get mediaHeader => background;
  Color get compBar => background;

  // Timeline.
  Color get timeline => background;
  Color get timelineStripe => muted;
  Color get workArea => mutedForeground.withValues(alpha: 0.55);
  Color get tracksHeader => card;
  Color get trackNames => secondary;
  Color get trackItem => muted;
  Color get timelineClip => mutedForeground;
  Color get iconSlot => background;

  // Viewport.
  Color get viewport => const Color(0xFF1C3A70);

  // Editor accent and specialized chrome.
  Color get accentBlue => primary;
  Color get scrollbarBg => mutedForeground;
  Color get scrollbarThumb => muted;
  Color get scrollbarShadow => background.withValues(alpha: 0.55);

  // Tool palette.
  Color get toolSelected => accent;
  Color get toolHovered => muted;
}
