import 'package:riverpod_annotation/riverpod_annotation.dart';

import 'engine_service.dart';

part 'engine_texture_controller.g.dart';

// Derives textureId from EngineService state.
// Returns -1 while engine is not yet initialized.
// Viewport widget watches this and shows Texture(textureId: id)
// only when id != -1.
@Riverpod(keepAlive: true)
int engineTextureId(Ref ref) => ref.watch(engineServiceProvider).textureId;
