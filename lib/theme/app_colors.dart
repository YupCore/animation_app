import 'package:shadcn_flutter/shadcn_flutter.dart';

/// Extension on [ColorScheme] for editor-specific color tokens that don't map
/// to standard shadcn semantic tokens.
extension EditorColors on ColorScheme {
  // Panels and surfaces.
  Color get panel => const Color(0xFF2D2D2D);
  Color get topBar => const Color(0xFF4B4B4B);
  Color get menuItem => const Color(0xFF616161);
  Color get bottomBar => const Color(0xFF7E7E7E);
  Color get mediaHeader => const Color(0xFF151515);
  Color get mediaTabActive => const Color(0xFFA7A7A7);
  Color get mediaTabInactive => const Color(0xFF505050);
  Color get compBar => const Color(0xFF000000);
  Color get compTab => const Color(0xFF828282);

  // Timeline.
  Color get timeline => const Color(0xFF000000);
  Color get timelineStripe => const Color(0xFF717171);
  Color get workArea => const Color(0xFF8C8C8C);
  Color get tracksHeader => const Color(0xFF2A2A2A);
  Color get trackNames => const Color(0xFF555555);
  Color get trackItem => const Color(0xFF454545);
  Color get timelineClip => const Color(0xFFD9D9D9);
  Color get iconSlot => const Color(0xFF0F0F0F);

  // Viewport.
  Color get viewport => const Color(0xFF1C3A70);

  // Editor accent and specialized chrome.
  Color get accentBlue => const Color(0xFF008CFF);
  Color get scrollbarBg => const Color(0xFFD9D9D9);
  Color get scrollbarThumb => const Color(0xFF4A4A4A);
  Color get scrollbarShadow => const Color(0x73000000);

  // Tool palette.
  Color get toolSlot => const Color(0xFF1F1F1F);
  Color get toolSelected => const Color(0xFF5C5C5C);
  Color get toolHovered => const Color(0xFF484848);
}
