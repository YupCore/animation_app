/// Represents a brush color with RGBA components.
class BrushColor {
  final double r;
  final double g;
  final double b;
  final double a;

  const BrushColor({
    required this.r,
    required this.g,
    required this.b,
    this.a = 1.0,
  });

  BrushColor copyWith({double? r, double? g, double? b, double? a}) => BrushColor(
        r: r ?? this.r,
        g: g ?? this.g,
        b: b ?? this.b,
        a: a ?? this.a,
      );

  Map<String, dynamic> toMap() => {
        'r': r,
        'g': g,
        'b': b,
        'a': a,
      };

  factory BrushColor.fromMap(Map<String, dynamic> map) => BrushColor(
        r: (map['r'] as num?)?.toDouble() ?? 0.0,
        g: (map['g'] as num?)?.toDouble() ?? 0.0,
        b: (map['b'] as num?)?.toDouble() ?? 0.0,
        a: (map['a'] as num?)?.toDouble() ?? 1.0,
      );
}

/// Parameter source for dynamic brush parameters.
enum InputSource {
  constant(0),
  pressure(1),
  speed(2),
  tilt(3),
  random(4);

  const InputSource(this.value);
  final int value;
}

/// Parameter settings for dynamic brush properties.
class ParameterSettings {
  final double baseValue;
  final InputSource source;
  final double minFactor;

  const ParameterSettings({
    required this.baseValue,
    this.source = InputSource.constant,
    this.minFactor = 0.0,
  });

  ParameterSettings copyWith({
    double? baseValue,
    InputSource? source,
    double? minFactor,
  }) =>
      ParameterSettings(
        baseValue: baseValue ?? this.baseValue,
        source: source ?? this.source,
        minFactor: minFactor ?? this.minFactor,
      );

  Map<String, dynamic> toMap() => {
        'baseValue': baseValue,
        'source': source.value,
        'minFactor': minFactor,
      };

  factory ParameterSettings.fromMap(Map<String, dynamic> map) => ParameterSettings(
        baseValue: (map['baseValue'] as num?)?.toDouble() ?? 0.0,
        source: InputSource.values[(map['source'] as int?) ?? 0],
        minFactor: (map['minFactor'] as num?)?.toDouble() ?? 0.0,
      );
}

/// Complete brush settings for painting operations.
///
/// This is a Dart-side model that serializes to MessagePack for communication
/// with the native engine.
class BrushSettings {
  final String name;
  final BrushColor color;
  final ParameterSettings size;
  final ParameterSettings opacity;
  final ParameterSettings flow;
  final ParameterSettings hardness;
  final ParameterSettings sharpness;
  final ParameterSettings spacing;
  final ParameterSettings ratio;
  final double sharpnessThreshold;
  final double angle;
  final double smoothing;

  const BrushSettings({
    this.name = 'Default Brush',
    this.color = const BrushColor(r: 0.0, g: 0.0, b: 0.0, a: 1.0),
    this.size = const ParameterSettings(baseValue: 20.0, source: InputSource.pressure),
    this.opacity = const ParameterSettings(baseValue: 1.0),
    this.flow = const ParameterSettings(baseValue: 1.0),
    this.hardness = const ParameterSettings(baseValue: 1.0),
    this.sharpness = const ParameterSettings(baseValue: 8.0),
    this.spacing = const ParameterSettings(baseValue: 0.1),
    this.ratio = const ParameterSettings(baseValue: 1.0),
    this.sharpnessThreshold = 0.0,
    this.angle = 0.0,
    this.smoothing = 0.0,
  });

  BrushSettings copyWith({
    String? name,
    BrushColor? color,
    ParameterSettings? size,
    ParameterSettings? opacity,
    ParameterSettings? flow,
    ParameterSettings? hardness,
    ParameterSettings? sharpness,
    ParameterSettings? spacing,
    ParameterSettings? ratio,
    double? sharpnessThreshold,
    double? angle,
    double? smoothing,
  }) =>
      BrushSettings(
        name: name ?? this.name,
        color: color ?? this.color,
        size: size ?? this.size,
        opacity: opacity ?? this.opacity,
        flow: flow ?? this.flow,
        hardness: hardness ?? this.hardness,
        sharpness: sharpness ?? this.sharpness,
        spacing: spacing ?? this.spacing,
        ratio: ratio ?? this.ratio,
        sharpnessThreshold: sharpnessThreshold ?? this.sharpnessThreshold,
        angle: angle ?? this.angle,
        smoothing: smoothing ?? this.smoothing,
      );

  Map<String, dynamic> toMap() => {
        'name': name,
        'color': color.toMap(),
        'size': size.toMap(),
        'opacity': opacity.toMap(),
        'flow': flow.toMap(),
        'hardness': hardness.toMap(),
        'sharpness': sharpness.toMap(),
        'spacing': spacing.toMap(),
        'ratio': ratio.toMap(),
        'sharpnessThreshold': sharpnessThreshold,
        'angle': angle,
        'smoothing': smoothing,
      };

  factory BrushSettings.fromMap(Map<String, dynamic> map) => BrushSettings(
        name: map['name'] as String? ?? 'Default Brush',
        color: BrushColor.fromMap(
            Map<String, dynamic>.from(map['color'] as Map? ?? {})),
        size: ParameterSettings.fromMap(
            Map<String, dynamic>.from(map['size'] as Map? ?? {})),
        opacity: ParameterSettings.fromMap(
            Map<String, dynamic>.from(map['opacity'] as Map? ?? {})),
        flow: ParameterSettings.fromMap(
            Map<String, dynamic>.from(map['flow'] as Map? ?? {})),
        hardness: ParameterSettings.fromMap(
            Map<String, dynamic>.from(map['hardness'] as Map? ?? {})),
        sharpness: ParameterSettings.fromMap(
            Map<String, dynamic>.from(map['sharpness'] as Map? ?? {})),
        spacing: ParameterSettings.fromMap(
            Map<String, dynamic>.from(map['spacing'] as Map? ?? {})),
        ratio: ParameterSettings.fromMap(
            Map<String, dynamic>.from(map['ratio'] as Map? ?? {})),
        sharpnessThreshold: (map['sharpnessThreshold'] as num?)?.toDouble() ?? 0.0,
        angle: (map['angle'] as num?)?.toDouble() ?? 0.0,
        smoothing: (map['smoothing'] as num?)?.toDouble() ?? 0.0,
      );

  /// Creates a default brush settings instance.
  factory BrushSettings.defaults() => const BrushSettings();
}