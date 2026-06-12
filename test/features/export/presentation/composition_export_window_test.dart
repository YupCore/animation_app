import 'package:animation_app/features/export/application/composition_export_controller.dart';
import 'package:animation_app/features/export/application/export_file_dialog_client.dart';
import 'package:animation_app/features/export/domain/composition_export_models.dart';
import 'package:animation_app/features/export/presentation/composition_export_window.dart';
import 'package:animation_app/shared/engine/engine_export_models.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/theme/editor_component_themes.dart';
import 'package:flutter/material.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' as shadcn;

import '../../../test_helpers/app_harness.dart';

void main() {
  testWidgets('preset selection rewrites export fields', (tester) async {
    final container = _buildContainer();
    addTearDown(container.dispose);
    await _pumpExportWindow(tester, container);

    final presetSelect = tester.widget<shadcn.Select<String>>(
      find.byKey(const ValueKey('composition-export-preset')),
    );
    presetSelect.onChanged?.call(CompositionExportPreset.webSocialVp9.id);
    await tester.pump();

    final containerSelect = tester
        .widget<shadcn.Select<CompositionExportContainer>>(
          find.byKey(const ValueKey('composition-export-container')),
        );
    final codecSelect = tester.widget<shadcn.Select<CompositionExportCodec>>(
      find.byKey(const ValueKey('composition-export-codec')),
    );

    expect(containerSelect.value, CompositionExportContainer.webm);
    expect(codecSelect.value, CompositionExportCodec.vp9);
    expect(
      tester
          .widget<shadcn.TextField>(
            find.byKey(const ValueKey('composition-export-bitrate')),
          )
          .controller!
          .text,
      '8',
    );
    expect(
      tester
          .widget<shadcn.TextField>(
            find.byKey(const ValueKey('composition-export-path')),
          )
          .controller!
          .text,
      'Nested Comp.webm',
    );
  });

  testWidgets('manual edits stay local until next preset pick', (tester) async {
    final container = _buildContainer();
    addTearDown(container.dispose);
    await _pumpExportWindow(tester, container);

    await tester.enterText(
      find.byKey(const ValueKey('composition-export-bitrate')),
      '17',
    );
    await tester.pump();

    final presetSelect = tester.widget<shadcn.Select<String>>(
      find.byKey(const ValueKey('composition-export-preset')),
    );
    expect(presetSelect.value, CompositionExportPreset.custom.id);
    expect(
      tester
          .widget<shadcn.TextField>(
            find.byKey(const ValueKey('composition-export-bitrate')),
          )
          .controller!
          .text,
      '17',
    );

    presetSelect.onChanged?.call(CompositionExportPreset.archivalAv1.id);
    await tester.pump();

    expect(
      tester
          .widget<shadcn.TextField>(
            find.byKey(const ValueKey('composition-export-bitrate')),
          )
          .controller!
          .text,
      '6',
    );
  });

  testWidgets('changing container narrows codec choices', (tester) async {
    final container = _buildContainer();
    addTearDown(container.dispose);
    await _pumpExportWindow(tester, container);

    final containerSelect = tester
        .widget<shadcn.Select<CompositionExportContainer>>(
          find.byKey(const ValueKey('composition-export-container')),
        );
    containerSelect.onChanged?.call(CompositionExportContainer.webm);
    await tester.pump();

    final codecSelect = tester.widget<shadcn.Select<CompositionExportCodec>>(
      find.byKey(const ValueKey('composition-export-codec')),
    );
    expect(codecSelect.value, CompositionExportCodec.vp9);

    codecSelect.onChanged?.call(CompositionExportCodec.h264);
    await tester.pump();

    expect(
      tester
          .widget<shadcn.Select<CompositionExportCodec>>(
            find.byKey(const ValueKey('composition-export-codec')),
          )
          .value,
      CompositionExportCodec.vp9,
    );
  });

  testWidgets('window normalizes to probed supported export pair', (
    tester,
  ) async {
    final container = _buildContainer(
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
    );
    addTearDown(container.dispose);
    await _pumpExportWindow(tester, container);

    final containerSelect = tester
        .widget<shadcn.Select<CompositionExportContainer>>(
          find.byKey(const ValueKey('composition-export-container')),
        );
    final codecSelect = tester.widget<shadcn.Select<CompositionExportCodec>>(
      find.byKey(const ValueKey('composition-export-codec')),
    );
    final encoderSelect = tester
        .widget<shadcn.Select<CompositionExportEncoderMode>>(
          find.byKey(const ValueKey('composition-export-encoder-mode')),
        );

    expect(containerSelect.value, CompositionExportContainer.webm);
    expect(codecSelect.value, CompositionExportCodec.vp9);
    expect(encoderSelect.value, CompositionExportEncoderMode.auto);
    expect(
      tester
          .widget<shadcn.TextField>(
            find.byKey(const ValueKey('composition-export-path')),
          )
          .controller!
          .text,
      'Nested Comp.webm',
    );
  });

  testWidgets('unsupported presets are labeled unavailable and ignored', (
    tester,
  ) async {
    final container = _buildContainer(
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
    );
    addTearDown(container.dispose);
    await _pumpExportWindow(tester, container);

    final presetSelect = tester.widget<shadcn.Select<String>>(
      find.byKey(const ValueKey('composition-export-preset')),
    );
    expect(presetSelect.value, CompositionExportPreset.custom.id);
    expect(tester.widget<shadcn.Text>(find.text('Custom')).data, 'Custom');

    presetSelect.onChanged?.call(CompositionExportPreset.webSocialH264.id);
    await tester.pump();

    final containerSelect = tester
        .widget<shadcn.Select<CompositionExportContainer>>(
          find.byKey(const ValueKey('composition-export-container')),
        );
    final codecSelect = tester.widget<shadcn.Select<CompositionExportCodec>>(
      find.byKey(const ValueKey('composition-export-codec')),
    );

    expect(containerSelect.value, CompositionExportContainer.webm);
    expect(codecSelect.value, CompositionExportCodec.vp9);
    expect(
      tester
          .widget<shadcn.Select<String>>(
            find.byKey(const ValueKey('composition-export-preset')),
          )
          .value,
      CompositionExportPreset.custom.id,
    );
  });

  testWidgets(
    'browse uses sanitized composition name plus container extension',
    (tester) async {
      final dialogClient = _FakeExportFileDialogClient(
        result: r'D:\exports\picked.mp4',
      );
      final container = _buildContainer(
        projectSnapshot: _snapshotWithName('Shot:Final/01'),
        dialogClient: dialogClient,
      );
      addTearDown(container.dispose);
      await _pumpExportWindow(tester, container);

      await tester.tap(find.byKey(const ValueKey('composition-export-browse')));
      await tester.pumpAndSettle();

      expect(dialogClient.lastFileName, 'Shot_Final_01.mp4');
      expect(dialogClient.lastContainerId, 'mp4');
      expect(
        tester
            .widget<shadcn.TextField>(
              find.byKey(const ValueKey('composition-export-path')),
            )
            .controller!
            .text,
        r'D:\exports\picked.mp4',
      );
    },
  );

  testWidgets('start stays disabled until path and bitrate are valid', (
    tester,
  ) async {
    final container = _buildContainer();
    addTearDown(container.dispose);
    await _pumpExportWindow(tester, container);

    expect(_startButton(tester).enabled, isTrue);

    await tester.enterText(
      find.byKey(const ValueKey('composition-export-path')),
      '',
    );
    await tester.pump();
    expect(_startButton(tester).enabled, isFalse);

    await tester.enterText(
      find.byKey(const ValueKey('composition-export-path')),
      r'D:\exports\nested.mp4',
    );
    await tester.enterText(
      find.byKey(const ValueKey('composition-export-bitrate')),
      '',
    );
    await tester.pump();
    expect(_startButton(tester).enabled, isFalse);

    await tester.enterText(
      find.byKey(const ValueKey('composition-export-bitrate')),
      '12',
    );
    await tester.pump();
    expect(_startButton(tester).enabled, isTrue);
  });
}

Future<void> _pumpExportWindow(
  WidgetTester tester,
  ProviderContainer container,
) async {
  container
      .read(compositionExportControllerProvider.notifier)
      .openExportWindow(2);
  await tester.pumpWidget(
    UncontrolledProviderScope(
      container: container,
      child: shadcn.ShadcnApp(
        theme: shadcn.ThemeData.dark(
          colorScheme: shadcn.ColorSchemes.darkSlate,
          platform: TargetPlatform.windows,
        ),
        home: const EditorComponentThemes(
          child: SizedBox(
            width: 900,
            height: 700,
            child: Stack(children: [CompositionExportWindowHost()]),
          ),
        ),
      ),
    ),
  );
  await tester.pumpAndSettle();
}

ProviderContainer _buildContainer({
  EngineProjectSnapshot? projectSnapshot,
  ExportFileDialogClient? dialogClient,
  EngineMediaExportCapabilities? mediaExportCapabilities,
}) {
  return ProviderContainer.test(
    overrides: [
      readyEngineServiceOverride(
        initialized: true,
        projectSnapshot: projectSnapshot ?? _snapshotWithName('Nested Comp'),
        mediaExportCapabilities: mediaExportCapabilities,
      ),
      if (dialogClient != null)
        exportFileDialogClientProvider.overrideWithValue(dialogClient),
    ],
  );
}

shadcn.Button _startButton(WidgetTester tester) {
  return tester.widget<shadcn.Button>(
    find.byKey(const ValueKey('composition-export-start')),
  );
}

class _FakeExportFileDialogClient implements ExportFileDialogClient {
  _FakeExportFileDialogClient({required this.result});

  final String result;
  String? lastDialogTitle;
  String? lastFileName;
  String? lastContainerId;

  @override
  Future<String?> pickExportSavePath({
    required String dialogTitle,
    required String fileName,
    required String containerId,
  }) async {
    lastDialogTitle = dialogTitle;
    lastFileName = fileName;
    lastContainerId = containerId;
    return result;
  }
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
