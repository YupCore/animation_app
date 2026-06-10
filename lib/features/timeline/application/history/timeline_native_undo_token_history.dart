// Best-effort native undo-token release helper used by the timeline
// panel's layer and raster cel history commands. Centralized so every
// dispose site uses the same swallow-and-log behavior and the same
// empty-token short-circuit.
import 'dart:async';
import 'dart:typed_data';

import 'package:animation_app/shared/engine/engine_service.dart';

/// Releases [token] back to the native [engine], swallowing any failure.
/// Returns early when [token] is null or empty so callers can pass
/// late-bound nullable snapshots without guarding each site. Callers
/// pass `ref.read(engineServiceProvider.notifier)` so this helper has
/// no Riverpod dependency and can be tested with a plain fake engine.
void releaseNativeUndoTokenBestEffort(EngineService engine, Uint8List? token) {
  if (token == null || token.isEmpty) {
    return;
  }
  try {
    unawaited(engine.releaseNativeUndoToken(token).catchError((Object _) {}));
  } catch (_) {}
}
