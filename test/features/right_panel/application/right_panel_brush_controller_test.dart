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
}

class _FakeEngineService extends EngineService {
  _FakeEngineService({required this.onInvoke});

  final FutureOr<EngineResponse> Function(
    EngineCommandType type,
    Uint8List? payload,
  )
  onInvoke;

  @override
  EngineState build() => const EngineState(initialized: true, textureId: 1);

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
}
