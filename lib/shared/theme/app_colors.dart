import 'package:shadcn_flutter/shadcn_flutter.dart';

Color _surface(ColorScheme colors, double amount) =>
    Color.lerp(colors.background, colors.foreground, amount)!;

Color _accentSurface(Color base, Color accent, double amount) =>
    Color.lerp(base, accent, amount)!;

/// Extension on [ColorScheme] for editor-specific color tokens that don't map
/// to standard shadcn semantic tokens.
extension EditorColors on ColorScheme {
  // Panels and surfaces.
  Color get panel => _surface(this, 0.08);
  Color get topBar => _surface(this, 0.12);
  Color get menuItem => secondary;
  Color get bottomBar => muted;
  Color get rightPanelHeader => background;
  Color get rightPanelTabActive => _surface(this, 0.18);
  Color get rightPanelTabInactive => secondary;
  Color get compBar => background;
  Color get compTab => secondary;

  // Timeline.
  Color get timeline => background;
  Color get timelineStripe => _surface(this, 0.16);
  Color get workArea => _surface(this, 0.24);
  Color get tracksHeader => _surface(this, 0.06);
  Color get trackNames => secondary;
  Color get trackItem => _surface(this, 0.10);
  Color get timelineClip => mutedForeground;
  Color get iconSlot => background;

  // Viewport.
  Color get viewport => _accentSurface(background, chart1, 0.5);

  // Editor accent and specialized chrome.
  Color get accentBlue => primary;
  Color get scrollbarBg => muted;
  Color get scrollbarThumb => mutedForeground;
  Color get scrollbarShadow => background.withValues(alpha: 0.55);

  // Tool palette.
  Color get toolSlot => background;
  Color get toolSelected => _accentSurface(secondary, Colors.white, 0.25);
  Color get toolHovered => _accentSurface(secondary, Colors.white, 0.08);
}
