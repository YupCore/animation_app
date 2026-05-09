import 'package:msgpack_codec/msgpack_codec.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

import 'engine_service.dart';
import 'brush_settings.dart';

part 'brush_settings_service.g.dart';

/// Service for managing brush settings communication with the native engine.
///
/// Uses MessagePack encoding for efficient binary serialization of brush
/// settings data sent across the Flutter-native boundary.
@Riverpod(keepAlive: true)
class BrushSettingsService extends _$BrushSettingsService {
  @override
  BrushSettings build() => BrushSettings.defaults();

  /// Loads brush settings from the native engine.
  ///
  /// Uses the [EngineCommandType.brushSettings] command to retrieve
  /// current settings. Returns the loaded settings or default settings
  /// on failure.
  Future<BrushSettings> loadFromEngine(EngineService engineService) async {
    final response = await engineService.invokeEngineCommand(
      EngineCommandType.brushSettingsGet,
    );

    if (!response.isSuccess || response.payload == null) {
      return state;
    }

    try {
      final map = msgPack.decode(response.payload!) as Map;
      final settings = BrushSettings.fromMap(
        Map<String, dynamic>.from(map.map((k, v) => MapEntry(k.toString(), v))),
      );
      state = settings;
      return settings;
    } catch (_) {
      return state;
    }
  }

  /// Sends brush settings to the native engine.
  ///
  /// Uses the [EngineCommandType.brushSettings] command with a MessagePack
  /// encoded payload containing the settings data.
  ///
  /// Returns true if the settings were successfully applied.
  Future<bool> applyToEngine(
    BrushSettings settings,
    EngineService engineService,
  ) async {
    final map = settings.toMap();
    final payload = msgPack.encode(map);

    final response = await engineService.invokeEngineCommand(
      EngineCommandType.brushSettingsSet,
      payload: payload,
    );

    if (response.isSuccess) {
      state = settings;
      return true;
    }
    return false;
  }

  /// Updates a single property of the current brush settings.
  ///
  /// Convenience method that updates one field and sends the updated
  /// settings to the engine.
  Future<bool> updateProperty(
    BrushSettings Function(BrushSettings) updater,
    EngineService engineService,
  ) async {
    final updated = updater(state);
    return applyToEngine(updated, engineService);
  }

  Future<List<String>> listPresets(EngineService engineService) async {
    final response = await engineService.invokeEngineCommand(
      EngineCommandType.brushPresetList,
    );
    if (!response.isSuccess || response.payload == null) {
      return const [];
    }

    try {
      final decoded = msgPack.decode(response.payload!);
      if (decoded is! List) return const [];
      return decoded.map((it) => it.toString()).toList(growable: false);
    } catch (_) {
      return const [];
    }
  }

  Future<BrushSettings?> loadPresetByName(
    String presetName,
    EngineService engineService,
  ) async {
    final payload = msgPack.encode({'name': presetName});
    final response = await engineService.invokeEngineCommand(
      EngineCommandType.brushPresetLoad,
      payload: payload,
    );
    if (!response.isSuccess) {
      return null;
    }
    return loadFromEngine(engineService);
  }
}
