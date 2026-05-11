import 'package:msgpack_codec/msgpack_codec.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

import 'engine_service.dart';
import 'brush_settings.dart';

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
      final map = msgPack.decode(response.payload!) as Map;
      return BrushSettings.fromMap(
        Map<String, dynamic>.from(map.map((k, v) => MapEntry(k.toString(), v))),
      );
    } catch (_) {
      return null;
    }
  }

  Future<bool> apply(BrushSettings settings) async {
    final map = settings.toMap();
    final payload = msgPack.encode(map);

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
      final decoded = msgPack.decode(response.payload!);
      if (decoded is! List) {
        throw StateError('Brush preset response payload is not a list.');
      }
      return decoded.map((it) => it.toString()).toList(growable: false);
    } catch (error) {
      throw StateError('Failed to decode brush preset list: $error');
    }
  }

  Future<BrushSettings?> loadPresetByName(String presetName) async {
    final payload = msgPack.encode({'name': presetName});
    final response = await _engine.invokeEngineCommand(
      EngineCommandType.brushPresetLoad,
      payload: payload,
    );
    if (!response.isSuccess) {
      return null;
    }
    return load();
  }
}
