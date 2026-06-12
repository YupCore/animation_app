import 'dart:async';

import 'package:animation_app/features/export/domain/composition_export_models.dart';
import 'package:animation_app/features/export/domain/composition_export_state.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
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
    final nextRequestId = isSameTarget ? state.requestId : state.requestId + 1;
    state = state.copyWith(
      open: true,
      compositionId: compositionId,
      requestId: nextRequestId,
      jobState: isSameTarget
          ? state.jobState
          : const CompositionExportJobState(),
    );
    unawaited(_refreshCapabilities(requestId: nextRequestId));
    unawaited(_refreshCompositionAudioState(requestId: nextRequestId));
  }

  void closeExportWindow() {
    if (!state.open) {
      return;
    }
    state = CompositionExportState(
      capabilities: state.capabilities,
      capabilitiesLoaded: state.capabilitiesLoaded,
    );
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
    return normalizeCompositionExportDraft(
      draft: CompositionExportDraft(
        outputPath: initialPath,
        presetId: preset.id,
        container: preset.container,
        codec: preset.codec,
        encoderMode: preset.encoderMode,
        rateControl: preset.rateControl,
        bitrateMbps: preset.bitrateMbps,
        includeAudio: state.hasAudibleAudioLayers,
      ),
      capabilities: state.capabilities,
      capabilitiesLoaded: state.capabilitiesLoaded,
      hasAudibleAudioLayers: state.hasAudibleAudioLayers,
    );
  }

  Future<void> _refreshCapabilities({required int requestId}) async {
    final engine = ref.read(engineServiceProvider.notifier);
    try {
      final capabilities = await engine.getMediaExportCapabilities();
      if (!state.open || state.requestId != requestId) {
        return;
      }
      state = state.copyWith(
        capabilities: _mapCapabilities(capabilities),
        capabilitiesLoaded: true,
      );
    } catch (_) {
      if (!state.open || state.requestId != requestId) {
        return;
      }
      state = state.copyWith(
        capabilities: const <CompositionExportCapability>[],
        capabilitiesLoaded: true,
      );
    }
  }

  Future<void> _refreshCompositionAudioState({required int requestId}) async {
    final engine = ref.read(engineServiceProvider.notifier);
    try {
      final layers = await engine.getCompositionLayers(state.compositionId);
      if (!state.open || state.requestId != requestId) {
        return;
      }
      state = state.copyWith(
        hasAudibleAudioLayers: _hasAudibleAudioLayers(layers.layers),
        audioStateLoaded: true,
      );
    } catch (_) {
      if (!state.open || state.requestId != requestId) {
        return;
      }
      state = state.copyWith(
        hasAudibleAudioLayers: false,
        audioStateLoaded: true,
      );
    }
  }

  List<CompositionExportCapability> _mapCapabilities(
    EngineMediaExportCapabilities capabilities,
  ) {
    return List<CompositionExportCapability>.unmodifiable([
      for (final capability in capabilities.capabilities)
        CompositionExportCapability(
          container: CompositionExportContainer.fromId(capability.container.id),
          codec: CompositionExportCodec.fromId(capability.codec.id),
          hardwareEncoders: [
            for (final encoder in capability.hardwareEncoders)
              encoder.name.isEmpty ? encoder.id : encoder.name,
          ],
          softwareEncoders: [
            for (final encoder in capability.softwareEncoders)
              encoder.name.isEmpty ? encoder.id : encoder.name,
          ],
          supportsAudio: capability.supportsAudio,
          audioEncoderName: capability.audioEncoder?.name,
        ),
    ]);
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
    if (!state.capabilitiesLoaded) {
      return 'Export capabilities are still loading.';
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
      capabilitiesLoaded: state.capabilitiesLoaded,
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
    if (draft.includeAudio &&
        state.hasAudibleAudioLayers &&
        !exportDraftSupportsAudio(
          draft: draft,
          capabilities: state.capabilities,
        )) {
      return 'Selected export format does not support audio on this system.';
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
    state = state.copyWith(
      jobState: CompositionExportJobState(
        status: CompositionExportJobStatus.running,
        progress: 0,
        errorText: null,
      ),
    );
    final submitter = ref.read(exportSubmitterProvider);
    try {
      await submitter.run(
        compositionId: state.compositionId,
        draft: draft,
        onEvent: (event) {
          final current = state.jobState;
          switch (event.kind) {
            case EngineMediaExportEventKind.started:
            case EngineMediaExportEventKind.progress:
              state = state.copyWith(
                jobState: current.copyWith(
                  status: CompositionExportJobStatus.running,
                  progress: event.progress,
                  errorText: () => null,
                ),
              );
              return;
            case EngineMediaExportEventKind.completed:
              state = state.copyWith(
                jobState: current.copyWith(
                  status: CompositionExportJobStatus.completed,
                  progress: 1.0,
                  errorText: () => null,
                ),
              );
              return;
            case EngineMediaExportEventKind.failed:
              state = state.copyWith(
                jobState: current.copyWith(
                  status: CompositionExportJobStatus.failed,
                  progress: event.progress,
                  errorText: () => event.errorText ?? 'Export failed.',
                ),
              );
              return;
          }
        },
      );
      state = state.copyWith(
        jobState: state.jobState.copyWith(
          status: CompositionExportJobStatus.completed,
          progress: 1.0,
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
              completer.completeError(
                StateError(event.errorText ?? 'Export failed.'),
              );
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
          includeAudio: draft.includeAudio,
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

bool _hasAudibleAudioLayers(List<EngineLayerSnapshot> layers) {
  final audioLayers = [
    for (final layer in layers)
      if (layer.kind == EngineLayerKind.audio &&
          layer.audioSourceId > 0 &&
          layer.endFrameExclusive > layer.startFrame)
        layer,
  ];
  if (audioLayers.isEmpty) {
    return false;
  }
  final anySolo = audioLayers.any((layer) => layer.audioSolo);
  return audioLayers.any(
    (layer) => !layer.audioMuted && (!anySolo || layer.audioSolo),
  );
}
