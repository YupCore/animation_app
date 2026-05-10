import 'package:shadcn_flutter/shadcn_flutter.dart';

Color _surface(ColorScheme colors, double amount) =>
    Color.lerp(colors.background, colors.foreground, amount)!;

Color _accentSurface(Color base, Color accent, double amount) =>
    Color.lerp(base, accent, amount)!;

/// Extension on [ColorScheme] for editor-specific color tokens that don't map
/// to standard shadcn semantic tokens.
extension EditorColors on ColorScheme {
  // Panels and surfaces.
  Color get panel => _surface(this, 0.10);
  Color get topBar => _surface(this, 0.16);
  Color get menuItem => _surface(this, 0.14);
  Color get bottomBar => _surface(this, 0.13);
  Color get rightPanelHeader => _surface(this, 0.11);
  Color get rightPanelTabActive => _surface(this, 0.22);
  Color get rightPanelTabInactive => _surface(this, 0.15);
  Color get compBar => _surface(this, 0.10);
  Color get compTab => _surface(this, 0.14);

  // Timeline.
  Color get timeline => _surface(this, 0.07);
  Color get timelineStripe => _surface(this, 0.20);
  Color get workArea => _surface(this, 0.28);
  Color get tracksHeader => _surface(this, 0.12);
  Color get trackNames => _surface(this, 0.14);
  Color get trackItem => _surface(this, 0.16);
  Color get timelineClip => mutedForeground;
  Color get iconSlot => _surface(this, 0.11);

  // Viewport.
  Color get viewport => _accentSurface(background, chart1, 0.42);

  // Editor accent and specialized chrome.
  Color get accentBlue => primary;
  Color get scrollbarBg => muted;
  Color get scrollbarThumb => mutedForeground;
  Color get scrollbarShadow => background.withValues(alpha: 0.55);
  Color get tooltipBackground => Color.lerp(background, Colors.black, 0.55)!;

  // Tool palette.
  Color get toolSlot => _surface(this, 0.10);
  Color get toolSelected => _accentSurface(secondary, Colors.white, 0.30);
  Color get toolHovered => _accentSurface(secondary, Colors.white, 0.12);
}
