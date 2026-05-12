import 'dart:convert';
import 'dart:typed_data';

class BinaryReader {
  BinaryReader(Uint8List bytes) : _bytes = bytes;

  final Uint8List _bytes;
  late final ByteData _data = ByteData.sublistView(_bytes);
  int _offset = 0;

  bool get isAtEnd => _offset == _bytes.lengthInBytes;

  int readU8() {
    _require(1);
    final value = _data.getUint8(_offset);
    _offset += 1;
    return value;
  }

  int readU16() {
    _require(2);
    final value = _data.getUint16(_offset, Endian.little);
    _offset += 2;
    return value;
  }

  int readI32() {
    _require(4);
    final value = _data.getInt32(_offset, Endian.little);
    _offset += 4;
    return value;
  }

  int readU32() {
    _require(4);
    final value = _data.getUint32(_offset, Endian.little);
    _offset += 4;
    return value;
  }

  int readI64() {
    _require(8);
    final value = _data.getInt64(_offset, Endian.little);
    _offset += 8;
    return value;
  }

  BigInt readU64() {
    _require(8);
    final lo = _data.getUint32(_offset, Endian.little);
    final hi = _data.getUint32(_offset + 4, Endian.little);
    _offset += 8;
    return (BigInt.from(hi) << 32) | BigInt.from(lo);
  }

  double readF32() {
    _require(4);
    final value = _data.getFloat32(_offset, Endian.little);
    _offset += 4;
    return value;
  }

  double readF64() {
    _require(8);
    final value = _data.getFloat64(_offset, Endian.little);
    _offset += 8;
    return value;
  }

  bool readBoolU8() => readU8() != 0;

  String readStringUtf8() {
    final length = readU32();
    _require(length);
    final start = _offset;
    final end = _offset + length;
    _offset = end;
    return utf8.decode(_bytes.sublist(start, end));
  }

  List<T> readList<T>(T Function() readItem) {
    final length = readU32();
    final result = <T>[];
    for (var i = 0; i < length; i++) {
      result.add(readItem());
    }
    return result;
  }

  void _require(int byteCount) {
    if (_offset + byteCount > _bytes.lengthInBytes) {
      throw FormatException(
        'Binary payload truncated: need $byteCount bytes at offset $_offset, '
        'size=${_bytes.lengthInBytes}.',
      );
    }
  }
}
