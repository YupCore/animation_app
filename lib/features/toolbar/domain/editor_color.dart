class EditorColor {
  const EditorColor(this.argb);

  final int argb;

  static const black = EditorColor(0xFF000000);
  static const white = EditorColor(0xFFFFFFFF);

  int get alpha8 => (argb >> 24) & 0xFF;
  int get red8 => (argb >> 16) & 0xFF;
  int get green8 => (argb >> 8) & 0xFF;
  int get blue8 => argb & 0xFF;

  @override
  bool operator ==(Object other) =>
      identical(this, other) || other is EditorColor && other.argb == argb;

  @override
  int get hashCode => argb.hashCode;
}
