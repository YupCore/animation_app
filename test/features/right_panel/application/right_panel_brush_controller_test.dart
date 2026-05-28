import 'dart:async';
import 'dart:typed_data';

import 'package:animation_app/features/right_panel/application/right_panel_brush_controller.dart';
import 'package:animation_app/features/toolbar/domain/editor_color.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:animation_app/shared/engine/binary/binary_reader.dart';
import 'package:animation_app/shared/engine/binary/binary_writer.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';

import '../../../test_helpers/engine_defaults_fixture.dart';

void main() {
  test(
    'syncPrimaryColor updates local brush color even before engine init',
    () async {
      final container = ProviderContainer.test();
      addTearDown(container.dispose);

      final controller = container.read(
        rightPanelBrushControllerProvider.notifier,
      );
      const nextColor = EditorColor(0xFF3366AA);

      await controller.syncPrimaryColor(nextColor);

      final state = container.read(rightPanelBrushControllerProvider);
      expect(state.settings.color.r, closeTo(0x33 / 255.0, 0.0001));
      expect(state.settings.color.g, closeTo(0x66 / 255.0, 0.0001));
      expect(state.settings.color.b, closeTo(0xAA / 255.0, 0.0001));
    },
  );

  test('initialize failure clears busy and records error', () async {
    final engine = _FakeEngineService(
      onInvoke: (type, _) {
        if (type == EngineCommandType.brushSettingsGet) {
          return const EngineResponse(statusCode: 1);
        }
        if (type == EngineCommandType.brushPresetList) {
          final writer = BinaryWriter();
          writer.writeList(['Default'], writer.writeStringUtf8);
          return EngineResponse(statusCode: 0, payload: writer.toBytes());
        }
        return const EngineResponse(statusCode: 0);
      },
    );
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => engine)],
    );
    addTearDown(container.dispose);

    await container
        .read(rightPanelBrushControllerProvider.notifier)
        .initializeIfReady();

    final state = container.read(rightPanelBrushControllerProvider);
    expect(state.busy, isFalse);
    expect(state.loadedFromEngine, isFalse);
    expect(state.lastError, isNotNull);
  });

  test('initialize hides internal source-tool presets from UI state', () async {
    final engine = _FakeEngineService(
      onInvoke: (type, _) {
        if (type == EngineCommandType.brushSettingsGet) {
          final writer = BinaryWriter();
          BrushSettings.defaults().writeTo(writer);
          return EngineResponse(statusCode: 0, payload: writer.toBytes());
        }
        if (type == EngineCommandType.brushPresetList) {
          final writer = BinaryWriter();
          writer.writeList([
            'Hard Round',
            'Smudge',
            'Blur',
            'Liquify',
            'Ink',
          ], writer.writeStringUtf8);
          return EngineResponse(statusCode: 0, payload: writer.toBytes());
        }
        return const EngineResponse(statusCode: 0);
      },
    );
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => engine)],
    );
    addTearDown(container.dispose);

    await container
        .read(rightPanelBrushControllerProvider.notifier)
        .initializeIfReady();

    expect(container.read(rightPanelBrushControllerProvider).presetNames, [
      'Hard Round',
      'Ink',
    ]);
  });

  test(
    'initialize selects HardRound filename for Hard Round engine brush',
    () async {
      final engine = _FakeEngineService(
        onInvoke: (type, _) {
          if (type == EngineCommandType.brushSettingsGet) {
            final writer = BinaryWriter();
            BrushSettings.defaults()
                .copyWith(name: 'Hard Round')
                .writeTo(writer);
            return EngineResponse(statusCode: 0, payload: writer.toBytes());
          }
          if (type == EngineCommandType.brushPresetList) {
            final writer = BinaryWriter();
            writer.writeList([
              'Airbrush',
              'HardRound',
              'SoftRound',
            ], writer.writeStringUtf8);
            return EngineResponse(statusCode: 0, payload: writer.toBytes());
          }
          return const EngineResponse(statusCode: 0);
        },
      );
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => engine)],
      );
      addTearDown(container.dispose);

      await container
          .read(rightPanelBrushControllerProvider.notifier)
          .initializeIfReady();

      final state = container.read(rightPanelBrushControllerProvider);
      expect(state.settings.name, 'Hard Round');
      expect(state.selectedPresetName, 'HardRound');
    },
  );

  test('initialize retries after failed decode/load', () async {
    var getCalls = 0;
    final engine = _FakeEngineService(
      onInvoke: (type, _) {
        if (type == EngineCommandType.brushSettingsGet) {
          getCalls++;
          return const EngineResponse(statusCode: 1);
        }
        if (type == EngineCommandType.brushPresetList) {
          final writer = BinaryWriter();
          writer.writeList(['Default'], writer.writeStringUtf8);
          return EngineResponse(statusCode: 0, payload: writer.toBytes());
        }
        return const EngineResponse(statusCode: 0);
      },
    );
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => engine)],
    );
    addTearDown(container.dispose);

    final controller = container.read(
      rightPanelBrushControllerProvider.notifier,
    );
    await controller.initializeIfReady();
    await controller.initializeIfReady();

    expect(getCalls, 2);
    expect(
      container.read(rightPanelBrushControllerProvider).loadedFromEngine,
      isFalse,
    );
  });

  test('apply failure records error and does not keep busy stuck', () async {
    final engine = _FakeEngineService(
      onInvoke: (type, _) {
        if (type == EngineCommandType.brushSettingsSet) {
          return const EngineResponse(statusCode: 1);
        }
        return const EngineResponse(statusCode: 0);
      },
    );
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => engine)],
    );
    addTearDown(container.dispose);

    final controller = container.read(
      rightPanelBrushControllerProvider.notifier,
    );
    final settings = container.read(rightPanelBrushControllerProvider).settings;

    await controller.applySettings(settings);

    final state = container.read(rightPanelBrushControllerProvider);
    expect(state.busy, isFalse);
    expect(state.lastError, contains('Failed to apply brush settings'));
  });

  test(
    'debounced apply failure records error, later success clears error',
    () async {
      var failApply = true;
      final engine = _FakeEngineService(
        onInvoke: (type, _) {
          if (type == EngineCommandType.brushSettingsSet) {
            return EngineResponse(statusCode: failApply ? 1 : 0);
          }
          return const EngineResponse(statusCode: 0);
        },
      );
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => engine)],
      );
      addTearDown(container.dispose);

      final controller = container.read(
        rightPanelBrushControllerProvider.notifier,
      );

      await controller.updateSetting(
        (current) => current.copyWith(smoothing: current.smoothing + 0.1),
        applyMode: BrushApplyMode.debounced,
      );
      await Future<void>.delayed(const Duration(milliseconds: 125));

      expect(
        container.read(rightPanelBrushControllerProvider).lastError,
        contains('Failed to apply brush settings'),
      );

      failApply = false;
      await controller.updateSetting(
        (current) => current.copyWith(smoothing: current.smoothing + 0.1),
        applyMode: BrushApplyMode.debounced,
      );
      await Future<void>.delayed(const Duration(milliseconds: 125));

      expect(
        container.read(rightPanelBrushControllerProvider).lastError,
        isNull,
      );
    },
  );

  test(
    'refreshPresets exposes list failure instead of swallowing it',
    () async {
      final engine = _FakeEngineService(
        onInvoke: (type, _) {
          if (type == EngineCommandType.brushPresetList) {
            return const EngineResponse(statusCode: 1);
          }
          return const EngineResponse(statusCode: 0);
        },
      );
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => engine)],
      );
      addTearDown(container.dispose);

      await container
          .read(rightPanelBrushControllerProvider.notifier)
          .refreshPresets();

      final state = container.read(rightPanelBrushControllerProvider);
      expect(state.busy, isFalse);
      expect(state.lastError, contains('Failed to refresh brush presets'));
    },
  );

  test(
    'loadPreset keeps current brush color and reapplies merged settings',
    () async {
      final appliedPayloads = <Uint8List>[];
      final presetSettings = BrushSettings.defaults().copyWith(
        name: 'Hard Round',
        color: const BrushColor(r: 0.0, g: 0.0, b: 0.0, a: 1.0),
      );
      final engine = _FakeEngineService(
        onInvoke: (type, payload) {
          if (type == EngineCommandType.brushPresetLoad) {
            final writer = BinaryWriter();
            presetSettings.writeTo(writer);
            return EngineResponse(statusCode: 0, payload: writer.toBytes());
          }
          if (type == EngineCommandType.brushSettingsSet) {
            appliedPayloads.add(payload!);
            return const EngineResponse(statusCode: 0);
          }
          if (type == EngineCommandType.brushPresetList) {
            final writer = BinaryWriter();
            writer.writeList(['Hard Round'], writer.writeStringUtf8);
            return EngineResponse(statusCode: 0, payload: writer.toBytes());
          }
          return const EngineResponse(statusCode: 0);
        },
      );
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => engine)],
      );
      addTearDown(container.dispose);

      final controller = container.read(
        rightPanelBrushControllerProvider.notifier,
      );
      await controller.syncPrimaryColor(const EditorColor(0xFF3366AA));
      await controller.loadPreset('Hard Round');

      final state = container.read(rightPanelBrushControllerProvider);
      expect(state.settings.name, 'Hard Round');
      expect(state.selectedPresetName, 'Hard Round');
      expect(state.settings.color.r, closeTo(0x33 / 255.0, 0.0001));
      expect(state.settings.color.g, closeTo(0x66 / 255.0, 0.0001));
      expect(state.settings.color.b, closeTo(0xAA / 255.0, 0.0001));

      final lastReader = BinaryReader(appliedPayloads.last);
      final lastApplied = BrushSettings.readFrom(lastReader);
      expect(lastApplied.name, 'Hard Round');
      expect(lastApplied.color.r, closeTo(0x33 / 255.0, 0.0001));
      expect(lastApplied.color.g, closeTo(0x66 / 255.0, 0.0001));
      expect(lastApplied.color.b, closeTo(0xAA / 255.0, 0.0001));
    },
  );

  test(
    'loadPreset while erasing keeps preset shape and applies erase mode',
    () async {
      final appliedPayloads = <Uint8List>[];
      final engine = _FakeEngineService(
        onInvoke: (type, payload) {
          if (type == EngineCommandType.brushPresetLoad) {
            final writer = BinaryWriter();
            const BrushSettings(
              name: 'Pencil',
              type: BrushType.texture,
              brushTipUri: 'assets://brush_resources/graphite_grain.abtt',
              maskUri: 'assets://brush_resources/brush_noise.png',
              size: ParameterSettings(baseValue: 61.0),
              color: BrushColor(r: 0.0, g: 0.0, b: 0.0, a: 1.0),
            ).writeTo(writer);
            return EngineResponse(statusCode: 0, payload: writer.toBytes());
          }
          if (type == EngineCommandType.brushSettingsSet) {
            appliedPayloads.add(payload!);
            return const EngineResponse(statusCode: 0);
          }
          if (type == EngineCommandType.brushPresetList) {
            final writer = BinaryWriter();
            writer.writeList(['Pencil'], writer.writeStringUtf8);
            return EngineResponse(statusCode: 0, payload: writer.toBytes());
          }
          return const EngineResponse(statusCode: 0);
        },
      );
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => engine)],
      );
      addTearDown(container.dispose);

      final controller = container.read(
        rightPanelBrushControllerProvider.notifier,
      );
      await controller.activateEraserTool();
      await controller.loadPreset('Pencil');

      final state = container.read(rightPanelBrushControllerProvider);
      expect(state.selectedPresetName, 'Pencil');
      expect(state.settings.name, 'Pencil');
      expect(state.settings.type, BrushType.texture);
      expect(
        state.settings.brushTipUri,
        'assets://brush_resources/graphite_grain.abtt',
      );
      expect(
        state.settings.maskUri,
        'assets://brush_resources/brush_noise.png',
      );

      final applied = BrushSettings.readFrom(
        BinaryReader(appliedPayloads.last),
      );
      expect(applied.name, 'Pencil');
      expect(applied.type, BrushType.eraser);
      expect(applied.blendMode, BrushBlendMode.normal);
      expect(
        applied.brushTipUri,
        'assets://brush_resources/graphite_grain.abtt',
      );
      expect(applied.maskUri, 'assets://brush_resources/brush_noise.png');
      expect(applied.size.baseValue, closeTo(61.0, 0.0001));
    },
  );

  test(
    'resetSelectedPreset reloads selected preset and keeps opaque paint color',
    () async {
      final loadedPresetNames = <String>[];
      final appliedPayloads = <Uint8List>[];
      final engine = _FakeEngineService(
        onInvoke: (type, payload) {
          if (type == EngineCommandType.brushPresetLoad) {
            final reader = BinaryReader(payload!);
            loadedPresetNames.add(reader.readStringUtf8());
            final writer = BinaryWriter();
            BrushSettings.defaults()
                .copyWith(
                  name: 'Soft Round',
                  accumulationMode: AccumulationMode.sweptSoftMask,
                )
                .writeTo(writer);
            return EngineResponse(statusCode: 0, payload: writer.toBytes());
          }
          if (type == EngineCommandType.brushSettingsSet) {
            appliedPayloads.add(payload!);
          }
          if (type == EngineCommandType.brushPresetList) {
            final writer = BinaryWriter();
            writer.writeList([
              'HardRound',
              'SoftRound',
            ], writer.writeStringUtf8);
            return EngineResponse(statusCode: 0, payload: writer.toBytes());
          }
          return const EngineResponse(statusCode: 0);
        },
      );
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => engine)],
      );
      addTearDown(container.dispose);

      final controller = container.read(
        rightPanelBrushControllerProvider.notifier,
      );
      await controller.applySettings(
        const BrushSettings(
          name: 'Blur Tool',
          type: BrushType.blur,
          color: BrushColor(r: 0.2, g: 0.3, b: 0.4, a: 0.0),
        ),
      );
      await controller.loadPreset('SoftRound');
      await controller.updateSetting(
        (current) =>
            current.copyWith(size: const ParameterSettings(baseValue: 99.0)),
      );
      await controller.resetSelectedPreset();

      final state = container.read(rightPanelBrushControllerProvider);
      expect(loadedPresetNames, ['SoftRound', 'SoftRound']);
      expect(state.selectedPresetName, 'SoftRound');
      expect(state.settings.name, 'Soft Round');
      expect(state.settings.color.a, 1.0);
      final applied = BrushSettings.readFrom(
        BinaryReader(appliedPayloads.last),
      );
      expect(applied.accumulationMode, AccumulationMode.sweptSoftMask);
      expect(applied.color.a, 1.0);
    },
  );

  test(
    'smudge tool loads hidden preset, applies transparent settings, and restores paint',
    () async {
      final appliedPayloads = <Uint8List>[];
      final loadedPresetNames = <String>[];
      final engine = _FakeEngineService(
        onInvoke: (type, payload) {
          if (type == EngineCommandType.brushPresetLoad) {
            loadedPresetNames.add(BinaryReader(payload!).readStringUtf8());
            final writer = BinaryWriter();
            const BrushSettings(
              name: 'Smudge',
              type: BrushType.smudge,
              size: ParameterSettings(baseValue: 31.0),
              smudge: SmudgeSettings(pickup: ParameterSettings(baseValue: 0.7)),
              color: BrushColor(r: 1.0, g: 1.0, b: 1.0, a: 1.0),
            ).writeTo(writer);
            return EngineResponse(statusCode: 0, payload: writer.toBytes());
          }
          if (type == EngineCommandType.brushSettingsSet) {
            appliedPayloads.add(payload!);
          }
          return const EngineResponse(statusCode: 0);
        },
      );
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => engine)],
      );
      addTearDown(container.dispose);

      final controller = container.read(
        rightPanelBrushControllerProvider.notifier,
      );
      await controller.applySettings(
        const BrushSettings(
          type: BrushType.texture,
          color: BrushColor(r: 0.2, g: 0.3, b: 0.4, a: 1.0),
        ),
      );
      await controller.activateSmudgeTool();

      final smudgeState = container.read(rightPanelBrushControllerProvider);
      expect(loadedPresetNames, ['Smudge']);
      expect(smudgeState.settings.type, BrushType.smudge);
      expect(smudgeState.settings.color.a, 0.0);
      expect(smudgeState.settings.size.baseValue, closeTo(31.0, 0.0001));
      expect(
        smudgeState.settings.smudge.pickup.baseValue,
        closeTo(0.7, 0.0001),
      );
      expect(smudgeState.settings.brushTipUri, isEmpty);
      expect(smudgeState.settings.maskUri, isEmpty);

      final smudgeReader = BinaryReader(appliedPayloads.last);
      final appliedSmudge = BrushSettings.readFrom(smudgeReader);
      expect(appliedSmudge.type, BrushType.smudge);
      expect(appliedSmudge.color.a, 0.0);

      await controller.syncPrimaryColor(const EditorColor(0xFF3366AA));
      expect(
        container.read(rightPanelBrushControllerProvider).settings.color.a,
        0.0,
      );

      await controller.activatePaintTool();
      final restored = container
          .read(rightPanelBrushControllerProvider)
          .settings;
      expect(restored.type, BrushType.texture);
      expect(restored.color.r, closeTo(0x33 / 255.0, 0.0001));
      expect(restored.color.g, closeTo(0x66 / 255.0, 0.0001));
      expect(restored.color.b, closeTo(0xAA / 255.0, 0.0001));
      expect(restored.color.a, 1.0);
    },
  );

  test(
    'blur tool loads hidden preset, applies transparent settings, and keeps its own cache',
    () async {
      final appliedPayloads = <Uint8List>[];
      final loadedPresetNames = <String>[];
      final engine = _FakeEngineService(
        onInvoke: (type, payload) {
          if (type == EngineCommandType.brushPresetLoad) {
            loadedPresetNames.add(BinaryReader(payload!).readStringUtf8());
            final writer = BinaryWriter();
            const BrushSettings(
              name: 'Blur',
              type: BrushType.blur,
              blur: BlurSettings(
                strength: ParameterSettings(baseValue: 0.62),
                radius: ParameterSettings(baseValue: 0.28),
              ),
              color: BrushColor(r: 1.0, g: 1.0, b: 1.0, a: 1.0),
            ).writeTo(writer);
            return EngineResponse(statusCode: 0, payload: writer.toBytes());
          }
          if (type == EngineCommandType.brushSettingsSet) {
            appliedPayloads.add(payload!);
          }
          return const EngineResponse(statusCode: 0);
        },
      );
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => engine)],
      );
      addTearDown(container.dispose);

      final controller = container.read(
        rightPanelBrushControllerProvider.notifier,
      );
      await controller.applySettings(
        const BrushSettings(
          type: BrushType.texture,
          color: BrushColor(r: 0.2, g: 0.3, b: 0.4, a: 1.0),
        ),
      );
      await controller.activateBlurTool();

      final blurState = container.read(rightPanelBrushControllerProvider);
      expect(loadedPresetNames, ['Blur']);
      expect(blurState.settings.type, BrushType.blur);
      expect(blurState.settings.color.a, 0.0);
      expect(blurState.settings.blur.strength.baseValue, closeTo(0.62, 0.0001));
      expect(blurState.settings.blur.radius.baseValue, closeTo(0.28, 0.0001));

      await controller.updateSetting(
        (current) => current.copyWith(
          blur: current.blur.copyWith(
            strength: current.blur.strength.copyWith(baseValue: 0.4),
          ),
        ),
      );
      await controller.activatePaintTool();
      await controller.activateBlurTool();

      final restoredBlur = container.read(rightPanelBrushControllerProvider);
      expect(restoredBlur.settings.type, BrushType.blur);
      expect(
        restoredBlur.settings.blur.strength.baseValue,
        closeTo(0.4, 0.0001),
      );

      final appliedBlur = BrushSettings.readFrom(
        BinaryReader(appliedPayloads.last),
      );
      expect(appliedBlur.type, BrushType.blur);
      expect(appliedBlur.color.a, 0.0);
    },
  );

  test(
    'liquify tool loads hidden preset, applies transparent settings, and keeps its own cache',
    () async {
      final appliedPayloads = <Uint8List>[];
      final loadedPresetNames = <String>[];
      final engine = _FakeEngineService(
        onInvoke: (type, payload) {
          if (type == EngineCommandType.brushPresetLoad) {
            loadedPresetNames.add(BinaryReader(payload!).readStringUtf8());
            final writer = BinaryWriter();
            const BrushSettings(
              name: 'Liquify',
              type: BrushType.liquify,
              liquify: LiquifySettings(
                mode: LiquifyMode.twirlClockwise,
                strength: ParameterSettings(baseValue: 0.62),
                radius: ParameterSettings(baseValue: 0.28),
              ),
              color: BrushColor(r: 1.0, g: 1.0, b: 1.0, a: 1.0),
            ).writeTo(writer);
            return EngineResponse(statusCode: 0, payload: writer.toBytes());
          }
          if (type == EngineCommandType.brushSettingsSet) {
            appliedPayloads.add(payload!);
          }
          return const EngineResponse(statusCode: 0);
        },
      );
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => engine)],
      );
      addTearDown(container.dispose);

      final controller = container.read(
        rightPanelBrushControllerProvider.notifier,
      );
      await controller.applySettings(
        const BrushSettings(
          type: BrushType.texture,
          color: BrushColor(r: 0.2, g: 0.3, b: 0.4, a: 1.0),
        ),
      );
      await controller.activateLiquifyTool();

      final liquifyState = container.read(rightPanelBrushControllerProvider);
      expect(loadedPresetNames, ['Liquify']);
      expect(liquifyState.settings.type, BrushType.liquify);
      expect(liquifyState.settings.color.a, 0.0);
      expect(liquifyState.settings.liquify.mode, LiquifyMode.twirlClockwise);
      expect(
        liquifyState.settings.liquify.strength.baseValue,
        closeTo(0.62, 0.0001),
      );
      expect(
        liquifyState.settings.liquify.radius.baseValue,
        closeTo(0.28, 0.0001),
      );

      await controller.updateSetting(
        (current) => current.copyWith(
          liquify: current.liquify.copyWith(
            mode: LiquifyMode.bloat,
            strength: current.liquify.strength.copyWith(baseValue: 0.4),
          ),
        ),
      );
      await controller.activatePaintTool();
      await controller.activateLiquifyTool();

      final restoredLiquify = container.read(rightPanelBrushControllerProvider);
      expect(restoredLiquify.settings.type, BrushType.liquify);
      expect(restoredLiquify.settings.liquify.mode, LiquifyMode.bloat);
      expect(
        restoredLiquify.settings.liquify.strength.baseValue,
        closeTo(0.4, 0.0001),
      );

      final appliedLiquify = BrushSettings.readFrom(
        BinaryReader(appliedPayloads.last),
      );
      expect(appliedLiquify.type, BrushType.liquify);
      expect(appliedLiquify.color.a, 0.0);
      expect(appliedLiquify.liquify.mode, LiquifyMode.bloat);
    },
  );

  test(
    'smudge fallback does not inherit current paint brush settings',
    () async {
      final appliedPayloads = <Uint8List>[];
      final engine = _FakeEngineService(
        onInvoke: (type, payload) {
          if (type == EngineCommandType.brushPresetLoad) {
            return const EngineResponse(statusCode: 1);
          }
          if (type == EngineCommandType.brushSettingsSet) {
            appliedPayloads.add(payload!);
          }
          return const EngineResponse(statusCode: 0);
        },
      );
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => engine)],
      );
      addTearDown(container.dispose);

      final controller = container.read(
        rightPanelBrushControllerProvider.notifier,
      );
      await controller.applySettings(
        BrushSettings.defaults().copyWith(
          size: const ParameterSettings(baseValue: 93.0),
          hardness: const ParameterSettings(baseValue: 0.12),
          spacing: const ParameterSettings(baseValue: 0.19),
          smoothing: 0.73,
        ),
      );
      await controller.activateSmudgeTool();

      final smudgeState = container.read(rightPanelBrushControllerProvider);
      expect(smudgeState.settings.type, BrushType.smudge);
      expect(smudgeState.settings.size.baseValue, closeTo(42.0, 0.0001));
      expect(smudgeState.settings.hardness.baseValue, closeTo(0.35, 0.0001));
      expect(smudgeState.settings.spacing.baseValue, closeTo(0.025, 0.0001));
      expect(smudgeState.settings.smoothing, closeTo(0.0, 0.0001));

      final appliedSmudge = BrushSettings.readFrom(
        BinaryReader(appliedPayloads.last),
      );
      expect(appliedSmudge.size.baseValue, closeTo(42.0, 0.0001));
    },
  );

  test('eraser applies shared paint preset settings as erase mode', () async {
    final appliedPayloads = <Uint8List>[];
    final engine = _FakeEngineService(
      onInvoke: (type, payload) {
        if (type == EngineCommandType.brushSettingsSet) {
          appliedPayloads.add(payload!);
        }
        return const EngineResponse(statusCode: 0);
      },
    );
    final container = ProviderContainer.test(
      overrides: [engineServiceProvider.overrideWith(() => engine)],
    );
    addTearDown(container.dispose);

    final controller = container.read(
      rightPanelBrushControllerProvider.notifier,
    );
    await controller.applySettings(
      const BrushSettings(
        name: 'Paint Brush',
        type: BrushType.texture,
        blendMode: BrushBlendMode.multiply,
        brushTipUri: 'assets://brush_resources/graphite_grain.abtt',
        maskUri: 'assets://brush_resources/brush_noise.png',
        size: ParameterSettings(baseValue: 47.0),
        hardness: ParameterSettings(baseValue: 0.42),
        colorMix: ColorMixSettings(mix: ParameterSettings(baseValue: 0.6)),
        color: BrushColor(r: 0.2, g: 0.3, b: 0.4, a: 1.0),
      ),
    );
    await controller.activateEraserTool();

    final eraser = container.read(rightPanelBrushControllerProvider).settings;
    expect(eraser.name, 'Paint Brush');
    expect(eraser.type, BrushType.texture);
    expect(eraser.blendMode, BrushBlendMode.multiply);
    expect(eraser.size.baseValue, closeTo(47.0, 0.0001));
    expect(eraser.hardness.baseValue, closeTo(0.42, 0.0001));
    expect(eraser.colorMix.mix.baseValue, 0.6);
    expect(eraser.brushTipUri, 'assets://brush_resources/graphite_grain.abtt');
    expect(eraser.maskUri, 'assets://brush_resources/brush_noise.png');

    final appliedEraser = BrushSettings.readFrom(
      BinaryReader(appliedPayloads.last),
    );
    expect(appliedEraser.type, BrushType.eraser);
    expect(appliedEraser.blendMode, BrushBlendMode.normal);
    expect(
      appliedEraser.brushTipUri,
      'assets://brush_resources/graphite_grain.abtt',
    );
    expect(appliedEraser.maskUri, 'assets://brush_resources/brush_noise.png');
    expect(appliedEraser.colorMix.mix.baseValue, closeTo(0.6, 0.0001));

    await controller.updateSetting(
      (current) =>
          current.copyWith(size: const ParameterSettings(baseValue: 12.0)),
    );
    await controller.activatePaintTool();
    await controller.updateSetting(
      (current) =>
          current.copyWith(size: const ParameterSettings(baseValue: 91.0)),
    );
    await controller.activateEraserTool();

    final sharedEraser = container
        .read(rightPanelBrushControllerProvider)
        .settings;
    expect(sharedEraser.type, BrushType.texture);
    expect(sharedEraser.size.baseValue, closeTo(91.0, 0.0001));

    final reappliedEraser = BrushSettings.readFrom(
      BinaryReader(appliedPayloads.last),
    );
    expect(reappliedEraser.type, BrushType.eraser);
    expect(reappliedEraser.size.baseValue, closeTo(91.0, 0.0001));
    expect(reappliedEraser.blendMode, BrushBlendMode.normal);
  });

  test(
    'preset save rename delete use bridge commands and refresh list',
    () async {
      final calls = <EngineCommandType>[];
      final savedNames = <String>[];
      final renamed = <(String, String)>[];
      final deleted = <String>[];
      var presetNames = ['HardRound'];
      final engine = _FakeEngineService(
        onInvoke: (type, payload) {
          calls.add(type);
          if (type == EngineCommandType.brushPresetSave) {
            final reader = BinaryReader(payload!);
            expect(reader.readU32(), 1);
            final name = reader.readStringUtf8();
            savedNames.add(name);
            final settings = BrushSettings.readFrom(reader);
            expect(settings.name, name);
            presetNames = [...presetNames, name];
            return const EngineResponse(statusCode: 0);
          }
          if (type == EngineCommandType.brushPresetRename) {
            final reader = BinaryReader(payload!);
            expect(reader.readU32(), 1);
            final oldName = reader.readStringUtf8();
            final newName = reader.readStringUtf8();
            renamed.add((oldName, newName));
            presetNames = [
              for (final name in presetNames)
                if (name == oldName) newName else name,
            ];
            return const EngineResponse(statusCode: 0);
          }
          if (type == EngineCommandType.brushPresetDelete) {
            final reader = BinaryReader(payload!);
            expect(reader.readU32(), 1);
            final name = reader.readStringUtf8();
            deleted.add(name);
            presetNames = [
              for (final preset in presetNames)
                if (preset != name) preset,
            ];
            return const EngineResponse(statusCode: 0);
          }
          if (type == EngineCommandType.brushPresetList) {
            final writer = BinaryWriter();
            writer.writeList(presetNames, writer.writeStringUtf8);
            return EngineResponse(statusCode: 0, payload: writer.toBytes());
          }
          return const EngineResponse(statusCode: 0);
        },
      );
      final container = ProviderContainer.test(
        overrides: [engineServiceProvider.overrideWith(() => engine)],
      );
      addTearDown(container.dispose);
      final controller = container.read(
        rightPanelBrushControllerProvider.notifier,
      );

      await controller.savePreset('My Brush');
      await controller.renamePreset('My Brush', 'Better Brush');
      await controller.deletePreset('Better Brush');

      expect(savedNames, ['My Brush']);
      expect(renamed, [('My Brush', 'Better Brush')]);
      expect(deleted, ['Better Brush']);
      expect(
        calls,
        containsAll(<EngineCommandType>[
          EngineCommandType.brushPresetSave,
          EngineCommandType.brushPresetRename,
          EngineCommandType.brushPresetDelete,
          EngineCommandType.brushSettingsSet,
        ]),
      );
    },
  );
}

class _FakeEngineService extends EngineService {
  _FakeEngineService({required this.onInvoke});

  final FutureOr<EngineResponse> Function(
    EngineCommandType type,
    Uint8List? payload,
  )
  onInvoke;

  @override
  EngineState build() => const EngineState(
    initialized: true,
    textureId: 1,
    engineDefaults: defaultEngineDefaultsFixture,
  );

  @override
  Future<EngineResponse> getBrushSettingsCommand() async =>
      onInvoke(EngineCommandType.brushSettingsGet, null);

  @override
  Future<EngineResponse> setBrushSettingsCommand(Uint8List payload) async =>
      onInvoke(EngineCommandType.brushSettingsSet, payload);

  @override
  Future<EngineResponse> listBrushPresetsCommand() async =>
      onInvoke(EngineCommandType.brushPresetList, null);

  @override
  Future<EngineResponse> loadBrushPresetCommand(Uint8List payload) async =>
      onInvoke(EngineCommandType.brushPresetLoad, payload);

  @override
  Future<EngineResponse> saveBrushPresetCommand(Uint8List payload) async =>
      onInvoke(EngineCommandType.brushPresetSave, payload);

  @override
  Future<EngineResponse> renameBrushPresetCommand(Uint8List payload) async =>
      onInvoke(EngineCommandType.brushPresetRename, payload);

  @override
  Future<EngineResponse> deleteBrushPresetCommand(Uint8List payload) async =>
      onInvoke(EngineCommandType.brushPresetDelete, payload);

  @override
  Future<EngineResponse> previewBrushAssetCommand(Uint8List payload) async =>
      onInvoke(EngineCommandType.brushAssetPreview, payload);
}
