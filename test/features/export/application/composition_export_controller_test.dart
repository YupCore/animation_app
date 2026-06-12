import 'package:animation_app/features/export/application/composition_export_controller.dart';
import 'package:animation_app/features/export/domain/composition_export_models.dart';
import 'package:animation_app/shared/engine/engine_export_models.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';

import '../../../test_helpers/app_harness.dart';

void main() {
  test(
    'buildInitialDraft uses sanitized composition name and mp4 extension',
    () async {
      final container = ProviderContainer.test(
        overrides: [
          readyEngineServiceOverride(
            initialized: true,
            projectSnapshot: _snapshotWithName('Shot:Final/01'),
          ),
        ],
      );
      addTearDown(container.dispose);

      final controller = container.read(
        compositionExportControllerProvider.notifier,
      );
      controller.openExportWindow(2);
      await container.pump();

      final draft = controller.buildInitialDraft(2);
      final state = container.read(compositionExportControllerProvider);

      expect(draft.outputPath, 'Shot_Final_01.mp4');
      expect(draft.presetId, CompositionExportPreset.webSocialH264.id);
      expect(state.capabilitiesLoaded, isTrue);
      expect(state.capabilities, isNotEmpty);
    },
  );

  test('buildInitialDraft falls back to first supported probed pair', () async {
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          projectSnapshot: _snapshotWithName('Nested Comp'),
          mediaExportCapabilities: const EngineMediaExportCapabilities(
            capabilities: [
              EngineMediaExportCapability(
                container: EngineMediaExportContainer.webm,
                codec: EngineMediaExportCodec.vp9,
                hardwareEncoders: [],
                softwareEncoders: [
                  EngineMediaExportEncoderDescriptor(
                    id: 'libvpx-vp9',
                    name: 'libvpx-vp9',
                    family: EngineMediaExportEncoderFamily.software,
                  ),
                ],
                supportsAudio: true,
                audioEncoder: EngineMediaExportEncoderDescriptor(
                  id: 'libopus',
                  name: 'Opus',
                  family: EngineMediaExportEncoderFamily.software,
                ),
              ),
            ],
          ),
        ),
      ],
    );
    addTearDown(container.dispose);

    final controller = container.read(
      compositionExportControllerProvider.notifier,
    );
    controller.openExportWindow(2);
    await container.pump();

    final draft = controller.buildInitialDraft(2);

    expect(draft.container, CompositionExportContainer.webm);
    expect(draft.codec, CompositionExportCodec.vp9);
    expect(draft.encoderMode, CompositionExportEncoderMode.auto);
    expect(draft.outputPath, 'Nested Comp.webm');
    expect(draft.presetId, CompositionExportPreset.custom.id);
  });

  test(
    'submit uses export submitter override and records completion state',
    () async {
      final submitter = _RecordingExportSubmitter();
      final container = ProviderContainer.test(
        overrides: [
          readyEngineServiceOverride(
            initialized: true,
            projectSnapshot: _snapshotWithName('Nested Comp'),
          ),
          exportSubmitterProvider.overrideWithValue(submitter),
        ],
      );
      addTearDown(container.dispose);

      final controller = container.read(
        compositionExportControllerProvider.notifier,
      );
      controller.openExportWindow(2);
      await container.pump();
      await controller.submit(controller.buildInitialDraft(2));

      final state = container.read(compositionExportControllerProvider);
      expect(submitter.calls, hasLength(1));
      expect(submitter.calls.single.compositionId, 2);
      expect(submitter.calls.single.draft.outputPath, 'Nested Comp.mp4');
      expect(state.jobState.status, CompositionExportJobStatus.completed);
      expect(state.jobState.progress, 1.0);
    },
  );

  test(
    'validateDraft rejects empty path and unsupported codec/container pair',
    () async {
      final container = ProviderContainer.test(
        overrides: [
          readyEngineServiceOverride(
            initialized: true,
            projectSnapshot: _snapshotWithName('Nested Comp'),
          ),
        ],
      );
      addTearDown(container.dispose);

      final controller = container.read(
        compositionExportControllerProvider.notifier,
      );
      controller.openExportWindow(2);
      await container.pump();

      expect(
        controller.validateDraft(
          controller.buildInitialDraft(2).copyWith(outputPath: ''),
        ),
        'Choose an output file before starting export.',
      );
      expect(
        controller.validateDraft(
          controller
              .buildInitialDraft(2)
              .copyWith(
                container: CompositionExportContainer.webm,
                codec: CompositionExportCodec.h264,
              ),
        ),
        contains('not supported'),
      );
    },
  );
}

class _RecordingExportSubmitter extends ExportSubmitter {
  final List<_ExportSubmitCall> calls = [];

  @override
  Future<void> run({
    required int compositionId,
    required CompositionExportDraft draft,
    required void Function(EngineMediaExportEvent event) onEvent,
  }) async {
    calls.add(
      _ExportSubmitCall(
        compositionId: compositionId,
        draft: draft,
      ),
    );
  }
}

class _ExportSubmitCall {
  const _ExportSubmitCall({
    required this.compositionId,
    required this.draft,
  });

  final int compositionId;
  final CompositionExportDraft draft;
}

EngineProjectSnapshot _snapshotWithName(String compositionName) {
  return EngineProjectSnapshot(
    defaultCompositionId: 1,
    activeCompositionId: 1,
    compositions: [
      const EngineCompositionSnapshot(
        id: 1,
        name: 'Root Comp',
        width: 1920,
        height: 1080,
        fpsNumerator: 60,
        fpsDenominator: 1,
        durationFrames: 600,
        backgroundR: 0,
        backgroundG: 0,
        backgroundB: 0,
        backgroundA: 1,
      ),
      EngineCompositionSnapshot(
        id: 2,
        name: compositionName,
        width: 1280,
        height: 720,
        fpsNumerator: 24,
        fpsDenominator: 1,
        durationFrames: 240,
        backgroundR: 0,
        backgroundG: 0,
        backgroundB: 0,
        backgroundA: 1,
      ),
    ],
  );
}
