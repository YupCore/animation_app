import 'dart:async';

import 'package:animation_app/shared/engine/engine_frame_library.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:flutter/foundation.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

final projectFrameLibraryProvider = FutureProvider<EngineFrameLibrarySnapshot?>(
  (ref) async {
    final project = ref.watch(
      engineServiceProvider.select((state) => state.projectSnapshot),
    );
    if (project == null) {
      return null;
    }
    return ref.read(engineServiceProvider.notifier).getProjectFrameLibrary();
  },
);

final rasterThumbnailContentEpochProvider = StreamProvider.autoDispose<int>((
  ref,
) async* {
  final service = ref.read(engineServiceProvider.notifier);
  var epoch = 0;
  yield epoch;
  await for (final event in service.presentationEvents) {
    if (!event.contentRendered) {
      continue;
    }
    epoch += 1;
    yield epoch;
  }
});

class RasterPayloadThumbnailProviderKey {
  const RasterPayloadThumbnailProviderKey({
    required this.payloadId,
    required this.outputSize,
    required this.contentEpoch,
  });

  final int payloadId;
  final int outputSize;
  final int contentEpoch;

  @override
  bool operator ==(Object other) {
    return other is RasterPayloadThumbnailProviderKey &&
        other.payloadId == payloadId &&
        other.outputSize == outputSize &&
        other.contentEpoch == contentEpoch;
  }

  @override
  int get hashCode => Object.hash(payloadId, outputSize, contentEpoch);
}

final rasterPayloadThumbnailProvider = FutureProvider.autoDispose
    .family<
      EngineRasterPayloadThumbnailHandle,
      RasterPayloadThumbnailProviderKey
    >((ref, key) async {
      final service = ref.read(engineServiceProvider.notifier);
      final handle = await service.requestRasterPayloadThumbnail(
        EngineRasterPayloadThumbnailRequest(
          payloadId: key.payloadId,
          outputSize: key.outputSize,
        ),
      );
      ref.onDispose(() {
        unawaited(
          service
              .releaseRasterPayloadThumbnail(textureId: handle.textureId)
              .catchError((Object error, StackTrace stackTrace) {
                FlutterError.reportError(
                  FlutterErrorDetails(
                    exception: error,
                    stack: stackTrace,
                    library: 'animation_app',
                    context: ErrorDescription(
                      'while releasing a raster payload thumbnail texture',
                    ),
                  ),
                );
              }),
        );
      });
      return handle;
    });
