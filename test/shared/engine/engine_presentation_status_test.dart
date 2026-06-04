import 'package:animation_app/shared/engine/engine_presentation_status.dart';
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  group('EnginePresentationEvent', () {
    test('parses native presentation event payload', () {
      final event = EnginePresentationEvent.fromEvent(<String, Object>{
        'compositionId': 1,
        'frameIndex': 12,
        'renderTimeUs': 1200,
        'readbackTimeUs': 300,
        'publishTimeUs': 40,
        'contentRendered': true,
        'reason': 'published',
      });

      expect(event.compositionId, 1);
      expect(event.frameIndex, 12);
      expect(event.renderTimeUs, 1200);
      expect(event.readbackTimeUs, 300);
      expect(event.publishTimeUs, 40);
      expect(event.contentRendered, isTrue);
      expect(event.reason, 'published');
    });

    test('rejects malformed event payloads', () {
      expect(
        () => EnginePresentationEvent.fromEvent(<String, Object>{
          'compositionId': 1,
        }),
        throwsA(isA<PlatformException>()),
      );
    });
  });
}
