import 'package:animation_app/features/export/application/composition_export_controller.dart';
import 'package:animation_app/features/export/domain/composition_export_models.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';

import '../../../test_helpers/app_harness.dart';

void main() {
  test(
    'buildInitialDraft uses sanitized composition name and mp4 extension',
    () {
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
      final draft = controller.buildInitialDraft(2);
      final state = container.read(compositionExportControllerProvider);

      expect(draft.outputPath, 'Shot_Final_01.mp4');
      expect(draft.presetId, CompositionExportPreset.webSocialH264.id);
      expect(state.capabilities, isNotEmpty);
    },
  );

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
      await controller.submit(controller.buildInitialDraft(2));

      final state = container.read(compositionExportControllerProvider);
      expect(submitter.calls, hasLength(1));
      expect(submitter.calls.single.compositionId, 2);
      expect(submitter.calls.single.totalFrames, 240);
      expect(submitter.calls.single.draft.outputPath, 'Nested Comp.mp4');
      expect(state.jobState.status, CompositionExportJobStatus.completed);
      expect(state.jobState.completedFrames, 240);
      expect(state.jobState.resolvedEncoderName, contains('h264_nvenc'));
    },
  );

  test(
    'validateDraft rejects empty path and unsupported codec/container pair',
    () {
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
    required int totalFrames,
  }) async {
    calls.add(
      _ExportSubmitCall(
        compositionId: compositionId,
        draft: draft,
        totalFrames: totalFrames,
      ),
    );
  }
}

class _ExportSubmitCall {
  const _ExportSubmitCall({
    required this.compositionId,
    required this.draft,
    required this.totalFrames,
  });

  final int compositionId;
  final CompositionExportDraft draft;
  final int totalFrames;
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
