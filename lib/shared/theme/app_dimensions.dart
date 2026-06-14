class AppDims {
  AppDims._();

  // Core control sizing.
  static const double toolSize = 40;
  static const double iconSm = 18;
  static const double radius = 4;
  static const double radiusSm = 2;

  // Shell layout.
  static const double topBarHeight = 45;
  static const double shellBottomBarHeight = 34;

  // Shell tabs.
  static const double dividerAreaThickness = 2;
  static const double dividerThickness = 1;
  static const double dividerHighlightThickness = 3;
  static const double dividerInvisibleThickness = 4;

  // Sidebars and panes.
  static const double toolbarWidth = 150;
  static const double rightPanelSidebarWidth = 500;
  static const double timelinePanelHeight = 256 + shellBottomBarHeight;
  static const double timelineTrackNamesWidth = 444;

  // Header/tab bars.
  static const double editorTabBarHeight = 33;
  static const double rightPanelTabHeight = 28;
  static const double compositionTabHeight = 25;
  static const double compositionTabMinWidth = 96;

  // Spacing scale.
  static const double gapSm = 5;
  static const double gapMd = 6;
  static const double gapLg = 8;
  static const double gapXl = 10;
  static const double sectionGap = 13;

  // Shared paddings.
  static const double panelPad = 5;
  static const double panelPadMd = 7;
  static const double panelPadLg = 12;

  // Timeline.
  static const double timelineIconInner = 14;
  static const double timelineCommandBarHeight = 36;
  static const double timelineTrackRowHeight = 20;
  static const double timelineTransformTreeRowHeight = 19;
  static const double timelineTrackHeaderHeight = 20;
  static const double timelineTimecodeHeight = 42;
  static const double timelineNavigatorHeight = 18;
  static const double timelineFooterHeight = shellBottomBarHeight;
  static const double timelineIconSlotHeight = 16;
  static const double timelineBlendModeWidth = 112;
  static const double timelineFrameStartGutter = 12;
  static const double timelineGraphYAxisWidth = 36;

  /// Fraction of the visible Y range a single wheel notch pans in the
  /// graph editor. The full formula also multiplies by the current
  /// range span, so a notch covers proportionally less value space when
  /// the user is zoomed in and more when they are zoomed out — the
  /// *visible* speed stays roughly constant across zoom levels.
  static const double graphYScrollFactor = 0.15;
}
