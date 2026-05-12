import 'brush_decode.dart';
import 'brush_settings_codec.dart';
import '../binary/binary_reader.dart';
import '../binary/binary_writer.dart';

class BrushColor {
  const BrushColor({
    required this.r,
    required this.g,
    required this.b,
    this.a = 1.0,
  });

  final double r;
  final double g;
  final double b;
  final double a;

  BrushColor copyWith({double? r, double? g, double? b, double? a}) {
    return BrushColor(
      r: r ?? this.r,
      g: g ?? this.g,
      b: b ?? this.b,
      a: a ?? this.a,
    );
  }

  List<double> toList() => [r, g, b, a];

  void writeTo(BinaryWriter writer) {
    writer.writeF32(r);
    writer.writeF32(g);
    writer.writeF32(b);
    writer.writeF32(a);
  }

  factory BrushColor.readFrom(BinaryReader reader) {
    return BrushColor(
      r: reader.readF32(),
      g: reader.readF32(),
      b: reader.readF32(),
      a: reader.readF32(),
    );
  }

  factory BrushColor.fromDynamic(Object? value) {
    if (value is List && value.length >= 3) {
      final r = toDouble(value[0]);
      final g = toDouble(value[1]);
      final b = toDouble(value[2]);
      if (r != null && g != null && b != null) {
        final a = value.length >= 4 ? (toDouble(value[3]) ?? 1.0) : 1.0;
        return BrushColor(r: r, g: g, b: b, a: a);
      }
    }

    final map = asBrushMap(value);
    return BrushColor(
      r: readDouble(map, 'r', 0.0),
      g: readDouble(map, 'g', 0.0),
      b: readDouble(map, 'b', 0.0),
      a: readDouble(map, 'a', 1.0),
    );
  }
}
