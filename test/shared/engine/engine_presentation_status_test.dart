import 'package:animation_app/shared/engine/engine_presentation_status.dart';
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  group('EnginePresentationRequest', () {
    test('fromMethodChannelResult parses the requestId composition frame tuple', () {
      final request = EnginePresentationRequest.fromMethodChannelResult(<String, Object>{
        'statusCode': 0,
        'requestId': 42,
        'compositionId': 1,
        'frameIndex': 12,
      });
      expect(request.requestId, 42);
      expect(request.compositionId, 1);
      expect(request.frameIndex, 12);
    });

    test('fromMethodChannelResult throws on a non-map result', () {
      Object? badResult = 'not a map';
      expect(
        () => EnginePresentationRequest.fromMethodChannelResult(badResult),
        throwsA(isA<PlatformException>()),
      );
    });

    test('fromMethodChannelResult throws on a missing field', () {
      expect(
        () => EnginePresentationRequest.fromMethodChannelResult(<String, Object>{
          'statusCode': 0,
          'requestId': 42,
          // missing compositionId and frameIndex
        }),
        throwsA(isA<PlatformException>()),
      );
    });
  });

  group('EnginePresentationStatus.hasPublishedRequest', () {
    // Build a status with a published request whose requestId is the
    // floor. The playback code uses hasPublishedRequest to decide if
    // the pending request is "old enough" to consider done.
    EnginePresentationStatus build({
      int publishedRequestId = 0,
      int publishedCompositionId = 0,
      int requestedRequestId = 0,
      int requestedCompositionId = 0,
    }) {
      return EnginePresentationStatus(
        previewTargetHz: 60,
        pumpIntervalUs: 16666,
        lastRequestedRequestId: requestedRequestId,
        lastRequestedCompositionId: requestedCompositionId,
        lastRequestedFrameIndex: 0,
        lastPublishedRequestId: publishedRequestId,
        lastPublishedCompositionId: publishedCompositionId,
        lastPublishedFrameIndex: 0,
        lastPresentedRequestId: publishedRequestId,
        lastPresentedCompositionId: publishedCompositionId,
        lastPresentedFrameIndex: 0,
        renderTimeUs: 0,
        readbackTimeUs: 0,
        publishTimeUs: 0,
      );
    }

    test('returns false when no request has been published yet', () {
      const request = EnginePresentationRequest(
        requestId: 1,
        compositionId: 1,
        frameIndex: 0,
      );
      final status = build(
        publishedRequestId: 0,
        publishedCompositionId: 1,
        requestedRequestId: 1,
        requestedCompositionId: 1,
      );
      expect(status.hasPublishedRequest(request), isFalse);
    });

    test('returns false when published request is for a different composition', () {
      const request = EnginePresentationRequest(
        requestId: 5,
        compositionId: 1,
        frameIndex: 0,
      );
      final status = build(
        publishedRequestId: 5,
        publishedCompositionId: 99,
        requestedRequestId: 5,
        requestedCompositionId: 1,
      );
      expect(status.hasPublishedRequest(request), isFalse);
    });

    test('returns true when a newer request has been published', () {
      // After the fire-and-forget setPreviewFrame change, the engine
      // thread may skip intermediate requests (multiple in-flight
      // previews coalesce to the last one). The Dart side still
      // needs to mark its own pending request as satisfied if the
      // engine has moved past it. This is the case the new code
      // path relies on.
      const request = EnginePresentationRequest(
        requestId: 4,
        compositionId: 1,
        frameIndex: 0,
      );
      final status = build(
        publishedRequestId: 5,
        publishedCompositionId: 1,
        requestedRequestId: 4,
        requestedCompositionId: 1,
      );
      expect(status.hasPublishedRequest(request), isTrue);
    });

    test('returns true when the exact request has been published', () {
      const request = EnginePresentationRequest(
        requestId: 4,
        compositionId: 1,
        frameIndex: 0,
      );
      final status = build(
        publishedRequestId: 4,
        publishedCompositionId: 1,
        requestedRequestId: 4,
        requestedCompositionId: 1,
      );
      expect(status.hasPublishedRequest(request), isTrue);
    });
  });

  group('EnginePresentationStatus.hasPresentedRequest', () {
    EnginePresentationStatus build({
      int presentedRequestId = 0,
      int presentedCompositionId = 0,
    }) {
      return EnginePresentationStatus(
        previewTargetHz: 60,
        pumpIntervalUs: 16666,
        lastRequestedRequestId: 0,
        lastRequestedCompositionId: 0,
        lastRequestedFrameIndex: 0,
        lastPublishedRequestId: 0,
        lastPublishedCompositionId: 0,
        lastPublishedFrameIndex: 0,
        lastPresentedRequestId: presentedRequestId,
        lastPresentedCompositionId: presentedCompositionId,
        lastPresentedFrameIndex: 0,
        renderTimeUs: 0,
        readbackTimeUs: 0,
        publishTimeUs: 0,
      );
    }

    test('returns true when a newer request has been presented to Flutter', () {
      const request = EnginePresentationRequest(
        requestId: 4,
        compositionId: 1,
        frameIndex: 0,
      );
      final status = build(
        presentedRequestId: 5,
        presentedCompositionId: 1,
      );
      expect(status.hasPresentedRequest(request), isTrue);
    });

    test('returns false when no presentation has occurred yet', () {
      const request = EnginePresentationRequest(
        requestId: 1,
        compositionId: 1,
        frameIndex: 0,
      );
      final status = build();
      expect(status.hasPresentedRequest(request), isFalse);
    });
  });
}
