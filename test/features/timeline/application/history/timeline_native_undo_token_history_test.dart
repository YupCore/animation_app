import 'dart:typed_data';

import 'package:animation_app/features/timeline/application/history/timeline_native_undo_token_history.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  group('releaseNativeUndoTokenBestEffort', () {
    test('returns immediately when the token is null', () {
      final fakeEngine = _FakeEngineService();
      releaseNativeUndoTokenBestEffort(fakeEngine, null);
      expect(fakeEngine.releaseCalls, isEmpty);
    });

    test('returns immediately when the token is empty', () {
      final fakeEngine = _FakeEngineService();
      releaseNativeUndoTokenBestEffort(fakeEngine, Uint8List(0));
      expect(fakeEngine.releaseCalls, isEmpty);
    });

    test('forwards a non-empty token to the engine service', () async {
      final fakeEngine = _FakeEngineService();
      final token = Uint8List.fromList(<int>[1, 2, 3]);
      releaseNativeUndoTokenBestEffort(fakeEngine, token);
      // Yield so the unawaited future inside the helper completes.
      await Future<void>.delayed(Duration.zero);
      expect(fakeEngine.releaseCalls, hasLength(1));
      expect(fakeEngine.releaseCalls.single, <int>[1, 2, 3]);
    });

    test('swallows a future failure from the engine', () async {
      final fakeEngine = _FakeEngineService(throwOnRelease: true);
      final token = Uint8List.fromList(<int>[4, 5, 6]);
      releaseNativeUndoTokenBestEffort(fakeEngine, token);
      // No exception escapes even though the engine throws.
      await Future<void>.delayed(Duration.zero);
      expect(fakeEngine.releaseCalls, hasLength(1));
    });
  });
}

class _FakeEngineService extends EngineService {
  final List<List<int>> releaseCalls = [];
  final bool throwOnRelease;

  _FakeEngineService({this.throwOnRelease = false});

  @override
  Future<void> releaseNativeUndoToken(Uint8List token) async {
    releaseCalls.add(List<int>.from(token));
    if (throwOnRelease) {
      throw StateError('release rejected');
    }
  }
}
