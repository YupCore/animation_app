import 'dart:async';

import 'package:animation_app/features/export/domain/composition_export_models.dart';
import 'package:animation_app/features/export/domain/composition_export_state.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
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
    final isSameTarget = state.open && state.compositionId == compositionId;
    state = state.copyWith(
      open: true,
      compositionId: compositionId,
      requestId: isSameTarget ? state.requestId : state.requestId + 1,
      jobState: isSameTarget
          ? state.jobState
          : const CompositionExportJobState(),
    );
  }

  void closeExportWindow() {
    if (!state.open) {
      return;
    }
    state = const CompositionExportState();
  }

  EngineCompositionSnapshot? lookupComposition(int compositionId) {
    final snapshot = ref.read(engineServiceProvider).projectSnapshot;
    if (snapshot == null) {
      return null;
    }
    for (final entry in snapshot.compositions) {
      if (entry.id == compositionId) {
        return entry;
      }
    }
    return null;
  }

  CompositionExportDraft buildInitialDraft(int compositionId) {
    final preset = CompositionExportPreset.webSocialH264;
    final initialPath = buildDefaultFileName(compositionId, preset.container);
    return CompositionExportDraft(
      outputPath: initialPath,
      presetId: preset.id,
      container: preset.container,
      codec: preset.codec,
      encoderMode: preset.encoderMode,
      rateControl: preset.rateControl,
      bitrateMbps: preset.bitrateMbps,
    );
  }

  String buildDefaultFileName(
    int compositionId,
    CompositionExportContainer container,
  ) {
    final composition = lookupComposition(compositionId);
    final baseName = compositionExportDefaultName(
      composition?.name ?? 'composition',
    );
    return '$baseName.${container.id}';
  }

  String? validateDraft(CompositionExportDraft draft) {
    if (!draft.hasOutputPath) {
      return 'Choose an output file before starting export.';
    }
    if (!draft.codec.isSupportedIn(draft.container)) {
      return 'Codec ${draft.codec.label} is not supported in ${draft.container.label}.';
    }
    final capability = findCompositionExportCapability(
      capabilities: state.capabilities,
      draft: draft,
    );
    if (capability == null || !capability.isUsable) {
      return 'No usable encoder is available for ${draft.container.label} / ${draft.codec.label}.';
    }
    final summary = resolveCompositionExportEncoderSummary(
      draft: draft,
      capabilities: state.capabilities,
    );
    if (summary.encoderId.isEmpty) {
      return summary.encoderName;
    }
    final composition = lookupComposition(state.compositionId);
    if (composition == null) {
      return 'Composition ${state.compositionId} is not available in the current project.';
    }
    if (composition.durationFrames <= 0) {
      return 'Composition has no frames to export.';
    }
    if (draft.bitrateMbps <= 0) {
      return 'Bitrate must be greater than zero.';
    }
    return null;
  }

  bool canStart(CompositionExportDraft draft) {
    return state.open && validateDraft(draft) == null;
  }

  Future<void> submit(CompositionExportDraft draft) async {
    if (state.jobState.status == CompositionExportJobStatus.running) {
      return;
    }
    final error = validateDraft(draft);
    if (error != null) {
      throw StateError(error);
    }
    final composition = lookupComposition(state.compositionId);
    final totalFrames = composition?.durationFrames ?? 0;
    final summary = resolveCompositionExportEncoderSummary(
      draft: draft,
      capabilities: state.capabilities,
    );
    state = state.copyWith(
      jobState: CompositionExportJobState(
        status: CompositionExportJobStatus.running,
        totalFrames: totalFrames,
        completedFrames: 0,
        resolvedEncoderId: summary.encoderId,
        resolvedEncoderName: summary.encoderName,
        errorText: null,
      ),
    );
    final submitter = ref.read(exportSubmitterProvider);
    try {
      await submitter.run(
        compositionId: state.compositionId,
        draft: draft,
        totalFrames: totalFrames,
        onEvent: (event) {
          final current = state.jobState;
          final nextTotalFrames = event.totalFrames > 0
              ? event.totalFrames
              : current.totalFrames;
          final nextResolvedEncoderId = event.resolvedEncoderId.isNotEmpty
              ? event.resolvedEncoderId
              : current.resolvedEncoderId;
          final nextResolvedEncoderName = event.resolvedEncoderName.isNotEmpty
              ? event.resolvedEncoderName
              : current.resolvedEncoderName;
          switch (event.kind) {
            case EngineMediaExportEventKind.started:
            case EngineMediaExportEventKind.progress:
              state = state.copyWith(
                jobState: current.copyWith(
                  status: CompositionExportJobStatus.running,
                  totalFrames: nextTotalFrames,
                  completedFrames: event.completedFrames,
                  resolvedEncoderId: nextResolvedEncoderId,
                  resolvedEncoderName: nextResolvedEncoderName,
                  errorText: () => null,
                ),
              );
              return;
            case EngineMediaExportEventKind.completed:
              state = state.copyWith(
                jobState: current.copyWith(
                  status: CompositionExportJobStatus.completed,
                  totalFrames: nextTotalFrames,
                  completedFrames: event.completedFrames,
                  resolvedEncoderId: nextResolvedEncoderId,
                  resolvedEncoderName: nextResolvedEncoderName,
                  errorText: () => null,
                ),
              );
              return;
            case EngineMediaExportEventKind.failed:
              final failure = event as EngineMediaExportFailedEvent;
              state = state.copyWith(
                jobState: current.copyWith(
                  status: CompositionExportJobStatus.failed,
                  totalFrames: nextTotalFrames,
                  completedFrames: event.completedFrames,
                  resolvedEncoderId: nextResolvedEncoderId,
                  resolvedEncoderName: nextResolvedEncoderName,
                  errorText: () => failure.failure.errorText,
                ),
              );
              return;
          }
        },
      );
      state = state.copyWith(
        jobState: state.jobState.copyWith(
          status: CompositionExportJobStatus.completed,
          completedFrames: totalFrames,
        ),
      );
    } catch (error) {
      state = state.copyWith(
        jobState: state.jobState.copyWith(
          status: CompositionExportJobStatus.failed,
          errorText: () => error.toString(),
        ),
      );
    }
  }

  void cancel() {
    if (state.jobState.status != CompositionExportJobStatus.running) {
      return;
    }
    state = state.copyWith(jobState: const CompositionExportJobState());
  }
}

abstract class ExportSubmitter {
  const ExportSubmitter();

  Future<void> run({
    required int compositionId,
    required CompositionExportDraft draft,
    required int totalFrames,
    required void Function(EngineMediaExportEvent event) onEvent,
  });
}

class NativeExportSubmitter extends ExportSubmitter {
  const NativeExportSubmitter(this.engineService);

  final EngineService engineService;

  @override
  Future<void> run({
    required int compositionId,
    required CompositionExportDraft draft,
    required int totalFrames,
    required void Function(EngineMediaExportEvent event) onEvent,
  }) async {
    final completer = Completer<void>();
    late final StreamSubscription<EngineMediaExportEvent> subscription;
    subscription = engineService.exportEvents.listen(
      (event) {
        if (event.compositionId != compositionId ||
            event.outputPath != draft.outputPath) {
          return;
        }
        onEvent(event);
        switch (event.kind) {
          case EngineMediaExportEventKind.started:
          case EngineMediaExportEventKind.progress:
            return;
          case EngineMediaExportEventKind.completed:
            if (!completer.isCompleted) {
              completer.complete();
            }
            return;
          case EngineMediaExportEventKind.failed:
            if (!completer.isCompleted) {
              final failure = event as EngineMediaExportFailedEvent;
              completer.completeError(StateError(failure.failure.errorText));
            }
            return;
        }
      },
      onError: (Object error, StackTrace stackTrace) {
        if (!completer.isCompleted) {
          completer.completeError(error, stackTrace);
        }
      },
    );

    try {
      await engineService.startMediaExport(
        EngineMediaExportRequest(
          compositionId: compositionId,
          outputPath: draft.outputPath,
          container: EngineMediaExportContainer.fromId(draft.container.id),
          codec: EngineMediaExportCodec.fromId(draft.codec.id),
          encoderMode: EngineMediaExportEncoderMode.fromId(
            draft.encoderMode.id,
          ),
          rateControl: EngineMediaExportRateControl.fromId(
            draft.rateControl.id,
          ),
          bitrateMbps: draft.bitrateMbps,
        ),
      );
      await completer.future;
    } finally {
      await subscription.cancel();
    }
  }
}

final exportSubmitterProvider = Provider<ExportSubmitter>((ref) {
  return NativeExportSubmitter(ref.read(engineServiceProvider.notifier));
});
