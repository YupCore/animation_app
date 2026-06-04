import 'package:flutter/services.dart';

class EnginePresentationRequest {
  const EnginePresentationRequest({
    required this.requestId,
    required this.compositionId,
    required this.frameIndex,
  });

  final int requestId;
  final int compositionId;
  final int frameIndex;

  static EnginePresentationRequest fromMethodChannelResult(Object? result) {
    final map = _readMap(result, 'setPreviewFrame');
    return EnginePresentationRequest(
      requestId: _readInt(map, 'requestId', 'setPreviewFrame'),
      compositionId: _readInt(map, 'compositionId', 'setPreviewFrame'),
      frameIndex: _readInt(map, 'frameIndex', 'setPreviewFrame'),
    );
  }
}

class EnginePresentationStatus {
  const EnginePresentationStatus({
    required this.previewTargetHz,
    required this.pumpIntervalUs,
    required this.lastRequestedRequestId,
    required this.lastRequestedCompositionId,
    required this.lastRequestedFrameIndex,
    required this.lastPublishedRequestId,
    required this.lastPublishedCompositionId,
    required this.lastPublishedFrameIndex,
    required this.lastPresentedRequestId,
    required this.lastPresentedCompositionId,
    required this.lastPresentedFrameIndex,
    required this.renderTimeUs,
    required this.readbackTimeUs,
    required this.publishTimeUs,
  });

  final int previewTargetHz;
  final int pumpIntervalUs;
  final int lastRequestedRequestId;
  final int lastRequestedCompositionId;
  final int lastRequestedFrameIndex;
  final int lastPublishedRequestId;
  final int lastPublishedCompositionId;
  final int lastPublishedFrameIndex;
  final int lastPresentedRequestId;
  final int lastPresentedCompositionId;
  final int lastPresentedFrameIndex;
  final int renderTimeUs;
  final int readbackTimeUs;
  final int publishTimeUs;

  bool hasPublishedRequest(EnginePresentationRequest request) {
    // requestId is a monotonic counter incremented per setPreviewFrame call.
    // The native side may publish a frame that was not the latest request
    // (because of coalescing under back-pressure) or a frame triggered by
    // needsContinuousRendering with requestId=0. Accept any published
    // request whose id is at least as new as the one we are waiting for.
    return lastPublishedRequestId != 0 &&
        lastPublishedRequestId >= request.requestId &&
        lastPublishedCompositionId == request.compositionId;
  }

  bool hasPresentedRequest(EnginePresentationRequest request) {
    return lastPresentedRequestId != 0 &&
        lastPresentedRequestId >= request.requestId &&
        lastPresentedCompositionId == request.compositionId;
  }

  static EnginePresentationStatus fromMethodChannelResult(Object? result) {
    final map = _readMap(result, 'getPresentationStatus');
    return EnginePresentationStatus(
      previewTargetHz: _readInt(
        map,
        'previewTargetHz',
        'getPresentationStatus',
      ),
      pumpIntervalUs: _readInt(map, 'pumpIntervalUs', 'getPresentationStatus'),
      lastRequestedRequestId: _readInt(
        map,
        'lastRequestedRequestId',
        'getPresentationStatus',
      ),
      lastRequestedCompositionId: _readInt(
        map,
        'lastRequestedCompositionId',
        'getPresentationStatus',
      ),
      lastRequestedFrameIndex: _readInt(
        map,
        'lastRequestedFrameIndex',
        'getPresentationStatus',
      ),
      lastPublishedRequestId: _readInt(
        map,
        'lastPublishedRequestId',
        'getPresentationStatus',
      ),
      lastPublishedCompositionId: _readInt(
        map,
        'lastPublishedCompositionId',
        'getPresentationStatus',
      ),
      lastPublishedFrameIndex: _readInt(
        map,
        'lastPublishedFrameIndex',
        'getPresentationStatus',
      ),
      lastPresentedRequestId: _readInt(
        map,
        'lastPresentedRequestId',
        'getPresentationStatus',
      ),
      lastPresentedCompositionId: _readInt(
        map,
        'lastPresentedCompositionId',
        'getPresentationStatus',
      ),
      lastPresentedFrameIndex: _readInt(
        map,
        'lastPresentedFrameIndex',
        'getPresentationStatus',
      ),
      renderTimeUs: _readInt(map, 'renderTimeUs', 'getPresentationStatus'),
      readbackTimeUs: _readInt(map, 'readbackTimeUs', 'getPresentationStatus'),
      publishTimeUs: _readInt(map, 'publishTimeUs', 'getPresentationStatus'),
    );
  }
}

Map<dynamic, dynamic> _readMap(Object? result, String operation) {
  if (result is! Map) {
    throw PlatformException(
      code: 'ENGINE_INVALID_RESPONSE',
      message: 'Engine $operation response has unexpected shape.',
      details: result,
    );
  }
  return result;
}

int _readInt(Map<dynamic, dynamic> map, String key, String operation) {
  final value = map[key];
  if (value is! int) {
    throw PlatformException(
      code: 'ENGINE_INVALID_RESPONSE',
      message: 'Engine $operation response missing integer $key.',
      details: value,
    );
  }
  return value;
}
