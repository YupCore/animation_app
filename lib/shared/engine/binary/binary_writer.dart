import 'dart:convert';
import 'dart:typed_data';

class BinaryWriter {
  final BytesBuilder _builder = BytesBuilder(copy: false);

  void writeU8(int value) {
    _rangeCheck(value, 0, 0xFF, 'u8');
    _builder.addByte(value);
  }

  void writeU16(int value) {
    _rangeCheck(value, 0, 0xFFFF, 'u16');
    final data = ByteData(2)..setUint16(0, value, Endian.little);
    _builder.add(data.buffer.asUint8List());
  }

  void writeI32(int value) {
    _rangeCheck(value, -0x80000000, 0x7FFFFFFF, 'i32');
    final data = ByteData(4)..setInt32(0, value, Endian.little);
    _builder.add(data.buffer.asUint8List());
  }

  void writeU32(int value) {
    _rangeCheck(value, 0, 0xFFFFFFFF, 'u32');
    final data = ByteData(4)..setUint32(0, value, Endian.little);
    _builder.add(data.buffer.asUint8List());
  }

  void writeI64(int value) {
    final data = ByteData(8)..setInt64(0, value, Endian.little);
    _builder.add(data.buffer.asUint8List());
  }

  void writeU64(BigInt value) {
    if (value < BigInt.zero || value > _maxU64) {
      throw ArgumentError.value(value, 'value', 'u64 out of range');
    }
    final lo = (value & BigInt.from(0xFFFFFFFF)).toInt();
    final hi = (value >> 32).toInt();
    final data = ByteData(8)
      ..setUint32(0, lo, Endian.little)
      ..setUint32(4, hi, Endian.little);
    _builder.add(data.buffer.asUint8List());
  }

  void writeF32(double value) {
    final data = ByteData(4)..setFloat32(0, value, Endian.little);
    _builder.add(data.buffer.asUint8List());
  }

  void writeF64(double value) {
    final data = ByteData(8)..setFloat64(0, value, Endian.little);
    _builder.add(data.buffer.asUint8List());
  }

  void writeBoolU8(bool value) => writeU8(value ? 1 : 0);

  void writeStringUtf8(String value) {
    final bytes = utf8.encode(value);
    writeU32(bytes.length);
    _builder.add(bytes);
  }

  void writeList<T>(Iterable<T> values, void Function(T value) writeItem) {
    final list = values is List<T> ? values : values.toList(growable: false);
    writeU32(list.length);
    for (final value in list) {
      writeItem(value);
    }
  }

  Uint8List toBytes() => _builder.takeBytes();

  static final BigInt _maxU64 = (BigInt.one << 64) - BigInt.one;

  static void _rangeCheck(int value, int min, int max, String kind) {
    if (value < min || value > max) {
      throw RangeError.value(value, 'value', '$kind out of range');
    }
  }
}
