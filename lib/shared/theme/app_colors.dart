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
  Color get viewport => _accentSurface(timeline, Colors.black, 0.12);

  // Editor accent and specialized chrome.
  Color get accentBlue => primary;
  Color get editorValueText => const Color(0xFF2EA7FF);
  Color get scrollbarBg => muted;
  Color get scrollbarThumb => mutedForeground;
  Color get scrollbarShadow => background.withValues(alpha: 0.55);
  Color get tooltipBackground => Color.lerp(background, Colors.black, 0.55)!;
  Color get tooltipForeground => Colors.white;
  Color get editorControlSurface => _surface(this, 0.075);
  Color get editorControlSurfaceRaised => _surface(this, 0.105);
  Color get editorControlBorder => _surface(this, 0.28);
  Color get editorControlBorderStrong => _surface(this, 0.42);
  Color get editorSectionSurface => _surface(this, 0.045);
  Color get editorSubsectionSurface => _surface(this, 0.065);
  Color get editorSliderTrack => _surface(this, 0.34);
  Color get editorSliderValue => _surface(this, 0.86);
  Color get editorSliderTrackDisabled => _surface(this, 0.22);
  Color get editorSliderValueDisabled => _surface(this, 0.44);
  Color get editorSliderThumb => foreground;
  Color get editorSwitchTrackActive => _accentSurface(primary, chart1, 0.88);
  Color get editorSwitchTrackInactive => _surface(this, 0.26);
  Color get editorSwitchThumbActive =>
      _accentSurface(primary, foreground, 0.64);
  Color get editorSwitchThumbInactive => _surface(this, 0.72);
  Color get editorCheckboxBackground => editorControlSurfaceRaised;
  Color get editorCheckboxBorder => editorControlBorderStrong;
  Color get editorCheckboxActive => primary;
  Color get editorRadioBackground => editorControlSurfaceRaised;
  Color get editorRadioBorder => editorControlBorderStrong;
  Color get editorRadioActive => primary;

  // Tool palette.
  Color get toolSlot => _surface(this, 0.10);
  Color get toolSelected => _accentSurface(secondary, Colors.white, 0.30);
  Color get toolHovered => _accentSurface(secondary, Colors.white, 0.12);
}
