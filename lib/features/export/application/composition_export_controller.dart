import 'package:animation_app/features/export/domain/composition_export_state.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'composition_export_controller.g.dart';

@Riverpod(keepAlive: true)
class CompositionExportController extends _$CompositionExportController {
  @override
  CompositionExportState build() => const CompositionExportState();

  void openExportWindow(int compositionId) {
    if (compositionId <= 0) {
      return;
    }
    final snapshot = ref.read(engineServiceProvider).projectSnapshot;
    if (snapshot == null) {
      return;
    }
    if (!snapshot.compositions.any((entry) => entry.id == compositionId)) {
      return;
    }
    final isSameTarget =
        state.open && state.compositionId == compositionId;
    state = state.copyWith(
      open: true,
      compositionId: compositionId,
      requestId: isSameTarget ? state.requestId : state.requestId + 1,
    );
  }

  void closeExportWindow() {
    if (!state.open) {
      return;
    }
    state = const CompositionExportState();
  }
}
