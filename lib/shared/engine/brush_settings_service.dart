import 'dart:typed_data';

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
  static const int _commandPayloadVersion = 1;

  EngineService get _engine => _ref.read(engineServiceProvider.notifier);

  Future<BrushSettings?> load() async {
    final response = await _engine.getBrushSettingsCommand();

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

    final response = await _engine.setBrushSettingsCommand(payload);

    return response.isSuccess;
  }

  Future<List<String>> listPresets() async {
    final response = await _engine.listBrushPresetsCommand();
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
    final response = await _engine.loadBrushPresetCommand(writer.toBytes());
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

  Future<void> savePreset(String presetName, BrushSettings settings) async {
    final writer = BinaryWriter()
      ..writeU32(_commandPayloadVersion)
      ..writeStringUtf8(presetName);
    settings.copyWith(name: presetName).writeTo(writer);
    final response = await _engine.saveBrushPresetCommand(writer.toBytes());
    _throwIfCommandFailed(response, 'save brush preset "$presetName"');
  }

  Future<void> renamePreset(String oldName, String newName) async {
    final writer = BinaryWriter()
      ..writeU32(_commandPayloadVersion)
      ..writeStringUtf8(oldName)
      ..writeStringUtf8(newName);
    final response = await _engine.renameBrushPresetCommand(writer.toBytes());
    _throwIfCommandFailed(response, 'rename brush preset "$oldName"');
  }

  Future<void> deletePreset(String presetName) async {
    final writer = BinaryWriter()
      ..writeU32(_commandPayloadVersion)
      ..writeStringUtf8(presetName);
    final response = await _engine.deleteBrushPresetCommand(writer.toBytes());
    _throwIfCommandFailed(response, 'delete brush preset "$presetName"');
  }

  Future<BrushAssetPreview> previewAsset(
    BrushAssetPreviewRequest request,
  ) async {
    final writer = BinaryWriter()
      ..writeU32(_commandPayloadVersion)
      ..writeU32(request.kind.value)
      ..writeU32(request.outputSize)
      ..writeU32(request.maxPreviewFrames)
      ..writeStringUtf8(request.uri);
    final response = await _engine.previewBrushAssetCommand(writer.toBytes());
    _throwIfCommandFailed(response, 'preview brush asset');
    final payload = response.payload;
    if (payload == null || payload.isEmpty) {
      throw StateError('Brush asset preview command returned no payload.');
    }
    try {
      final reader = BinaryReader(payload);
      final preview = BrushAssetPreview.readFrom(reader);
      if (!reader.isAtEnd) {
        throw StateError('Brush asset preview payload has trailing bytes.');
      }
      return preview;
    } catch (error) {
      throw StateError('Failed to decode brush asset preview: $error');
    }
  }

  void _throwIfCommandFailed(EngineResponse response, String operation) {
    if (response.isSuccess) {
      return;
    }
    final transport = response.failure;
    if (transport != null) {
      throw StateError('$operation failed: ${transport.message}');
    }
    throw StateError(
      '$operation failed with status ${response.statusCode}'
      '${response.errorMessage == null ? '' : ': ${response.errorMessage}'}',
    );
  }
}

enum BrushAssetKind {
  tip(0),
  mask(1);

  const BrushAssetKind(this.value);
  final int value;
}

class BrushAssetPreviewRequest {
  const BrushAssetPreviewRequest({
    required this.kind,
    required this.uri,
    required this.cacheKey,
    this.outputSize = 64,
    this.maxPreviewFrames = 24,
  });

  final BrushAssetKind kind;
  final String uri;
  final String cacheKey;
  final int outputSize;
  final int maxPreviewFrames;

  @override
  bool operator ==(Object other) {
    return other is BrushAssetPreviewRequest &&
        other.kind == kind &&
        other.uri == uri &&
        other.cacheKey == cacheKey &&
        other.outputSize == outputSize &&
        other.maxPreviewFrames == maxPreviewFrames;
  }

  @override
  int get hashCode =>
      Object.hash(kind, uri, cacheKey, outputSize, maxPreviewFrames);
}

class BrushAssetPreview {
  const BrushAssetPreview({
    required this.uri,
    required this.name,
    required this.width,
    required this.height,
    required this.layerCount,
    required this.previewFrameCount,
    required this.selectionMode,
    required this.frames,
  });

  final String uri;
  final String name;
  final int width;
  final int height;
  final int layerCount;
  final int previewFrameCount;
  final int selectionMode;
  final List<BrushAssetPreviewFrame> frames;

  static BrushAssetPreview readFrom(BinaryReader reader) {
    final version = reader.readU32();
    if (version != 1) {
      throw FormatException(
        'Unsupported brush asset preview version $version.',
      );
    }
    final uri = reader.readStringUtf8();
    final name = reader.readStringUtf8();
    final width = reader.readU32();
    final height = reader.readU32();
    final layerCount = reader.readU32();
    final previewFrameCount = reader.readU32();
    final selectionMode = reader.readU32();
    final frames = reader.readList(
      () => BrushAssetPreviewFrame.readFrom(reader),
    );
    return BrushAssetPreview(
      uri: uri,
      name: name,
      width: width,
      height: height,
      layerCount: layerCount,
      previewFrameCount: previewFrameCount,
      selectionMode: selectionMode,
      frames: List.unmodifiable(frames),
    );
  }
}

class BrushAssetPreviewFrame {
  const BrushAssetPreviewFrame({
    required this.width,
    required this.height,
    required this.rgba8,
  });

  final int width;
  final int height;
  final Uint8List rgba8;

  static BrushAssetPreviewFrame readFrom(BinaryReader reader) {
    final width = reader.readU32();
    final height = reader.readU32();
    final bytes = Uint8List.fromList(reader.readList(reader.readU8));
    return BrushAssetPreviewFrame(width: width, height: height, rgba8: bytes);
  }
}
