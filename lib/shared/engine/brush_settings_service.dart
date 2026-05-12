import 'package:riverpod_annotation/riverpod_annotation.dart';

import 'binary/binary_reader.dart';
import 'binary/binary_writer.dart';
import 'brush_settings.dart';
import 'engine_service.dart';

part 'brush_settings_service.g.dart';

@Riverpod(keepAlive: true)
BrushSettingsBridgeClient brushSettingsBridgeClient(Ref ref) =>
    BrushSettingsBridgeClient(ref);

class BrushSettingsBridgeClient {
  const BrushSettingsBridgeClient(this._ref);

  final Ref _ref;

  EngineService get _engine => _ref.read(engineServiceProvider.notifier);

  Future<BrushSettings?> load() async {
    final response = await _engine.invokeEngineCommand(
      EngineCommandType.brushSettingsGet,
    );

    if (!response.isSuccess || response.payload == null) {
      return null;
    }

    try {
      final reader = BinaryReader(response.payload!);
      final settings = BrushSettings.readFrom(reader);
      if (!reader.isAtEnd) {
        throw StateError('Brush settings payload has trailing bytes.');
      }
      return settings;
    } catch (error) {
      throw StateError('Failed to decode brush settings payload: $error');
    }
  }

  Future<bool> apply(BrushSettings settings) async {
    final writer = BinaryWriter();
    settings.writeTo(writer);
    final payload = writer.toBytes();

    final response = await _engine.invokeEngineCommand(
      EngineCommandType.brushSettingsSet,
      payload: payload,
    );

    return response.isSuccess;
  }

  Future<List<String>> listPresets() async {
    final response = await _engine.invokeEngineCommand(
      EngineCommandType.brushPresetList,
    );
    if (!response.isSuccess || response.payload == null) {
      throw StateError('Failed to fetch brush presets from engine.');
    }

    try {
      final reader = BinaryReader(response.payload!);
      final names = reader.readList(reader.readStringUtf8);
      if (!reader.isAtEnd) {
        throw StateError('Brush preset list payload has trailing bytes.');
      }
      return names;
    } catch (error) {
      throw StateError('Failed to decode brush preset list: $error');
    }
  }

  Future<BrushSettings?> loadPresetByName(String presetName) async {
    final writer = BinaryWriter()..writeStringUtf8(presetName);
    final response = await _engine.invokeEngineCommand(
      EngineCommandType.brushPresetLoad,
      payload: writer.toBytes(),
    );
    if (!response.isSuccess || response.payload == null) {
      return null;
    }

    try {
      final reader = BinaryReader(response.payload!);
      final settings = BrushSettings.readFrom(reader);
      if (!reader.isAtEnd) {
        throw StateError('Brush preset payload has trailing bytes.');
      }
      return settings;
    } catch (error) {
      throw StateError('Failed to decode brush preset payload: $error');
    }
  }
}
