import 'dart:io';

import 'package:flutter_test/flutter_test.dart';
import 'package:path/path.dart' as p;

const String _testTempRootSegment = '.dart_tool/test_tmp';

String? _testTempRootAbsolute;

Future<Directory> _ensureTestTempRoot() async {
  final cached = _testTempRootAbsolute;
  if (cached != null) {
    final dir = Directory(cached);
    if (!await dir.exists()) {
      await dir.create(recursive: true);
    }
    return dir;
  }
  final base = Directory.current.absolute.path;
  final absolute = p.join(base, _testTempRootSegment);
  final dir = Directory(absolute);
  if (!await dir.exists()) {
    await dir.create(recursive: true);
  }
  _testTempRootAbsolute = absolute;
  return dir;
}

Future<Directory> createLocalTempDir(String prefix) async {
  final root = await _ensureTestTempRoot();
  final dir = await root.createTemp(prefix);
  addTearDown(() => dir.delete(recursive: true));
  return dir;
}

String localTempPath(Directory dir, String relative) {
  return p.join(dir.path, relative);
}
