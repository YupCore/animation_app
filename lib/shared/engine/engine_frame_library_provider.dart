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

class EngineThumbnailProviderKey {
  const EngineThumbnailProviderKey({
    required this.sourceKind,
    required this.sourceId,
    required this.outputSize,
    this.frameIndex = 0,
    this.cropMode = EngineThumbnailCropMode.alphaBounds,
  });

  final EngineThumbnailSourceKind sourceKind;
  final int sourceId;
  final int frameIndex;
  final int outputSize;
  final EngineThumbnailCropMode cropMode;

  @override
  bool operator ==(Object other) {
    return other is EngineThumbnailProviderKey &&
        other.sourceKind == sourceKind &&
        other.sourceId == sourceId &&
        other.frameIndex == frameIndex &&
        other.outputSize == outputSize &&
        other.cropMode == cropMode;
  }

  @override
  int get hashCode =>
      Object.hash(sourceKind, sourceId, frameIndex, outputSize, cropMode);
}

final engineThumbnailProvider = FutureProvider.autoDispose
    .family<EngineThumbnailHandle, EngineThumbnailProviderKey>((
      ref,
      key,
    ) async {
      final service = ref.read(engineServiceProvider.notifier);
      final handle = await service.requestThumbnail(
        EngineThumbnailRequest(
          sourceKind: key.sourceKind,
          sourceId: key.sourceId,
          frameIndex: key.frameIndex,
          outputSize: key.outputSize,
          cropMode: key.cropMode,
        ),
      );
      ref.onDispose(() {
        unawaited(
          service.releaseThumbnail(textureId: handle.textureId).catchError((
            Object error,
            StackTrace stackTrace,
          ) {
            FlutterError.reportError(
              FlutterErrorDetails(
                exception: error,
                stack: stackTrace,
                library: 'animation_app',
                context: ErrorDescription(
                  'while releasing an engine thumbnail texture',
                ),
              ),
            );
          }),
        );
      });
      return handle;
    });
