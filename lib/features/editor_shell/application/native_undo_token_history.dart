import 'dart:async';
import 'dart:typed_data';

import 'package:animation_app/features/editor_shell/application/editor_history_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_history_models.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

void releaseNativeUndoTokenBestEffort(EngineService engine, Uint8List? token) {
  if (token == null || token.isEmpty) {
    return;
  }
  try {
    unawaited(engine.releaseNativeUndoToken(token).catchError((Object _) {}));
  } catch (_) {}
}

void recordNativeUndoTokenHistory({
  required WidgetRef ref,
  required String label,
  required Uint8List beforeToken,
  required Uint8List afterToken,
  required Future<void> Function(Ref ref) refresh,
}) {
  ref
      .read(editorHistoryControllerProvider.notifier)
      .recordApplied(
        CallbackHistoryCommand(
          label: label,
          undo: (ref) async {
            await ref
                .read(engineServiceProvider.notifier)
                .restoreNativeUndoToken(beforeToken);
            await refresh(ref);
          },
          redo: (ref) async {
            await ref
                .read(engineServiceProvider.notifier)
                .restoreNativeUndoToken(afterToken);
            await refresh(ref);
          },
          dispose: (ref) {
            final engine = ref.read(engineServiceProvider.notifier);
            releaseNativeUndoTokenBestEffort(engine, beforeToken);
            releaseNativeUndoTokenBestEffort(engine, afterToken);
          },
        ),
      );
}
