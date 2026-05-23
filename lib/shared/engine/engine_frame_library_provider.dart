import 'dart:typed_data';

import 'package:animation_app/shared/engine/engine_frame_library.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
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

final rasterPayloadThumbnailProvider = FutureProvider.family<Uint8List, int>((
  ref,
  payloadId,
) {
  return ref
      .read(engineServiceProvider.notifier)
      .getRasterPayloadThumbnail(payloadId: payloadId);
});
