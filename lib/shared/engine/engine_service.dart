import 'dart:convert';
import 'dart:io';

import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';
import 'package:path/path.dart' as p;
import 'package:path_provider/path_provider.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

import 'binary/binary_reader.dart';
import 'binary/binary_writer.dart';
import 'bridge_transport_metrics.dart';
import 'engine_defaults.dart';
import 'engine_audio_models.dart';
import 'engine_effect_package.dart';
import 'engine_export_models.dart';
import 'engine_frame_library.dart';
import 'engine_input.dart';
import 'engine_layer_effect_snapshot.dart';
import 'engine_layer_snapshot.dart';
import 'engine_media_models.dart';
import 'engine_presentation_status.dart';
import 'engine_project_snapshot.dart';
import 'engine_composition_settings.dart';
import 'engine_timeline_snapshot.dart';
import 'engine_viewport_debug_state.dart';
import 'engine_viewport_proxy_level.dart';
import 'engine_viewport_sampling_mode.dart';

export 'engine_media_models.dart';
export 'engine_export_models.dart';
export 'engine_audio_models.dart';
export 'engine_effect_package.dart';
export 'engine_layer_effect_snapshot.dart';

part 'engine_service.g.dart';

/// Command types for engine communication.
enum EngineCommandType {
  brushSettingsGet(0),
  brushSettingsSet(1),
  brushPresetList(2),
  brushPresetLoad(3),
  engineDefaultsGet(4),
  createFrameReference(7),
  setOnionSkinSettings(10),
  setPaintLayerExposureOptions(11),
  renameLayer(13),
  setLayerLabelSlot(14),
  setLayerVisible(15),
  setLayerFrameRange(16),
  deleteLayer(17),
  moveLayer(18),
  setLayerProperties(20),
  deleteRasterPayloadReferences(21),
  getRasterPayloadLibrary(22),
  deleteUnusedRasterPayloads(23),
  deleteLayerForUndo(24),
  deleteCompositionForUndo(25),
  restoreUndoSnapshot(26),
  createBlankFrameForUndo(27),
  duplicateDrawingForUndo(28),
  undoFrameCreation(29),
  redoFrameCreation(30),
  consumeBrushStrokeUndo(31),
  undoBrushStroke(32),
  redoBrushStroke(33),
  releaseBrushStrokeUndo(34),
  brushPresetSave(35),
  brushPresetRename(36),
  brushPresetDelete(37),
  brushAssetPreview(38),
  insertHoldFrameForUndo(39),
  clearExposureForUndo(40),
  setRasterExposureFrameRangeForUndo(41),
  batchEditRasterExposuresForUndo(42),
  releaseNativeUndoToken(43),
  togglePropertyAnimation(44),
  setPropertyKeyframe(45),
  deletePropertyKeyframes(46),
  movePropertyKeyframes(47),
  setKeyframeInterpolation(48),
  setKeyframeTangents(49),
  reloadShaders(50),
  setLayerAudioEnabled(51),
  setLayerBlendMode(52),
  captureStructuralUndoToken(53),
  setLayerSolidColor(54);

  const EngineCommandType(this.value);
  final int value;
}

class EngineRasterPayloadThumbnailRequest {
  const EngineRasterPayloadThumbnailRequest({
    required this.payloadId,
    required this.outputSize,
  });

  final int payloadId;
  final int outputSize;

  Map<String, Object?> toMethodChannelPayload() => <String, Object?>{
    'payloadId': payloadId,
    'outputSize': outputSize,
  };
}

class EngineRasterPayloadThumbnailHandle {
  const EngineRasterPayloadThumbnailHandle({
    required this.textureId,
    required this.width,
    required this.height,
  });

  final int textureId;
  final int width;
  final int height;

  static EngineRasterPayloadThumbnailHandle fromMethodChannelResult(
    Object? result,
  ) {
    if (result is! Map) {
      throw PlatformException(
        code: 'ENGINE_INVALID_RESPONSE',
        message:
            'Engine requestRasterPayloadThumbnail response has unexpected shape.',
        details: result,
      );
    }
    final textureId = result['textureId'];
    final width = result['width'];
    final height = result['height'];
    if (textureId is! int || width is! int || height is! int) {
      throw PlatformException(
        code: 'ENGINE_INVALID_RESPONSE',
        message:
            'Engine requestRasterPayloadThumbnail response missing texture fields.',
      );
    }
    return EngineRasterPayloadThumbnailHandle(
      textureId: textureId,
      width: width,
      height: height,
    );
  }
}

class EngineHardwareCapsReprobeResult {
  const EngineHardwareCapsReprobeResult({
    required this.statusCode,
    required this.cacheUsed,
    required this.reprobed,
    required this.reason,
    required this.capabilities,
  });

  final int statusCode;
  final bool cacheUsed;
  final bool reprobed;
  final String reason;
  final EngineHardwareCapabilities? capabilities;

  bool get succeeded => statusCode == 0;

  static EngineHardwareCapsReprobeResult fromMethodChannelResult(
    Object? result,
  ) {
    if (result is! Map) {
      throw PlatformException(
        code: 'ENGINE_INVALID_RESPONSE',
        message: 'Engine hardwareCapsReprobe response has unexpected shape.',
        details: result,
      );
    }

    final statusCode = result['statusCode'];
    final cacheUsed = result['cacheUsed'];
    final reprobed = result['reprobed'];
    final reason = result['reason'];
    final capabilitiesJson = result['capabilitiesJson'];
    if (statusCode is! int ||
        cacheUsed is! bool ||
        reprobed is! bool ||
        reason is! String ||
        capabilitiesJson is! String) {
      throw PlatformException(
        code: 'ENGINE_INVALID_RESPONSE',
        message: 'Engine hardwareCapsReprobe response missing fields.',
        details: result,
      );
    }

    return EngineHardwareCapsReprobeResult(
      statusCode: statusCode,
      cacheUsed: cacheUsed,
      reprobed: reprobed,
      reason: reason,
      capabilities: capabilitiesJson.trim().isEmpty
          ? null
          : EngineHardwareCapabilities.fromJsonString(capabilitiesJson),
    );
  }
}

class EngineHardwareCapabilities {
  const EngineHardwareCapabilities({
    required this.decode,
    required this.encode,
    required this.cpuArch,
    required this.capturedAtUnixMs,
  });

  final List<EngineDecodeCapabilityRow> decode;
  final List<EngineEncodeCapabilityRow> encode;
  final String cpuArch;
  final int capturedAtUnixMs;

  static EngineHardwareCapabilities fromJsonString(String source) {
    final decoded = jsonDecode(source);
    if (decoded is! Map<String, dynamic>) {
      throw const FormatException('Hardware capabilities JSON must be a map.');
    }
    final decodeRows = decoded['decode'];
    final encodeRows = decoded['encode'];
    return EngineHardwareCapabilities(
      decode: decodeRows is List
          ? List<EngineDecodeCapabilityRow>.unmodifiable(
              decodeRows.whereType<Map>().map(
                (row) => EngineDecodeCapabilityRow.fromJson(
                  row.cast<String, dynamic>(),
                ),
              ),
            )
          : const <EngineDecodeCapabilityRow>[],
      encode: encodeRows is List
          ? List<EngineEncodeCapabilityRow>.unmodifiable(
              encodeRows.whereType<Map>().map(
                (row) => EngineEncodeCapabilityRow.fromJson(
                  row.cast<String, dynamic>(),
                ),
              ),
            )
          : const <EngineEncodeCapabilityRow>[],
      cpuArch: decoded['cpu_arch'] is String
          ? decoded['cpu_arch'] as String
          : '',
      capturedAtUnixMs: decoded['captured_at_unix_ms'] is int
          ? decoded['captured_at_unix_ms'] as int
          : 0,
    );
  }
}

class EngineDecodeCapabilityRow {
  const EngineDecodeCapabilityRow({
    required this.codecId,
    required this.backend,
    required this.decoderId,
    required this.supported,
    required this.failureReason,
    required this.hwPixFmt,
    required this.sampleAsset,
  });

  final String codecId;
  final String backend;
  final String decoderId;
  final bool supported;
  final String failureReason;
  final String hwPixFmt;
  final String sampleAsset;

  factory EngineDecodeCapabilityRow.fromJson(Map<String, dynamic> json) {
    return EngineDecodeCapabilityRow(
      codecId: _readString(json, 'codec_id'),
      backend: _readString(json, 'backend'),
      decoderId: _readString(json, 'decoder_id'),
      supported: json['supported'] == true,
      failureReason: _readString(json, 'failure_reason'),
      hwPixFmt: _readString(json, 'hw_pix_fmt'),
      sampleAsset: _readString(json, 'sample_asset'),
    );
  }
}

class EngineEncodeCapabilityRow {
  const EngineEncodeCapabilityRow({
    required this.encoderId,
    required this.codecId,
    required this.supported,
    required this.failureReason,
    required this.chosenPixFmt,
  });

  final String encoderId;
  final String codecId;
  final bool supported;
  final String failureReason;
  final String chosenPixFmt;

  factory EngineEncodeCapabilityRow.fromJson(Map<String, dynamic> json) {
    return EngineEncodeCapabilityRow(
      encoderId: _readString(json, 'encoder_id'),
      codecId: _readString(json, 'codec_id'),
      supported: json['supported'] == true,
      failureReason: _readString(json, 'failure_reason'),
      chosenPixFmt: _readString(json, 'chosen_pix_fmt'),
    );
  }
}

String _readString(Map<String, dynamic> json, String key) {
  final value = json[key];
  return value is String ? value : '';
}

class EngineViewportCameraContext {
  const EngineViewportCameraContext({
    required this.viewportWidth,
    required this.viewportHeight,
    required this.compositionWidth,
    required this.compositionHeight,
    required this.devicePixelRatio,
  });

  final int viewportWidth;
  final int viewportHeight;
  final int compositionWidth;
  final int compositionHeight;
  final double devicePixelRatio;

  Map<String, Object?> toMethodChannelPayload() => <String, Object?>{
    'viewportWidth': viewportWidth,
    'viewportHeight': viewportHeight,
    'compositionWidth': compositionWidth,
    'compositionHeight': compositionHeight,
    'devicePixelRatio': devicePixelRatio,
  };
}

enum EngineTransformOverlayMode {
  rect(0),
  translate(1),
  rotate(2),
  scale(3);

  const EngineTransformOverlayMode(this.value);
  final int value;
}

enum EngineTransformOverlaySpace {
  local(0),
  world(1);

  const EngineTransformOverlaySpace(this.value);
  final int value;
}

enum EngineTransformTargetKind {
  layer(0),
  sourceInstance(1);

  const EngineTransformTargetKind(this.value);
  final int value;
}

enum EngineViewportTransformPickScope {
  frame(0),
  artwork(1);

  const EngineViewportTransformPickScope(this.value);
  final int value;
}

class EngineTransformOverlaySettings {
  const EngineTransformOverlaySettings({
    required this.enabled,
    required this.mode,
    required this.activeCompositionId,
    required this.activeLayerId,
    this.targetKind = EngineTransformTargetKind.layer,
    this.space = EngineTransformOverlaySpace.local,
    this.pivotCompensationEnabled = true,
    this.snapEnabled = false,
    this.maintainAspectRatioEnabled = false,
    this.translateSnap = 8.0,
    this.rotateSnapDegrees = 15.0,
    this.scaleSnap = 0.1,
  });

  final bool enabled;
  final EngineTransformOverlayMode mode;
  final int activeCompositionId;
  final int activeLayerId;
  final EngineTransformTargetKind targetKind;
  final EngineTransformOverlaySpace space;
  final bool pivotCompensationEnabled;
  final bool snapEnabled;
  final bool maintainAspectRatioEnabled;
  final double translateSnap;
  final double rotateSnapDegrees;
  final double scaleSnap;

  Map<String, Object?> toMethodChannelPayload() => <String, Object?>{
    'enabled': enabled,
    'mode': mode.value,
    'activeCompositionId': activeCompositionId,
    'activeLayerId': activeLayerId,
    'targetKind': targetKind.value,
    'space': space.value,
    'pivotCompensationEnabled': pivotCompensationEnabled,
    'snapEnabled': snapEnabled,
    'maintainAspectRatioEnabled': maintainAspectRatioEnabled,
    'translateSnap': translateSnap,
    'rotateSnapDegrees': rotateSnapDegrees,
    'scaleSnap': scaleSnap,
  };

  @override
  bool operator ==(Object other) {
    return other is EngineTransformOverlaySettings &&
        other.enabled == enabled &&
        other.mode == mode &&
        other.activeCompositionId == activeCompositionId &&
        other.activeLayerId == activeLayerId &&
        other.targetKind == targetKind &&
        other.space == space &&
        other.pivotCompensationEnabled == pivotCompensationEnabled &&
        other.snapEnabled == snapEnabled &&
        other.maintainAspectRatioEnabled == maintainAspectRatioEnabled &&
        other.translateSnap == translateSnap &&
        other.rotateSnapDegrees == rotateSnapDegrees &&
        other.scaleSnap == scaleSnap;
  }

  @override
  int get hashCode => Object.hash(
    enabled,
    mode,
    activeCompositionId,
    activeLayerId,
    targetKind,
    space,
    pivotCompensationEnabled,
    snapEnabled,
    maintainAspectRatioEnabled,
    translateSnap,
    rotateSnapDegrees,
    scaleSnap,
  );
}

class EngineViewportTransformPickResult {
  const EngineViewportTransformPickResult({
    required this.compositionId,
    required this.layerId,
    required this.layerKind,
    required this.scope,
    required this.targetKind,
    required this.sourceInstanceId,
    required this.drawingId,
  });

  final int compositionId;
  final int layerId;
  final EngineLayerKind layerKind;
  final EngineViewportTransformPickScope scope;
  final EngineTransformTargetKind targetKind;
  final int sourceInstanceId;
  final int drawingId;
}

class EngineTransformOverride {
  const EngineTransformOverride({
    required this.compositionId,
    required this.layerId,
    required this.targetKind,
    required this.sourceInstanceId,
    required this.anchorX,
    required this.anchorY,
    required this.positionX,
    required this.positionY,
    required this.scaleX,
    required this.scaleY,
    required this.rotationRadians,
  });

  final int compositionId;
  final int layerId;
  final EngineTransformTargetKind targetKind;
  final int sourceInstanceId;
  final double anchorX;
  final double anchorY;
  final double positionX;
  final double positionY;
  final double scaleX;
  final double scaleY;
  final double rotationRadians;

  Map<String, Object?> toMethodChannelPayload() => <String, Object?>{
    'compositionId': compositionId,
    'layerId': layerId,
    'targetKind': targetKind.value,
    'sourceInstanceId': sourceInstanceId,
    'anchorX': anchorX,
    'anchorY': anchorY,
    'positionX': positionX,
    'positionY': positionY,
    'scaleX': scaleX,
    'scaleY': scaleY,
    'rotationRadians': rotationRadians,
  };
}

enum EngineRasterCelEditOperation {
  move(0),
  pasteReference(1),
  delete(2);

  const EngineRasterCelEditOperation(this.value);
  final int value;
}

class EngineRasterCelEditSpan {
  const EngineRasterCelEditSpan({
    required this.sourceLayerId,
    required this.sourceStartFrame,
    required this.sourceLength,
    required this.drawingId,
    required this.targetLayerId,
    required this.targetStartFrame,
    required this.targetLength,
  });

  final int sourceLayerId;
  final int sourceStartFrame;
  final int sourceLength;
  final int drawingId;
  final int targetLayerId;
  final int targetStartFrame;
  final int targetLength;
}

/// Response from an engine command.
class EngineResponse {
  final int statusCode;
  final Uint8List? payload;
  final EngineCommandFailure? failure;
  final String? errorMessage;

  const EngineResponse({
    required this.statusCode,
    this.payload,
    this.failure,
    this.errorMessage,
  });

  bool get isSuccess => statusCode == 0 && failure == null;
}

enum EngineCommandFailureType {
  notInitialized,
  nullResponse,
  invalidResponse,
  platformError,
  channelError,
}

class EngineCommandFailure {
  const EngineCommandFailure({
    required this.type,
    required this.message,
    this.platformCode,
    this.details,
  });

  final EngineCommandFailureType type;
  final String message;
  final String? platformCode;
  final Object? details;
}

class EngineState {
  final bool initialized;
  final int textureId;
  final String? currentFilePath;
  final EngineProjectSnapshot? projectSnapshot;
  final EngineDefaults? engineDefaults;
  final EngineViewportDebugState viewportDebugState;

  const EngineState({
    required this.initialized,
    required this.textureId,
    this.currentFilePath,
    this.projectSnapshot,
    this.engineDefaults,
    this.viewportDebugState = const EngineViewportDebugState.disabled(),
  });

  const EngineState.initial()
    : initialized = false,
      textureId = -1,
      currentFilePath = null,
      projectSnapshot = null,
      engineDefaults = null,
      viewportDebugState = const EngineViewportDebugState.disabled();

  bool get projectReady =>
      projectSnapshot != null && projectSnapshot!.compositions.isNotEmpty;

  EngineState copyWith({
    bool? initialized,
    int? textureId,
    String? Function()? currentFilePath,
    EngineProjectSnapshot? Function()? projectSnapshot,
    EngineDefaults? Function()? engineDefaults,
    EngineViewportDebugState? viewportDebugState,
  }) => EngineState(
    initialized: initialized ?? this.initialized,
    textureId: textureId ?? this.textureId,
    currentFilePath: currentFilePath != null
        ? currentFilePath()
        : this.currentFilePath,
    projectSnapshot: projectSnapshot != null
        ? projectSnapshot()
        : this.projectSnapshot,
    engineDefaults: engineDefaults != null
        ? engineDefaults()
        : this.engineDefaults,
    viewportDebugState: viewportDebugState ?? this.viewportDebugState,
  );
}

@Riverpod(keepAlive: true)
class EngineService extends _$EngineService {
  static const _lifecycle = MethodChannel('engine/lifecycle');
  static const _input = MethodChannel('engine/input');
  static const _presentationEvents = EventChannel('engine/presentation_events');
  static const _exportEvents = EventChannel('engine/export_events');
  static const _engineStatusOk = 0;
  static const _commandPayloadVersion = 1;
  static const _propertyCommandPayloadVersion = 2;

  @override
  EngineState build() => const EngineState.initial();

  Stream<EnginePresentationEvent> get presentationEvents => _presentationEvents
      .receiveBroadcastStream()
      .map(EnginePresentationEvent.fromEvent);

  Stream<EngineMediaExportEvent> get exportEvents => _exportEvents
      .receiveBroadcastStream()
      .map(EngineMediaExportEvent.fromEvent);

  void _requireInitialized() {
    if (!state.initialized) {
      throw StateError('Engine is not initialized.');
    }
  }

  void _requireProjectReady() {
    _requireInitialized();
    if (!state.projectReady) {
      throw StateError('No active project.');
    }
  }

  Future<Object?> _invokeLifecycleResult(
    String operation, [
    Map<String, Object?>? payload,
  ]) async {
    final result = await _lifecycle.invokeMethod<Object>(operation, payload);
    final status = EngineCompositionSettings.statusCodeFromLifecycleResult(
      result,
    );
    _throwIfEngineStatusFailed(operation, status);
    return result;
  }

  Future<void> _invokeLifecycleStatus(
    String operation,
    Map<String, Object?> payload,
  ) async {
    final status = await _lifecycle.invokeMethod<int>(operation, payload);
    _throwIfEngineStatusFailed(operation, status);
  }

  EngineProjectSnapshot? _applyProjectSnapshotFromResult(Object? result) {
    final snapshot = EngineProjectSnapshot.tryReadFromLifecycleResult(result);
    if (snapshot != null) {
      state = state.copyWith(projectSnapshot: () => snapshot);
    }
    return snapshot;
  }

  int _readRequiredResponseId(Object? result, String operation, String key) {
    if (result is! Map) {
      throw PlatformException(
        code: 'ENGINE_INVALID_RESPONSE',
        message: 'Engine $operation response has unexpected shape.',
        details: result,
      );
    }
    final id = result[key];
    if (id is! int) {
      throw PlatformException(
        code: 'ENGINE_INVALID_RESPONSE',
        message: 'Engine $operation response missing $key.',
      );
    }
    return id;
  }

  List<Map<dynamic, dynamic>> _readRequiredLifecycleJsonList(
    Object? result, {
    required String operation,
    required String field,
  }) {
    if (result is! Map) {
      throw PlatformException(
        code: 'ENGINE_INVALID_RESPONSE',
        message: 'Engine $operation response has unexpected shape.',
        details: result,
      );
    }
    final source = result[field];
    if (source is! String) {
      throw PlatformException(
        code: 'ENGINE_INVALID_RESPONSE',
        message: 'Engine $operation response missing $field.',
        details: result,
      );
    }
    final decoded = jsonDecode(source);
    if (decoded is! List) {
      throw PlatformException(
        code: 'ENGINE_INVALID_RESPONSE',
        message: 'Engine $operation $field must decode to a list.',
        details: result,
      );
    }
    return [
      for (final entry in decoded)
        if (entry is Map)
          entry.cast<dynamic, dynamic>()
        else
          throw PlatformException(
            code: 'ENGINE_INVALID_RESPONSE',
            message: 'Engine $operation $field contains a non-object entry.',
            details: result,
          ),
    ];
  }

  Map<Object?, Object?> _readRequiredResponseMap(
    Object? result,
    String operation,
    String key,
  ) {
    if (result is! Map) {
      throw PlatformException(
        code: 'ENGINE_INVALID_RESPONSE',
        message: 'Engine $operation response has unexpected shape.',
        details: result,
      );
    }
    final value = result[key];
    if (value is! Map) {
      throw PlatformException(
        code: 'ENGINE_INVALID_RESPONSE',
        message: 'Engine $operation response missing $key map.',
        details: result,
      );
    }
    return value;
  }

  List<Object?> _readRequiredResponseList(
    Object? result,
    String operation,
    String key,
  ) {
    if (result is! Map) {
      throw PlatformException(
        code: 'ENGINE_INVALID_RESPONSE',
        message: 'Engine $operation response has unexpected shape.',
        details: result,
      );
    }
    final value = result[key];
    if (value is! List) {
      throw PlatformException(
        code: 'ENGINE_INVALID_RESPONSE',
        message: 'Engine $operation response missing $key list.',
        details: result,
      );
    }
    return value.cast<Object?>();
  }

  EngineTransformOverride _engineTransformOverrideFromMap(
    Map<Object?, Object?> map,
  ) {
    int readInt(String key) {
      final value = map[key];
      if (value is int) {
        return value;
      }
      throw PlatformException(
        code: 'ENGINE_INVALID_RESPONSE',
        message: 'Engine transform override missing $key.',
        details: map,
      );
    }

    double readDouble(String key) {
      final value = map[key];
      if (value is num) {
        return value.toDouble();
      }
      throw PlatformException(
        code: 'ENGINE_INVALID_RESPONSE',
        message: 'Engine transform override missing $key.',
        details: map,
      );
    }

    return EngineTransformOverride(
      compositionId: readInt('compositionId'),
      layerId: readInt('layerId'),
      targetKind: EngineTransformTargetKind.values.firstWhere(
        (kind) => kind.value == readInt('targetKind'),
        orElse: () => EngineTransformTargetKind.layer,
      ),
      sourceInstanceId: readInt('sourceInstanceId'),
      anchorX: readDouble('anchorX'),
      anchorY: readDouble('anchorY'),
      positionX: readDouble('positionX'),
      positionY: readDouble('positionY'),
      scaleX: readDouble('scaleX'),
      scaleY: readDouble('scaleY'),
      rotationRadians: readDouble('rotationRadians'),
    );
  }

  EngineViewportTransformPickResult? _engineViewportTransformPickResultFromMap(
    Object? result,
  ) {
    if (result is! Map) {
      throw PlatformException(
        code: 'ENGINE_INVALID_RESPONSE',
        message:
            'Engine pickViewportTransformTarget response has unexpected shape.',
        details: result,
      );
    }
    final pick = result['pick'];
    if (pick == null) {
      return null;
    }
    if (pick is! Map) {
      throw PlatformException(
        code: 'ENGINE_INVALID_RESPONSE',
        message:
            'Engine pickViewportTransformTarget response missing pick map.',
        details: result,
      );
    }

    int readInt(String key) {
      final value = pick[key];
      if (value is int) {
        return value;
      }
      throw PlatformException(
        code: 'ENGINE_INVALID_RESPONSE',
        message: 'Engine pickViewportTransformTarget missing $key.',
        details: pick,
      );
    }

    return EngineViewportTransformPickResult(
      compositionId: readInt('compositionId'),
      layerId: readInt('layerId'),
      layerKind: EngineLayerKind.fromValue(readInt('layerKind')),
      scope: EngineViewportTransformPickScope.values.firstWhere(
        (scope) => scope.value == readInt('scope'),
        orElse: () => EngineViewportTransformPickScope.frame,
      ),
      targetKind: EngineTransformTargetKind.values.firstWhere(
        (kind) => kind.value == readInt('targetKind'),
        orElse: () => EngineTransformTargetKind.layer,
      ),
      sourceInstanceId: readInt('sourceInstanceId'),
      drawingId: readInt('drawingId'),
    );
  }

  Future<int> init(int width, int height) async {
    if (state.initialized) return state.textureId;

    final prefsBasePath = await _nativePreferencesBasePath();
    final exeDir = p.dirname(Platform.resolvedExecutable);
    final assetsPath = p.join(exeDir, 'assets') + Platform.pathSeparator;
    final userEffectsPath = p.join(exeDir, 'assets', 'effects', 'user');

    final result = await _lifecycle.invokeMethod<Object>('init', {
      'width': width,
      'height': height,
      'assetsPath': assetsPath,
      'docsPath': prefsBasePath,
      'userEffectsPath': userEffectsPath,
    });

    final textureId = switch (result) {
      final int id => id,
      final Map<dynamic, dynamic> payload =>
        payload['textureId'] is int ? payload['textureId'] as int : -1,
      _ => -1,
    };
    final initialized = switch (result) {
      final Map<dynamic, dynamic> payload =>
        payload['initialized'] == true || textureId != -1,
      _ => textureId != -1,
    };
    final viewportDebugState = EngineViewportDebugState.fromMethodChannelResult(
      result is Map ? result['viewportDebugState'] : null,
    );
    if (initialized) {
      final defaults = await _loadEngineDefaults();
      state = EngineState(
        initialized: true,
        textureId: textureId,
        engineDefaults: defaults,
        viewportDebugState: viewportDebugState,
      );
    }
    return textureId;
  }

  Future<EngineDefaults> _loadEngineDefaults() async {
    final result = await _lifecycle.invokeMethod<Map<dynamic, dynamic>>(
      'engineCommand',
      {
        'type': EngineCommandType.engineDefaultsGet.value,
        'payload': Uint8List(0),
      },
    );
    if (result == null) {
      throw PlatformException(
        code: 'ENGINE_INVALID_RESPONSE',
        message: 'Engine returned a null defaults response.',
      );
    }
    final statusCode = result['statusCode'];
    if (statusCode is! int) {
      throw PlatformException(
        code: 'ENGINE_INVALID_RESPONSE',
        message: 'Engine defaults response missing integer statusCode.',
        details: result,
      );
    }
    if (statusCode != 0) {
      throw PlatformException(
        code: 'ENGINE_DEFAULTS_STATUS_$statusCode',
        message: 'Engine defaults command failed with status=$statusCode',
      );
    }
    final payload = result['payload'];
    if (payload is! Uint8List) {
      throw PlatformException(
        code: 'ENGINE_INVALID_RESPONSE',
        message: 'Engine defaults command returned no payload.',
      );
    }
    return EngineDefaults.readFrom(BinaryReader(payload));
  }

  Future<String> _nativePreferencesBasePath() async {
    if (Platform.isWindows) {
      final appData = Platform.environment['APPDATA'];
      if (appData != null && appData.trim().isNotEmpty) {
        return appData;
      }
    }
    final supportDir = await getApplicationSupportDirectory();
    return supportDir.path;
  }

  Future<void> resizeOutput(int width, int height) async {
    if (!state.initialized) return;
    await _invokeLifecycleStatus('resize', {'width': width, 'height': height});
  }

  Future<void> setViewportCameraContext(
    EngineViewportCameraContext cameraContext,
  ) async {
    if (!state.initialized) {
      return;
    }
    await _invokeLifecycleStatus(
      'setViewportCameraContext',
      cameraContext.toMethodChannelPayload(),
    );
  }

  Future<EngineViewportDebugState> getViewportDebugState() async {
    if (!state.initialized) {
      return state.viewportDebugState;
    }
    final result = await _lifecycle.invokeMethod<Object>(
      'getViewportDebugState',
    );
    final debugState = EngineViewportDebugState.fromMethodChannelResult(result);
    state = state.copyWith(viewportDebugState: debugState);
    return debugState;
  }

  Future<void> refreshViewportDebugState() async {
    await getViewportDebugState();
  }

  Future<void> setViewportInteractionState(
    EngineViewportInteractionState interactionState,
  ) async {
    if (!state.initialized) {
      return;
    }
    await _invokeLifecycleStatus(
      'setViewportInteractionState',
      interactionState.toMethodChannelPayload(),
    );
  }

  Future<void> panViewportBy({
    required double outputDx,
    required double outputDy,
  }) async {
    if (!state.initialized) {
      return;
    }
    await _invokeLifecycleStatus('panViewportBy', {
      'outputDx': outputDx,
      'outputDy': outputDy,
    });
  }

  Future<void> zoomViewportAt({
    required double anchorOutputX,
    required double anchorOutputY,
    required double zoomFactor,
  }) async {
    if (!state.initialized) {
      return;
    }
    await _invokeLifecycleStatus('zoomViewportAt', {
      'anchorOutputX': anchorOutputX,
      'anchorOutputY': anchorOutputY,
      'zoomFactor': zoomFactor,
    });
  }

  Future<void> resetViewportCamera() async {
    if (!state.initialized) {
      return;
    }
    await _invokeLifecycleStatus('resetViewportCamera', <String, Object?>{});
  }

  Future<void> setViewportActualSize() async {
    if (!state.initialized) {
      return;
    }
    await _invokeLifecycleStatus('setViewportActualSize', <String, Object?>{});
  }

  Future<void> setViewportSamplingMode(EngineViewportSamplingMode mode) async {
    if (!state.initialized) {
      return;
    }
    await _invokeLifecycleStatus('setViewportSamplingMode', {
      'mode': mode.value,
    });
  }

  Future<void> setViewportProxyLevel(EngineViewportProxyLevel level) async {
    if (!state.initialized) {
      return;
    }
    await _invokeLifecycleStatus('setViewportProxyLevel', {
      'level': level.value,
    });
  }

  Future<void> setTransformOverlaySettings(
    EngineTransformOverlaySettings settings,
  ) async {
    if (!state.initialized) {
      return;
    }
    await _invokeLifecycleStatus(
      'setTransformOverlaySettings',
      settings.toMethodChannelPayload(),
    );
  }

  Future<EngineViewportTransformPickResult?> pickViewportTransformTarget({
    required double x,
    required double y,
  }) async {
    _requireProjectReady();
    final result = await _invokeLifecycleResult('pickViewportTransformTarget', {
      'x': x,
      'y': y,
    });
    return _engineViewportTransformPickResultFromMap(result);
  }

  Future<void> save(String path) async {
    if (!state.initialized) return;
    await _invokeLifecycleResult('save', {'path': path});
    state = state.copyWith(currentFilePath: () => path);
  }

  Future<void> load(String path) async {
    if (!state.initialized) return;
    final result = await _invokeLifecycleResult('load', {'path': path});
    final snapshot = EngineProjectSnapshot.tryReadFromLifecycleResult(result);
    state = state.copyWith(
      currentFilePath: () => path,
      projectSnapshot: snapshot == null ? null : () => snapshot,
    );
  }

  Future<EngineMediaExportCapabilities> getMediaExportCapabilities() async {
    _requireInitialized();
    final result = await _lifecycle.invokeMethod<Object>(
      'getMediaExportCapabilities',
    );
    return EngineMediaExportCapabilities.fromMethodChannelResult(result);
  }

  Future<EngineHardwareCapsReprobeResult> hardwareCapsReprobe() async {
    _requireInitialized();
    final result = EngineHardwareCapsReprobeResult.fromMethodChannelResult(
      await _lifecycle.invokeMethod<Object>('hardwareCapsReprobe'),
    );
    if (!result.succeeded) {
      throw PlatformException(
        code: 'ENGINE_STATUS_${result.statusCode}',
        message: result.reason.isEmpty
            ? 'Engine hardwareCapsReprobe failed with status=${result.statusCode}'
            : result.reason,
        details: <String, Object?>{
          'operation': 'hardwareCapsReprobe',
          'statusCode': result.statusCode,
          'cacheUsed': result.cacheUsed,
          'reprobed': result.reprobed,
          'reason': result.reason,
        },
      );
    }
    return result;
  }

  Future<EngineHardwareCapsReprobeResult> hardwareCapsStartupProbe() async {
    _requireInitialized();
    final result = EngineHardwareCapsReprobeResult.fromMethodChannelResult(
      await _lifecycle.invokeMethod<Object>('hardwareCapsStartupProbe'),
    );
    if (!result.succeeded) {
      throw PlatformException(
        code: 'ENGINE_STATUS_${result.statusCode}',
        message: result.reason.isEmpty
            ? 'Engine hardwareCapsStartupProbe failed with status=${result.statusCode}'
            : result.reason,
        details: <String, Object?>{
          'operation': 'hardwareCapsStartupProbe',
          'statusCode': result.statusCode,
          'cacheUsed': result.cacheUsed,
          'reprobed': result.reprobed,
          'reason': result.reason,
        },
      );
    }
    return result;
  }

  Future<double> pollHardwareCapsProgress() async {
    _requireInitialized();
    final result = await _lifecycle.invokeMethod<Object>(
      'pollHardwareCapsProgress',
    );
    if (result is int) {
      return result.toDouble().clamp(0.0, 1.0);
    }
    if (result is double) {
      return result.clamp(0.0, 1.0);
    }
    throw PlatformException(
      code: 'ENGINE_INVALID_RESPONSE',
      message: 'Engine pollHardwareCapsProgress response must be numeric.',
      details: result,
    );
  }

  Future<void> startMediaExport(EngineMediaExportRequest request) async {
    _requireProjectReady();
    await _invokeLifecycleStatus(
      'startMediaExport',
      request.toMethodChannelPayload(),
    );
  }

  Future<void> createProject(EngineCompositionSettings settings) async {
    _requireInitialized();
    final result = await _invokeLifecycleResult(
      'createProject',
      settings.toMethodChannelPayload(),
    );
    final snapshot = EngineProjectSnapshot.tryReadFromLifecycleResult(result);
    state = state.copyWith(
      currentFilePath: () => null,
      projectSnapshot: snapshot == null ? null : () => snapshot,
    );
  }

  Future<EngineProjectSnapshot> getProjectSnapshot() async {
    _requireProjectReady();
    final result = await _invokeLifecycleResult('getProjectSnapshot');
    final snapshot = EngineProjectSnapshot.readFromLifecycleResult(result);
    state = state.copyWith(projectSnapshot: () => snapshot);
    return snapshot;
  }

  Future<int> createComposition(EngineCompositionSettings settings) async {
    _requireProjectReady();
    final result = await _invokeLifecycleResult(
      'createComposition',
      settings.toMethodChannelPayload(),
    );
    _applyProjectSnapshotFromResult(result);
    return _readRequiredResponseId(
      result,
      'createComposition',
      'compositionId',
    );
  }

  Future<void> updateCompositionSettings({
    required int compositionId,
    required EngineCompositionSettings settings,
  }) async {
    _requireProjectReady();
    final payload = settings.toMethodChannelPayload()
      ..['compositionId'] = compositionId;
    await _invokeLifecycleStatus('updateCompositionSettings', payload);
  }

  Future<void> setDefaultComposition(int compositionId) async {
    _requireInitialized();
    final result = await _invokeLifecycleResult('setDefaultComposition', {
      'compositionId': compositionId,
    });
    _applyProjectSnapshotFromResult(result);
  }

  Future<void> renameComposition({
    required int compositionId,
    required String name,
  }) async {
    _requireProjectReady();
    final result = await _invokeLifecycleResult('renameComposition', {
      'compositionId': compositionId,
      'name': name,
    });
    _applyProjectSnapshotFromResult(result);
  }

  Future<void> deleteComposition(int compositionId) async {
    _requireProjectReady();
    final result = await _invokeLifecycleResult('deleteComposition', {
      'compositionId': compositionId,
    });
    _applyProjectSnapshotFromResult(result);
  }

  Future<int> createRasterLayer({
    required int compositionId,
    EngineExposureCreationMode creationMode =
        EngineExposureCreationMode.holdUntilNext,
    int labelSlot = 0,
  }) async {
    _requireInitialized();
    final result = await _invokeLifecycleResult('createRasterLayer', {
      'compositionId': compositionId,
      'sourceCompositionId': 0,
      'creationMode': creationMode.value,
      'labelSlot': labelSlot,
    });
    return _readRequiredResponseId(result, 'createRasterLayer', 'layerId');
  }

  Future<int> createCompositionLayer({
    required int compositionId,
    required int sourceCompositionId,
    int labelSlot = 0,
  }) async {
    _requireInitialized();
    final result = await _invokeLifecycleResult('createCompositionLayer', {
      'compositionId': compositionId,
      'sourceCompositionId': sourceCompositionId,
      'creationMode': EngineExposureCreationMode.holdUntilNext.value,
      'labelSlot': labelSlot,
    });
    return _readRequiredResponseId(result, 'createCompositionLayer', 'layerId');
  }

  Future<int> createAdjustmentLayer({
    required int compositionId,
    int labelSlot = 0,
  }) async {
    _requireInitialized();
    final result = await _invokeLifecycleResult('createAdjustmentLayer', {
      'compositionId': compositionId,
      'sourceCompositionId': 0,
      'creationMode': EngineExposureCreationMode.holdUntilNext.value,
      'labelSlot': labelSlot,
    });
    return _readRequiredResponseId(result, 'createAdjustmentLayer', 'layerId');
  }

  Future<int> createSolidLayer({
    required int compositionId,
    required List<double> rgba,
    String? name,
    int labelSlot = 0,
  }) async {
    _requireInitialized();
    if (rgba.length != 4) {
      throw ArgumentError.value(rgba, 'rgba', 'must have length 4 [r, g, b, a]');
    }
    final result = await _invokeLifecycleResult('createSolidLayer', {
      'compositionId': compositionId,
      'labelSlot': labelSlot,
      'rgba': rgba,
      if (name != null && name.isNotEmpty) 'name': name,
    });
    return _readRequiredResponseId(result, 'createSolidLayer', 'layerId');
  }

  Future<void> setLayerSolidColor({
    required int compositionId,
    required int layerId,
    required List<double> rgba,
  }) async {
    _requireInitialized();
    if (rgba.length != 4) {
      throw ArgumentError.value(rgba, 'rgba', 'must have length 4 [r, g, b, a]');
    }
    final writer = BinaryWriter()
      ..writeU32(1) // version
      ..writeU32(compositionId)
      ..writeU32(layerId)
      ..writeF32(rgba[0])
      ..writeF32(rgba[1])
      ..writeF32(rgba[2])
      ..writeF32(rgba[3]);
    final response = await _invokeEngineCommand(
      EngineCommandType.setLayerSolidColor,
      payload: writer.toBytes(),
    );
    if (response.statusCode != 0) {
      throw PlatformException(
        code: 'ENGINE_COMMAND_FAILED',
        message: 'setLayerSolidColor failed: status=${response.statusCode}',
        details: response.errorMessage,
      );
    }
  }

  Future<List<EngineImportedMediaSource>> importMediaFile({
    required String path,
    int compositionId = 0,
  }) async {
    _requireProjectReady();
    final trimmedPath = path.trim();
    if (trimmedPath.isEmpty) {
      throw ArgumentError.value(path, 'path', 'must contain text');
    }
    if (compositionId < 0) {
      throw ArgumentError.value(compositionId, 'compositionId', 'must be >= 0');
    }
    final result = await _invokeLifecycleResult('importMediaFile', {
      'path': trimmedPath,
      if (compositionId > 0) 'compositionId': compositionId,
    });
    _applyProjectSnapshotFromResult(result);
    final importedMedia = _readRequiredResponseList(
      result,
      'importMediaFile',
      'importedMedia',
    );
    return List<EngineImportedMediaSource>.unmodifiable([
      for (final item in importedMedia)
        if (item is Map)
          EngineImportedMediaSource.fromMethodChannelMap(item)
        else
          throw PlatformException(
            code: 'ENGINE_INVALID_RESPONSE',
            message: 'Engine importMediaFile response contains a non-map item.',
            details: item,
          ),
    ]);
  }

  Future<EngineMediaImportProbe> probeMediaImportFile({
    required String path,
    int compositionId = 0,
  }) async {
    _requireProjectReady();
    final trimmedPath = path.trim();
    if (trimmedPath.isEmpty) {
      throw ArgumentError.value(path, 'path', 'must contain text');
    }
    if (compositionId < 0) {
      throw ArgumentError.value(compositionId, 'compositionId', 'must be >= 0');
    }
    final result = await _invokeLifecycleResult('probeMediaImportFile', {
      'path': trimmedPath,
      if (compositionId > 0) 'compositionId': compositionId,
    });
    return EngineMediaImportProbe.fromMethodChannelMap(
      _readRequiredResponseMap(result, 'probeMediaImportFile', 'probe'),
    );
  }

  Future<List<EngineImportedMediaSource>> importMediaFolder({
    required String folderPath,
    int compositionId = 0,
  }) async {
    _requireProjectReady();
    final trimmedPath = folderPath.trim();
    if (trimmedPath.isEmpty) {
      throw ArgumentError.value(folderPath, 'folderPath', 'must contain text');
    }
    if (compositionId < 0) {
      throw ArgumentError.value(compositionId, 'compositionId', 'must be >= 0');
    }
    final result = await _invokeLifecycleResult('importMediaFolder', {
      'folderPath': trimmedPath,
      if (compositionId > 0) 'compositionId': compositionId,
    });
    _applyProjectSnapshotFromResult(result);
    final importedMedia = _readRequiredResponseList(
      result,
      'importMediaFolder',
      'importedMedia',
    );
    return List<EngineImportedMediaSource>.unmodifiable([
      for (final item in importedMedia)
        if (item is Map)
          EngineImportedMediaSource.fromMethodChannelMap(item)
        else
          throw PlatformException(
            code: 'ENGINE_INVALID_RESPONSE',
            message:
                'Engine importMediaFolder response contains a non-map item.',
            details: item,
          ),
    ]);
  }

  Future<List<EngineImportedMediaSource>> importMediaFiles({
    required List<String> paths,
    int compositionId = 0,
  }) async {
    _requireProjectReady();
    if (paths.isEmpty) {
      throw ArgumentError.value(paths, 'paths', 'must contain at least one path');
    }
    if (compositionId < 0) {
      throw ArgumentError.value(compositionId, 'compositionId', 'must be >= 0');
    }
    final trimmedPaths = <String>[
      for (final raw in paths)
        raw.trim().isEmpty
            ? throw ArgumentError.value(paths, 'paths', 'contains an empty path')
            : raw.trim(),
    ];
    final result = await _invokeLifecycleResult('importMediaFiles', {
      'paths': trimmedPaths,
      if (compositionId > 0) 'compositionId': compositionId,
    });
    _applyProjectSnapshotFromResult(result);
    final importedMedia = _readRequiredResponseList(
      result,
      'importMediaFiles',
      'importedMedia',
    );
    return List<EngineImportedMediaSource>.unmodifiable([
      for (final item in importedMedia)
        if (item is Map)
          EngineImportedMediaSource.fromMethodChannelMap(item)
        else
          throw PlatformException(
            code: 'ENGINE_INVALID_RESPONSE',
            message:
                'Engine importMediaFiles response contains a non-map item.',
            details: item,
          ),
    ]);
  }

  Future<void> removeImportedMedia({
    required EngineImportedMediaSource importedMedia,
    bool matchSourceType = true,
  }) async {
    _requireProjectReady();
    final result = await _invokeLifecycleResult('removeImportedMedia', {
      'sourceType': importedMedia.sourceType.value,
      'primaryUri': importedMedia.primaryUri,
      'sequencePattern': importedMedia.sequencePattern,
      'matchSourceType': matchSourceType,
    });
    _applyProjectSnapshotFromResult(result);
  }

  Future<void> removeImportedMediaByUri({required String primaryUri}) async {
    _requireProjectReady();
    final result = await _invokeLifecycleResult('removeImportedMedia', {
      'sourceType': EngineMediaSourceType.staticImage.value,
      'primaryUri': primaryUri,
      'sequencePattern': '',
      'matchSourceType': false,
    });
    _applyProjectSnapshotFromResult(result);
  }

  Future<EngineMediaImportProbe> probeMediaImportFolder({
    required String folderPath,
    int compositionId = 0,
  }) async {
    _requireProjectReady();
    final trimmedPath = folderPath.trim();
    if (trimmedPath.isEmpty) {
      throw ArgumentError.value(folderPath, 'folderPath', 'must contain text');
    }
    if (compositionId < 0) {
      throw ArgumentError.value(compositionId, 'compositionId', 'must be >= 0');
    }
    final result = await _invokeLifecycleResult('probeMediaImportFolder', {
      'folderPath': trimmedPath,
      if (compositionId > 0) 'compositionId': compositionId,
    });
    return EngineMediaImportProbe.fromMethodChannelMap(
      _readRequiredResponseMap(result, 'probeMediaImportFolder', 'probe'),
    );
  }

  Future<int> importStillAsPaintLayer({
    required String path,
    required int compositionId,
    required int startFrame,
    int labelSlot = 0,
  }) async {
    _requireProjectReady();
    final trimmedPath = path.trim();
    if (trimmedPath.isEmpty) {
      throw ArgumentError.value(path, 'path', 'must contain text');
    }
    final result = await _invokeLifecycleResult('importStillAsPaintLayer', {
      'path': trimmedPath,
      'compositionId': compositionId,
      'startFrame': startFrame,
      'labelSlot': labelSlot,
    });
    _applyProjectSnapshotFromResult(result);
    return _readRequiredResponseId(
      result,
      'importStillAsPaintLayer',
      'layerId',
    );
  }

  Future<int> importSequenceFolderAsPaintLayer({
    required String folderPath,
    required int compositionId,
    required int startFrame,
    int labelSlot = 0,
  }) async {
    _requireProjectReady();
    final trimmedPath = folderPath.trim();
    if (trimmedPath.isEmpty) {
      throw ArgumentError.value(folderPath, 'folderPath', 'must contain text');
    }
    final result =
        await _invokeLifecycleResult('importSequenceFolderAsPaintLayer', {
          'folderPath': trimmedPath,
          'compositionId': compositionId,
          'startFrame': startFrame,
          'labelSlot': labelSlot,
        });
    _applyProjectSnapshotFromResult(result);
    return _readRequiredResponseId(
      result,
      'importSequenceFolderAsPaintLayer',
      'layerId',
    );
  }

  Future<EngineTransformOverride> getTransform({
    required int compositionId,
    required int layerId,
    required EngineTransformTargetKind targetKind,
    required int sourceInstanceId,
  }) async {
    _requireProjectReady();
    final result = await _invokeLifecycleResult('getTransform', {
      'compositionId': compositionId,
      'layerId': layerId,
      'targetKind': targetKind.value,
      'sourceInstanceId': sourceInstanceId,
    });
    return _engineTransformOverrideFromMap(
      _readRequiredResponseMap(result, 'getTransform', 'transform'),
    );
  }

  Future<void> setTransform(EngineTransformOverride transform) async {
    _requireProjectReady();
    await _invokeLifecycleStatus(
      'setTransform',
      transform.toMethodChannelPayload(),
    );
  }

  Future<void> resetTransform({
    required int compositionId,
    required int layerId,
    required EngineTransformTargetKind targetKind,
    required int sourceInstanceId,
  }) async {
    _requireProjectReady();
    await _invokeLifecycleStatus('resetTransform', {
      'compositionId': compositionId,
      'layerId': layerId,
      'targetKind': targetKind.value,
      'sourceInstanceId': sourceInstanceId,
    });
  }

  Future<int> createMediaLayer({
    required int compositionId,
    required EngineImportedMediaSource importedMedia,
    required int startFrame,
    int? layerDurationFrames,
    int labelSlot = 0,
    String? name,
  }) async {
    _requireProjectReady();
    if (!importedMedia.canCreateMediaLayer) {
      throw ArgumentError.value(
        importedMedia.sourceType,
        'importedMedia',
        'does not support media-layer placement',
      );
    }
    if (compositionId <= 0) {
      throw ArgumentError.value(compositionId, 'compositionId', 'must be > 0');
    }
    if (startFrame < 0) {
      throw ArgumentError.value(startFrame, 'startFrame', 'must be >= 0');
    }
    if (labelSlot < 0 || labelSlot > 16) {
      throw ArgumentError.value(
        labelSlot,
        'labelSlot',
        'must be between 0 and 16',
      );
    }
    final resolvedDuration = layerDurationFrames ?? 0;
    if (resolvedDuration < 0) {
      throw ArgumentError.value(
        resolvedDuration,
        'layerDurationFrames',
        'must be >= 0',
      );
    }
    final trimmedName = name?.trim() ?? '';
    final result = await _invokeLifecycleResult('createMediaLayer', {
      'compositionId': compositionId,
      'labelSlot': labelSlot,
      'startFrame': startFrame,
      'layerDurationFrames': resolvedDuration,
      ...importedMedia.toMethodChannelPayload(),
      if (trimmedName.isNotEmpty) 'name': trimmedName,
    });
    return _readRequiredResponseId(result, 'createMediaLayer', 'layerId');
  }

  Future<int> createAudioLayer({
    required int compositionId,
    required EngineImportedMediaSource importedMedia,
    required int startFrame,
    int? layerDurationFrames,
    int labelSlot = 0,
    int sourceStartSample = 0,
    int sourceLengthSamples = 0,
    double gain = 1.0,
    double pan = 0.0,
    bool muted = false,
    bool solo = false,
    String? name,
  }) async {
    _requireProjectReady();
    if (!importedMedia.canCreateAudioLayer) {
      throw ArgumentError.value(
        importedMedia.sourceType,
        'importedMedia',
        'does not support audio-layer placement',
      );
    }
    if (compositionId <= 0) {
      throw ArgumentError.value(compositionId, 'compositionId', 'must be > 0');
    }
    if (startFrame < 0) {
      throw ArgumentError.value(startFrame, 'startFrame', 'must be >= 0');
    }
    if (labelSlot < 0 || labelSlot > 16) {
      throw ArgumentError.value(
        labelSlot,
        'labelSlot',
        'must be between 0 and 16',
      );
    }
    final resolvedDuration = layerDurationFrames ?? 0;
    if (resolvedDuration < 0) {
      throw ArgumentError.value(
        resolvedDuration,
        'layerDurationFrames',
        'must be >= 0',
      );
    }
    if (sourceStartSample < 0) {
      throw ArgumentError.value(
        sourceStartSample,
        'sourceStartSample',
        'must be >= 0',
      );
    }
    if (sourceLengthSamples < 0) {
      throw ArgumentError.value(
        sourceLengthSamples,
        'sourceLengthSamples',
        'must be >= 0',
      );
    }
    if (!gain.isFinite) {
      throw ArgumentError.value(gain, 'gain', 'must be finite');
    }
    if (!pan.isFinite) {
      throw ArgumentError.value(pan, 'pan', 'must be finite');
    }
    final trimmedName = name?.trim() ?? '';
    final result = await _invokeLifecycleResult('createAudioLayer', {
      'compositionId': compositionId,
      'labelSlot': labelSlot,
      'sourceId': importedMedia.sourceId,
      'streamIndex': importedMedia.audioStreamIndex,
      'startFrame': startFrame,
      'layerDurationFrames': resolvedDuration,
      'sourceStartSample': sourceStartSample,
      'sourceLengthSamples': sourceLengthSamples,
      'gain': gain,
      'pan': pan,
      'muted': muted,
      'solo': solo,
      if (trimmedName.isNotEmpty) 'name': trimmedName,
    });
    return _readRequiredResponseId(result, 'createAudioLayer', 'layerId');
  }

  Future<void> setAudioLayerProperties({
    required int compositionId,
    required int layerId,
    required double gain,
    required double pan,
    required bool muted,
    required bool solo,
  }) async {
    _requireProjectReady();
    if (compositionId <= 0) {
      throw ArgumentError.value(compositionId, 'compositionId', 'must be > 0');
    }
    if (layerId <= 0) {
      throw ArgumentError.value(layerId, 'layerId', 'must be > 0');
    }
    if (!gain.isFinite) {
      throw ArgumentError.value(gain, 'gain', 'must be finite');
    }
    if (!pan.isFinite) {
      throw ArgumentError.value(pan, 'pan', 'must be finite');
    }
    await _invokeLifecycleStatus('setAudioLayerProperties', {
      'compositionId': compositionId,
      'layerId': layerId,
      'gain': gain,
      'pan': pan,
      'muted': muted,
      'solo': solo,
    });
  }

  Future<(int compositionId, int layerId)> precomposeLayers({
    required int compositionId,
    required List<int> layerIds,
    required String name,
    int labelSlot = 0,
  }) async {
    _requireProjectReady();
    if (compositionId <= 0) {
      throw ArgumentError.value(compositionId, 'compositionId', 'must be > 0');
    }
    final trimmedName = name.trim();
    if (trimmedName.isEmpty) {
      throw ArgumentError.value(name, 'name', 'must contain text');
    }
    if (layerIds.length < 2 || layerIds.any((layerId) => layerId <= 0)) {
      throw ArgumentError.value(
        layerIds,
        'layerIds',
        'must contain at least two positive layer ids',
      );
    }
    final result = await _invokeLifecycleResult('precomposeLayers', {
      'compositionId': compositionId,
      'layerIds': layerIds,
      'name': trimmedName,
      'labelSlot': labelSlot,
    });
    _applyProjectSnapshotFromResult(result);
    return (
      _readRequiredResponseId(result, 'precomposeLayers', 'compositionId'),
      _readRequiredResponseId(result, 'precomposeLayers', 'layerId'),
    );
  }

  Future<void> setActiveComposition(int compositionId) async {
    _requireInitialized();
    final result = await _invokeLifecycleResult('setActiveComposition', {
      'compositionId': compositionId,
    });
    _applyProjectSnapshotFromResult(result);
  }

  Future<void> setActiveLayer({
    required int compositionId,
    required int layerId,
  }) async {
    _requireInitialized();
    await _invokeLifecycleStatus('setActiveLayer', {
      'compositionId': compositionId,
      'layerId': layerId,
    });
  }

  Future<void> setActiveFrame({
    required int compositionId,
    required int frameIndex,
  }) async {
    _requireProjectReady();
    await _invokeLifecycleStatus('setActiveFrame', {
      'compositionId': compositionId,
      'frameIndex': frameIndex,
    });
  }

  Future<void> requestPreviewFrame({
    required int compositionId,
    required int frameIndex,
    required int generation,
  }) async {
    _requireProjectReady();
    await _invokeLifecycleStatus('requestPreviewFrame', {
      'compositionId': compositionId,
      'frameIndex': frameIndex,
      'generation': generation,
    });
  }

  Future<void> setPreviewFrameDropPolicy({required bool allowFrameDrop}) async {
    if (!state.initialized) {
      return;
    }
    await _invokeLifecycleStatus('setPreviewFrameDropPolicy', {
      'allowFrameDrop': allowFrameDrop,
    });
  }

  Future<void> setPreviewPlaybackActive({
    required int compositionId,
    required bool playing,
  }) async {
    _requireProjectReady();
    await _invokeLifecycleStatus('setPreviewPlaybackActive', {
      'compositionId': compositionId,
      'playing': playing,
    });
  }

  Future<void> initializeAudioPlayback() async {
    _requireInitialized();
    await _invokeLifecycleStatus('initializeAudioPlayback', const {});
  }

  Future<void> shutdownAudioPlayback() async {
    if (!state.initialized) {
      return;
    }
    await _invokeLifecycleStatus('shutdownAudioPlayback', const {});
  }

  Future<void> playAudioFrom({required double timelineSeconds}) async {
    _requireInitialized();
    await _invokeLifecycleStatus('playAudioFrom', {
      'timelineSeconds': timelineSeconds,
    });
  }

  Future<void> pauseAudio() async {
    _requireInitialized();
    await _invokeLifecycleStatus('pauseAudio', const {});
  }

  Future<void> stopAudio() async {
    _requireInitialized();
    await _invokeLifecycleStatus('stopAudio', const {});
  }

  Future<void> seekAudio({required double timelineSeconds}) async {
    _requireInitialized();
    await _invokeLifecycleStatus('seekAudio', {
      'timelineSeconds': timelineSeconds,
    });
  }

  Future<EngineAudioPlaybackStatus> getAudioPlaybackStatus() async {
    _requireInitialized();
    final result = await _invokeLifecycleResult(
      'getAudioPlaybackStatus',
      const {},
    );
    return EngineAudioPlaybackStatus.fromMethodChannelResult(result);
  }

  Future<Uint8List> createBlankFrameForUndo({
    required int compositionId,
    required int layerId,
    required int frameIndex,
  }) => _invokeFramePayloadCommand(
    EngineCommandType.createBlankFrameForUndo,
    operation: 'createBlankFrameForUndo',
    compositionId: compositionId,
    layerId: layerId,
    frameIndex: frameIndex,
  );

  Future<Uint8List> duplicateDrawingForUndo({
    required int compositionId,
    required int layerId,
    required int frameIndex,
  }) => _invokeFramePayloadCommand(
    EngineCommandType.duplicateDrawingForUndo,
    operation: 'duplicateDrawingForUndo',
    compositionId: compositionId,
    layerId: layerId,
    frameIndex: frameIndex,
  );

  Future<void> undoFrameCreation(Uint8List snapshotPair) =>
      _invokeSnapshotCommand(
        EngineCommandType.undoFrameCreation,
        operation: 'undoFrameCreation',
        snapshot: snapshotPair,
      );

  Future<void> redoFrameCreation(Uint8List snapshotPair) =>
      _invokeSnapshotCommand(
        EngineCommandType.redoFrameCreation,
        operation: 'redoFrameCreation',
        snapshot: snapshotPair,
      );

  Future<void> releaseNativeUndoToken(Uint8List token) async {
    if (!state.initialized || token.isEmpty) {
      return;
    }
    await _invokeEngineStatusCommand(
      EngineCommandType.releaseNativeUndoToken,
      operation: 'releaseNativeUndoToken',
      payload: token,
    );
  }

  Future<Uint8List> captureStructuralUndoToken() async {
    _requireProjectReady();
    return _invokeEnginePayloadCommand(
      EngineCommandType.captureStructuralUndoToken,
      operation: 'captureStructuralUndoToken',
    );
  }

  Future<void> restoreNativeUndoToken(Uint8List token) =>
      _invokeSnapshotCommand(
        EngineCommandType.restoreUndoSnapshot,
        operation: 'restoreNativeUndoToken',
        snapshot: token,
      );

  Future<Uint8List?> takeCommittedBrushStrokeUndo() async {
    _requireProjectReady();
    final response = await _invokeEngineCommand(
      EngineCommandType.consumeBrushStrokeUndo,
    );
    if (response.failure != null) {
      throw PlatformException(
        code: 'ENGINE_COMMAND_TRANSPORT',
        message: response.failure!.message,
        details: response.failure!.details,
      );
    }
    if (response.statusCode != _engineStatusOk) {
      throw PlatformException(
        code: 'ENGINE_COMMAND_STATUS_${response.statusCode}',
        message:
            response.errorMessage ??
            'Engine consumeBrushStrokeUndo command failed with '
                'status=${response.statusCode}',
        details: <String, Object?>{
          'operation': 'consumeBrushStrokeUndo',
          'type': EngineCommandType.consumeBrushStrokeUndo.value,
          'statusCode': response.statusCode,
        },
      );
    }
    final payload = response.payload;
    return payload == null || payload.isEmpty ? null : payload;
  }

  Future<void> undoBrushStroke(Uint8List snapshot) => _invokeSnapshotCommand(
    EngineCommandType.undoBrushStroke,
    operation: 'undoBrushStroke',
    snapshot: snapshot,
  );

  Future<void> redoBrushStroke(Uint8List snapshot) => _invokeSnapshotCommand(
    EngineCommandType.redoBrushStroke,
    operation: 'redoBrushStroke',
    snapshot: snapshot,
  );

  Future<void> releaseBrushStrokeUndo(Uint8List snapshot) async {
    if (!state.initialized || snapshot.isEmpty) {
      return;
    }
    await _invokeEngineStatusCommand(
      EngineCommandType.releaseBrushStrokeUndo,
      operation: 'releaseBrushStrokeUndo',
      payload: snapshot,
    );
  }

  Future<void> createFrameReference({
    required int compositionId,
    required int layerId,
    required int frameIndex,
    required int payloadId,
  }) async {
    _requireProjectReady();
    if (payloadId < 0) {
      throw ArgumentError.value(payloadId, 'payloadId', 'must be >= 0');
    }
    await _invokeEngineStatusCommand(
      EngineCommandType.createFrameReference,
      operation: 'createFrameReference',
      payload:
          (BinaryWriter()
                ..writeU32(_commandPayloadVersion)
                ..writeU32(compositionId)
                ..writeU32(layerId)
                ..writeI64(frameIndex)
                ..writeU64(BigInt.from(payloadId)))
              .toBytes(),
    );
  }

  Future<Uint8List> insertHoldFrameForUndo({
    required int compositionId,
    required int layerId,
    required int frameIndex,
  }) => _invokeFramePayloadCommand(
    EngineCommandType.insertHoldFrameForUndo,
    operation: 'insertHoldFrameForUndo',
    compositionId: compositionId,
    layerId: layerId,
    frameIndex: frameIndex,
  );

  Future<Uint8List> clearExposureForUndo({
    required int compositionId,
    required int layerId,
    required int frameIndex,
  }) => _invokeFramePayloadCommand(
    EngineCommandType.clearExposureForUndo,
    operation: 'clearExposureForUndo',
    compositionId: compositionId,
    layerId: layerId,
    frameIndex: frameIndex,
  );

  Future<void> setOnionSkinSettings({
    required int compositionId,
    required bool enabled,
    required int previousCount,
    required int nextCount,
    required EngineOnionSkinColorMode colorMode,
    required bool opacityLevelsEnabled,
    required double opacityStart,
    required double opacityStep,
    required List<double> previousTintRgba,
    required List<double> nextTintRgba,
    required EngineOnionSkinSampling sampling,
  }) async {
    _requireProjectReady();
    if (previousTintRgba.length != 4 || nextTintRgba.length != 4) {
      throw ArgumentError.value(
        previousTintRgba.length != 4 ? previousTintRgba : nextTintRgba,
        previousTintRgba.length != 4 ? 'previousTintRgba' : 'nextTintRgba',
        'must contain exactly 4 components',
      );
    }
    final writer = BinaryWriter()
      ..writeU32(_commandPayloadVersion)
      ..writeU32(compositionId)
      ..writeU32(enabled ? 1 : 0)
      ..writeU32(previousCount)
      ..writeU32(nextCount)
      ..writeU32(colorMode.value)
      ..writeU32(opacityLevelsEnabled ? 1 : 0)
      ..writeF32(opacityStart)
      ..writeF32(opacityStep);
    for (final value in previousTintRgba) {
      writer.writeF32(value);
    }
    for (final value in nextTintRgba) {
      writer.writeF32(value);
    }
    writer.writeU32(sampling.value);
    await _invokeEngineStatusCommand(
      EngineCommandType.setOnionSkinSettings,
      operation: 'setOnionSkinSettings',
      payload: writer.toBytes(),
    );
  }

  Future<void> setPaintLayerExposureOptions({
    required int compositionId,
    required int layerId,
    required EngineExposureCreationMode creationMode,
    required int fixedExposureLength,
    required EnginePrePostBehavior preBehavior,
    required EnginePrePostBehavior postBehavior,
  }) async {
    _requireProjectReady();
    if (fixedExposureLength <= 0) {
      throw ArgumentError.value(
        fixedExposureLength,
        'fixedExposureLength',
        'must be > 0',
      );
    }
    await _invokeEngineStatusCommand(
      EngineCommandType.setPaintLayerExposureOptions,
      operation: 'setPaintLayerExposureOptions',
      payload:
          (BinaryWriter()
                ..writeU32(_commandPayloadVersion)
                ..writeU32(compositionId)
                ..writeU32(layerId)
                ..writeU32(creationMode.value)
                ..writeU32(fixedExposureLength)
                ..writeU32(preBehavior.value)
                ..writeU32(postBehavior.value))
              .toBytes(),
    );
  }

  Future<Uint8List> setRasterExposureFrameRangeForUndo({
    required int compositionId,
    required int layerId,
    required int originalStartFrame,
    required int startFrame,
    required int endFrameExclusive,
  }) async {
    _requireProjectReady();
    if (originalStartFrame < 0 || startFrame < 0) {
      throw ArgumentError.value(
        originalStartFrame < 0 ? originalStartFrame : startFrame,
        originalStartFrame < 0 ? 'originalStartFrame' : 'startFrame',
        'must be >= 0',
      );
    }
    if (endFrameExclusive <= startFrame) {
      throw ArgumentError.value(
        endFrameExclusive,
        'endFrameExclusive',
        'must be greater than startFrame',
      );
    }
    return _invokeEnginePayloadCommand(
      EngineCommandType.setRasterExposureFrameRangeForUndo,
      operation: 'setRasterExposureFrameRangeForUndo',
      payload:
          (BinaryWriter()
                ..writeU32(_commandPayloadVersion)
                ..writeU32(compositionId)
                ..writeU32(layerId)
                ..writeI64(originalStartFrame)
                ..writeI64(startFrame)
                ..writeI64(endFrameExclusive))
              .toBytes(),
    );
  }

  Future<Uint8List> batchEditRasterExposuresForUndo({
    required int compositionId,
    required EngineRasterCelEditOperation operation,
    required List<EngineRasterCelEditSpan> spans,
  }) async {
    _requireProjectReady();
    const maxSpans = 64;
    if (compositionId <= 0) {
      throw ArgumentError.value(compositionId, 'compositionId', 'must be > 0');
    }
    if (spans.isEmpty || spans.length > maxSpans) {
      throw ArgumentError.value(
        spans.length,
        'spans.length',
        'must be between 1 and $maxSpans',
      );
    }
    final writer = BinaryWriter()
      ..writeU32(_commandPayloadVersion)
      ..writeU32(operation.value)
      ..writeU32(compositionId)
      ..writeU32(spans.length);
    for (var index = 0; index < maxSpans; index += 1) {
      final span = index < spans.length
          ? spans[index]
          : const EngineRasterCelEditSpan(
              sourceLayerId: 0,
              sourceStartFrame: 0,
              sourceLength: 1,
              drawingId: 0,
              targetLayerId: 0,
              targetStartFrame: 0,
              targetLength: 1,
            );
      writer
        ..writeU32(span.sourceLayerId)
        ..writeI64(span.sourceStartFrame)
        ..writeI64(span.sourceLength)
        ..writeU64(BigInt.from(span.drawingId))
        ..writeU32(span.targetLayerId)
        ..writeI64(span.targetStartFrame)
        ..writeI64(span.targetLength);
    }
    return _invokeEnginePayloadCommand(
      EngineCommandType.batchEditRasterExposuresForUndo,
      operation: 'batchEditRasterExposuresForUndo',
      payload: writer.toBytes(),
    );
  }

  Future<EngineRasterPayloadThumbnailHandle> requestRasterPayloadThumbnail(
    EngineRasterPayloadThumbnailRequest request,
  ) async {
    _requireProjectReady();
    if (request.payloadId <= 0) {
      throw ArgumentError.value(request.payloadId, 'payloadId', 'must be > 0');
    }
    if (request.outputSize <= 0 || request.outputSize > 1024) {
      throw ArgumentError.value(
        request.outputSize,
        'outputSize',
        'must be between 1 and 1024',
      );
    }
    final result = await _lifecycle.invokeMethod<Object>(
      'requestRasterPayloadThumbnail',
      request.toMethodChannelPayload(),
    );
    return EngineRasterPayloadThumbnailHandle.fromMethodChannelResult(result);
  }

  Future<void> releaseRasterPayloadThumbnail({required int textureId}) async {
    if (textureId < 0) {
      return;
    }
    await _invokeLifecycleStatus('releaseRasterPayloadThumbnail', {
      'textureId': textureId,
    });
  }

  Future<void> deleteRasterPayloadReferences({required int payloadId}) async {
    _requireProjectReady();
    if (payloadId < 0) {
      throw ArgumentError.value(payloadId, 'payloadId', 'must be >= 0');
    }
    await _invokeEngineStatusCommand(
      EngineCommandType.deleteRasterPayloadReferences,
      operation: 'deleteRasterPayloadReferences',
      payload:
          (BinaryWriter()
                ..writeU32(_commandPayloadVersion)
                ..writeU64(BigInt.from(payloadId)))
              .toBytes(),
    );
  }

  Future<void> deleteUnusedRasterPayloads() async {
    _requireProjectReady();
    await _invokeEngineStatusCommand(
      EngineCommandType.deleteUnusedRasterPayloads,
      operation: 'deleteUnusedRasterPayloads',
    );
  }

  Future<List<EngineFrameLibraryPayload>> getRasterPayloadLibrary() async {
    _requireProjectReady();
    final response = await _invokeEngineCommand(
      EngineCommandType.getRasterPayloadLibrary,
    );
    if (response.failure != null) {
      throw PlatformException(
        code: 'ENGINE_COMMAND_TRANSPORT',
        message: response.failure!.message,
        details: response.failure!.details,
      );
    }
    if (response.statusCode != _engineStatusOk) {
      throw PlatformException(
        code: 'ENGINE_COMMAND_STATUS_${response.statusCode}',
        message:
            response.errorMessage ??
            'Engine getRasterPayloadLibrary command failed with '
                'status=${response.statusCode}',
      );
    }
    final payload = response.payload;
    if (payload == null || payload.isEmpty) {
      throw PlatformException(
        code: 'ENGINE_INVALID_RESPONSE',
        message: 'Engine payload library command returned no payload.',
      );
    }
    final reader = BinaryReader(payload);
    final version = reader.readU32();
    if (version != _commandPayloadVersion) {
      throw FormatException(
        'unsupported raster payload library version $version',
      );
    }
    final count = reader.readU32();
    final entries = <EngineFrameLibraryPayload>[];
    for (var index = 0; index < count; index += 1) {
      entries.add(
        EngineFrameLibraryPayload(
          payloadId: reader.readU64().toInt(),
          width: reader.readU32(),
          height: reader.readU32(),
        ),
      );
    }
    if (!reader.isAtEnd) {
      throw const FormatException('raster payload library has trailing bytes');
    }
    return List.unmodifiable(entries);
  }

  Future<EngineFrameLibrarySnapshot> getProjectFrameLibrary() async {
    _requireProjectReady();
    final project = state.projectSnapshot ?? await getProjectSnapshot();
    final payloads = await getRasterPayloadLibrary();
    final layersByCompositionId = <int, EngineCompositionLayerList>{};
    final timelinesByCompositionId = <int, EngineCompositionTimelineSnapshot>{};
    for (final composition in project.compositions) {
      layersByCompositionId[composition.id] = await getCompositionLayers(
        composition.id,
      );
      timelinesByCompositionId[composition.id] = await getCompositionTimeline(
        composition.id,
      );
    }
    return EngineFrameLibrarySnapshot.build(
      project: project,
      payloads: payloads,
      layersByCompositionId: layersByCompositionId,
      timelinesByCompositionId: timelinesByCompositionId,
    );
  }

  Future<Uint8List> _invokeFramePayloadCommand(
    EngineCommandType type, {
    required String operation,
    required int compositionId,
    required int layerId,
    required int frameIndex,
  }) async {
    _requireProjectReady();
    return _invokeEnginePayloadCommand(
      type,
      operation: operation,
      payload:
          (BinaryWriter()
                ..writeU32(_commandPayloadVersion)
                ..writeU32(compositionId)
                ..writeU32(layerId)
                ..writeI64(frameIndex))
              .toBytes(),
    );
  }

  Future<EngineCompositionLayerList> getCompositionLayers(
    int compositionId,
  ) async {
    _requireProjectReady();
    final result = await _invokeLifecycleResult('getCompositionLayers', {
      'compositionId': compositionId,
    });
    return EngineCompositionLayerList.readFromLifecycleResult(result);
  }

  Future<EngineLayerMaskStackSnapshot> getLayerMaskStack(
    int compositionId,
    int layerId,
  ) async {
    _requireProjectReady();
    final result = await _invokeLifecycleResult('getLayerMaskStack', {
      'compositionId': compositionId,
      'layerId': layerId,
    });
    return EngineLayerMaskStackSnapshot.readFromLifecycleResult(result);
  }

  Future<void> assignLayerMask({
    required int compositionId,
    required int targetLayerId,
    required int sourceLayerId,
    int? slotId,
  }) async {
    _requireProjectReady();
    await _invokeLifecycleStatus('assignLayerMask', {
      'compositionId': compositionId,
      'targetLayerId': targetLayerId,
      'sourceLayerId': sourceLayerId,
      ...?slotId == null ? null : {'slotId': slotId},
    });
  }

  Future<void> removeLayerMask({
    required int compositionId,
    required int targetLayerId,
    required int slotId,
  }) async {
    _requireProjectReady();
    await _invokeLifecycleStatus('removeLayerMask', {
      'compositionId': compositionId,
      'targetLayerId': targetLayerId,
      'slotId': slotId,
    });
  }

  Future<void> setLayerMaskEnabled({
    required int compositionId,
    required int targetLayerId,
    required int slotId,
    required bool enabled,
  }) async {
    _requireProjectReady();
    await _invokeLifecycleStatus('setLayerMaskEnabled', {
      'compositionId': compositionId,
      'targetLayerId': targetLayerId,
      'slotId': slotId,
      'enabled': enabled,
    });
  }

  Future<void> setLayerMaskInverted({
    required int compositionId,
    required int targetLayerId,
    required int slotId,
    required bool inverted,
  }) async {
    _requireProjectReady();
    await _invokeLifecycleStatus('setLayerMaskInverted', {
      'compositionId': compositionId,
      'targetLayerId': targetLayerId,
      'slotId': slotId,
      'inverted': inverted,
    });
  }

  Future<void> setLayerMaskMode({
    required int compositionId,
    required int targetLayerId,
    required int slotId,
    required EngineLayerMaskMode mode,
  }) async {
    _requireProjectReady();
    await _invokeLifecycleStatus('setLayerMaskMode', {
      'compositionId': compositionId,
      'targetLayerId': targetLayerId,
      'slotId': slotId,
      'mode': mode.value,
    });
  }

  Future<void> setLayerMaskOpacity({
    required int compositionId,
    required int targetLayerId,
    required int slotId,
    required double opacity,
  }) async {
    _requireProjectReady();
    if (!opacity.isFinite) {
      throw ArgumentError.value(opacity, 'opacity', 'must be finite');
    }
    await _invokeLifecycleStatus('setLayerMaskOpacity', {
      'compositionId': compositionId,
      'targetLayerId': targetLayerId,
      'slotId': slotId,
      'opacity': opacity,
    });
  }

  Future<void> setLayerMaskFeather({
    required int compositionId,
    required int targetLayerId,
    required int slotId,
    required double featherRadius,
  }) async {
    _requireProjectReady();
    if (!featherRadius.isFinite) {
      throw ArgumentError.value(
        featherRadius,
        'featherRadius',
        'must be finite',
      );
    }
    await _invokeLifecycleStatus('setLayerMaskFeather', {
      'compositionId': compositionId,
      'targetLayerId': targetLayerId,
      'slotId': slotId,
      'featherRadius': featherRadius,
    });
  }

  Future<void> reorderLayerMask({
    required int compositionId,
    required int targetLayerId,
    required int slotId,
    required int beforeSlotId,
  }) async {
    _requireProjectReady();
    await _invokeLifecycleStatus('reorderLayerMask', {
      'compositionId': compositionId,
      'targetLayerId': targetLayerId,
      'slotId': slotId,
      'beforeSlotId': beforeSlotId,
    });
  }

  Future<EngineCompositionTimelineSnapshot> getCompositionTimeline(
    int compositionId,
  ) async {
    _requireProjectReady();
    final result = await _invokeLifecycleResult('getCompositionTimeline', {
      'compositionId': compositionId,
    });
    return EngineCompositionTimelineSnapshot.readFromLifecycleResult(result);
  }

  Future<void> renameLayer({
    required int compositionId,
    required int layerId,
    required String name,
  }) async {
    _requireProjectReady();
    await _invokeEngineStatusCommand(
      EngineCommandType.renameLayer,
      operation: 'renameLayer',
      payload:
          (BinaryWriter()
                ..writeU32(_commandPayloadVersion)
                ..writeU32(compositionId)
                ..writeU32(layerId)
                ..writeStringUtf8(name))
              .toBytes(),
    );
  }

  Future<void> setLayerVisible({
    required int compositionId,
    required int layerId,
    required bool visible,
  }) async {
    _requireProjectReady();
    await _invokeEngineStatusCommand(
      EngineCommandType.setLayerVisible,
      operation: 'setLayerVisible',
      payload:
          (BinaryWriter()
                ..writeU32(_commandPayloadVersion)
                ..writeU32(compositionId)
                ..writeU32(layerId)
                ..writeU32(visible ? 1 : 0))
              .toBytes(),
    );
  }

  Future<void> setLayerAudioEnabled({
    required int compositionId,
    required int layerId,
    required bool audioEnabled,
  }) async {
    _requireProjectReady();
    await _invokeEngineStatusCommand(
      EngineCommandType.setLayerAudioEnabled,
      operation: 'setLayerAudioEnabled',
      payload:
          (BinaryWriter()
                ..writeU32(_commandPayloadVersion)
                ..writeU32(compositionId)
                ..writeU32(layerId)
                ..writeU32(audioEnabled ? 1 : 0))
              .toBytes(),
    );
  }

  Future<void> setLayerBlendMode({
    required int compositionId,
    required int layerId,
    required EngineLayerBlendMode blendMode,
  }) async {
    _requireProjectReady();
    await _invokeEngineStatusCommand(
      EngineCommandType.setLayerBlendMode,
      operation: 'setLayerBlendMode',
      payload:
          (BinaryWriter()
                ..writeU32(_commandPayloadVersion)
                ..writeU32(compositionId)
                ..writeU32(layerId)
                ..writeU32(blendMode.value))
              .toBytes(),
    );
  }

  Future<List<EngineEffectPackageInfo>> getEffectPackageList() async {
    _requireInitialized();
    final result = await _invokeLifecycleResult(
      'getEffectPackageList',
      const <String, Object?>{},
    );
    final payload = _readRequiredLifecycleJsonList(
      result,
      operation: 'getEffectPackageList',
      field: 'packagesJson',
    );
    return List.unmodifiable(
      payload.map(EngineEffectPackageInfo.fromMethodChannelMap),
    );
  }

  Future<List<EngineEffectDiagnostic>> getEffectDiagnostics() async {
    _requireInitialized();
    final result = await _invokeLifecycleResult(
      'getEffectDiagnostics',
      const <String, Object?>{},
    );
    final payload = _readRequiredLifecycleJsonList(
      result,
      operation: 'getEffectDiagnostics',
      field: 'diagnosticsJson',
    );
    return List.unmodifiable(
      payload.map(EngineEffectDiagnostic.fromMethodChannelMap),
    );
  }

  Future<int> addLayerEffect({
    required int compositionId,
    required int layerId,
    required String packageId,
    String? version,
    Map<String, Object?> parameters = const <String, Object?>{},
    bool enabled = true,
  }) async {
    _requireProjectReady();
    final result = await _invokeLifecycleResult('addLayerEffect', {
      'compositionId': compositionId,
      'layerId': layerId,
      'packageId': packageId,
      'version': version ?? '',
      'parametersJson': jsonEncode(parameters),
      'enabled': enabled,
    });
    return _readRequiredResponseId(
      result,
      'addLayerEffect',
      'effectInstanceId',
    );
  }

  Future<void> updateLayerEffect({
    required int compositionId,
    required int layerId,
    required int effectInstanceId,
    required Map<String, Object?> parameters,
  }) async {
    _requireProjectReady();
    await _invokeLifecycleStatus('updateLayerEffect', {
      'compositionId': compositionId,
      'layerId': layerId,
      'effectInstanceId': effectInstanceId,
      'parametersJson': jsonEncode(parameters),
    });
  }

  Future<void> removeLayerEffect({
    required int compositionId,
    required int layerId,
    required int effectInstanceId,
  }) async {
    _requireProjectReady();
    await _invokeLifecycleStatus('removeLayerEffect', {
      'compositionId': compositionId,
      'layerId': layerId,
      'effectInstanceId': effectInstanceId,
    });
  }

  Future<void> reorderLayerEffect({
    required int compositionId,
    required int layerId,
    required int effectInstanceId,
    required int toEffectIndex,
  }) async {
    _requireProjectReady();
    await _invokeLifecycleStatus('reorderLayerEffect', {
      'compositionId': compositionId,
      'layerId': layerId,
      'effectInstanceId': effectInstanceId,
      'toEffectIndex': toEffectIndex,
    });
  }

  Future<void> setLayerEffectEnabled({
    required int compositionId,
    required int layerId,
    required int effectInstanceId,
    required bool enabled,
  }) async {
    _requireProjectReady();
    await _invokeLifecycleStatus('setLayerEffectEnabled', {
      'compositionId': compositionId,
      'layerId': layerId,
      'effectInstanceId': effectInstanceId,
      'enabled': enabled,
    });
  }

  Future<EngineLayerEffectStackSnapshot> getLayerEffectStack({
    required int compositionId,
    required int layerId,
  }) async {
    _requireProjectReady();
    final result = await _invokeLifecycleResult('getLayerEffectStack', {
      'compositionId': compositionId,
      'layerId': layerId,
    });
    return EngineLayerEffectStackSnapshot.readFromLifecycleResult(result);
  }

  Future<void> setLayerLabelSlot({
    required int compositionId,
    required int layerId,
    required int labelSlot,
  }) async {
    _requireProjectReady();
    await _invokeEngineStatusCommand(
      EngineCommandType.setLayerLabelSlot,
      operation: 'setLayerLabelSlot',
      payload:
          (BinaryWriter()
                ..writeU32(_commandPayloadVersion)
                ..writeU32(compositionId)
                ..writeU32(layerId)
                ..writeU32(labelSlot))
              .toBytes(),
    );
  }

  Future<void> setLayerFrameRange({
    required int compositionId,
    required int layerId,
    required int startFrame,
    required int endFrameExclusive,
  }) async {
    _requireProjectReady();
    await _invokeEngineStatusCommand(
      EngineCommandType.setLayerFrameRange,
      operation: 'setLayerFrameRange',
      payload:
          (BinaryWriter()
                ..writeU32(_commandPayloadVersion)
                ..writeU32(compositionId)
                ..writeU32(layerId)
                ..writeI64(startFrame)
                ..writeI64(endFrameExclusive))
              .toBytes(),
    );
  }

  Future<void> setLayerProperties({
    required int compositionId,
    required int layerId,
    required double positionX,
    required double positionY,
    required double scaleX,
    required double scaleY,
    required double rotationDegrees,
    required double anchorX,
    required double anchorY,
    required double opacity,
  }) async {
    _requireProjectReady();
    await _invokeEngineStatusCommand(
      EngineCommandType.setLayerProperties,
      operation: 'setLayerProperties',
      payload:
          (BinaryWriter()
                ..writeU32(_commandPayloadVersion)
                ..writeU32(compositionId)
                ..writeU32(layerId)
                ..writeF32(positionX)
                ..writeF32(positionY)
                ..writeF32(scaleX)
                ..writeF32(scaleY)
                ..writeF32(rotationDegrees)
                ..writeF32(anchorX)
                ..writeF32(anchorY)
                ..writeF32(opacity))
              .toBytes(),
    );
  }

  Future<void> togglePropertyAnimation({
    required int compositionId,
    required int layerId,
    required EngineAnimatedPropertyDomain domain,
    required int slotIndex,
    required int componentIndex,
    int? effectInstanceId,
    String effectParameterId = '',
  }) async {
    _requireProjectReady();
    await _invokeEngineStatusCommand(
      EngineCommandType.togglePropertyAnimation,
      operation: 'togglePropertyAnimation',
      payload:
          (BinaryWriter()
                ..writeU32(_propertyCommandPayloadVersion)
                ..writeU32(compositionId)
                ..writeU32(layerId)
                ..writeU32(domain.value)
                ..writeU32(slotIndex)
                ..writeU32(componentIndex)
                ..writeU64(BigInt.from(effectInstanceId ?? 0))
                ..writeStringUtf8(effectParameterId))
              .toBytes(),
    );
  }

  Future<void> setPropertyKeyframe({
    required int compositionId,
    required int layerId,
    required EngineAnimatedPropertyDomain domain,
    required int slotIndex,
    required int componentIndex,
    int? effectInstanceId,
    String effectParameterId = '',
    int? frameIndex,
    int? timeUnits,
    required double value,
  }) async {
    final resolvedTimeUnits = timeUnits ?? _frameIndexToTimeUnits(frameIndex);
    _requireProjectReady();
    await _invokeEngineStatusCommand(
      EngineCommandType.setPropertyKeyframe,
      operation: 'setPropertyKeyframe',
      payload:
          (BinaryWriter()
                ..writeU32(_propertyCommandPayloadVersion)
                ..writeU32(compositionId)
                ..writeU32(layerId)
                ..writeU32(domain.value)
                ..writeU32(slotIndex)
                ..writeU32(componentIndex)
                ..writeU64(BigInt.from(effectInstanceId ?? 0))
                ..writeStringUtf8(effectParameterId)
                ..writeI64(resolvedTimeUnits)
                ..writeF32(value))
              .toBytes(),
    );
  }

  Future<void> deletePropertyKeyframes({
    required int compositionId,
    required int layerId,
    required EngineAnimatedPropertyDomain domain,
    required int slotIndex,
    required int componentIndex,
    int? effectInstanceId,
    String effectParameterId = '',
    List<int>? frames,
    List<int>? timeUnits,
  }) async {
    final resolvedTimeUnits = _resolveKeyframeTimes(
      frames: frames,
      timeUnits: timeUnits,
    );
    _requireProjectReady();
    final writer = BinaryWriter()
      ..writeU32(_propertyCommandPayloadVersion)
      ..writeU32(compositionId)
      ..writeU32(layerId)
      ..writeU32(domain.value)
      ..writeU32(slotIndex)
      ..writeU32(componentIndex)
      ..writeU64(BigInt.from(effectInstanceId ?? 0))
      ..writeStringUtf8(effectParameterId);
    writer.writeList<int>(resolvedTimeUnits, (timeUnit) {
      if (timeUnit < 0) {
        throw ArgumentError.value(timeUnit, 'timeUnits', 'must be >= 0');
      }
      writer.writeI64(timeUnit);
    });
    await _invokeEngineStatusCommand(
      EngineCommandType.deletePropertyKeyframes,
      operation: 'deletePropertyKeyframes',
      payload: writer.toBytes(),
    );
  }

  Future<void> movePropertyKeyframes({
    required int compositionId,
    required int layerId,
    required EngineAnimatedPropertyDomain domain,
    required int slotIndex,
    required int componentIndex,
    int? effectInstanceId,
    String effectParameterId = '',
    List<int>? frames,
    List<int>? timeUnits,
    int? frameDelta,
    int? timeDeltaUnits,
  }) async {
    final resolvedTimeUnits = _resolveKeyframeTimes(
      frames: frames,
      timeUnits: timeUnits,
    );
    final resolvedTimeDeltaUnits =
        timeDeltaUnits ?? _frameIndexToTimeUnits(frameDelta);
    _requireProjectReady();
    final writer = BinaryWriter()
      ..writeU32(_propertyCommandPayloadVersion)
      ..writeU32(compositionId)
      ..writeU32(layerId)
      ..writeU32(domain.value)
      ..writeU32(slotIndex)
      ..writeU32(componentIndex)
      ..writeU64(BigInt.from(effectInstanceId ?? 0))
      ..writeStringUtf8(effectParameterId);
    writer.writeList<int>(resolvedTimeUnits, (timeUnit) {
      if (timeUnit < 0) {
        throw ArgumentError.value(timeUnit, 'timeUnits', 'must be >= 0');
      }
      writer.writeI64(timeUnit);
    });
    writer.writeI64(resolvedTimeDeltaUnits);
    await _invokeEngineStatusCommand(
      EngineCommandType.movePropertyKeyframes,
      operation: 'movePropertyKeyframes',
      payload: writer.toBytes(),
    );
  }

  Future<void> setKeyframeInterpolation({
    required int compositionId,
    required int layerId,
    required EngineAnimatedPropertyDomain domain,
    required int slotIndex,
    required int componentIndex,
    int? effectInstanceId,
    String effectParameterId = '',
    List<int>? frames,
    List<int>? timeUnits,
    required EngineAnimationInterpolationMode interpolation,
  }) async {
    final resolvedTimeUnits = _resolveKeyframeTimes(
      frames: frames,
      timeUnits: timeUnits,
    );
    _requireProjectReady();
    final writer = BinaryWriter()
      ..writeU32(_propertyCommandPayloadVersion)
      ..writeU32(compositionId)
      ..writeU32(layerId)
      ..writeU32(domain.value)
      ..writeU32(slotIndex)
      ..writeU32(componentIndex)
      ..writeU64(BigInt.from(effectInstanceId ?? 0))
      ..writeStringUtf8(effectParameterId);
    writer.writeList<int>(resolvedTimeUnits, (timeUnit) {
      if (timeUnit < 0) {
        throw ArgumentError.value(timeUnit, 'timeUnits', 'must be >= 0');
      }
      writer.writeI64(timeUnit);
    });
    writer.writeU32(interpolation.value);
    await _invokeEngineStatusCommand(
      EngineCommandType.setKeyframeInterpolation,
      operation: 'setKeyframeInterpolation',
      payload: writer.toBytes(),
    );
  }

  Future<void> setKeyframeTangents({
    required int compositionId,
    required int layerId,
    required EngineAnimatedPropertyDomain domain,
    required int slotIndex,
    required int componentIndex,
    int? effectInstanceId,
    String effectParameterId = '',
    List<int>? frames,
    List<int>? timeUnits,
    required EngineAnimationTangentMode inTangentMode,
    required EngineAnimationTangentMode outTangentMode,
    required double inTangentSlope,
    required double outTangentSlope,
    required double inTangentFrameDelta,
    required double outTangentFrameDelta,
  }) async {
    final resolvedTimeUnits = _resolveKeyframeTimes(
      frames: frames,
      timeUnits: timeUnits,
    );
    _requireProjectReady();
    final writer = BinaryWriter()
      ..writeU32(_propertyCommandPayloadVersion)
      ..writeU32(compositionId)
      ..writeU32(layerId)
      ..writeU32(domain.value)
      ..writeU32(slotIndex)
      ..writeU32(componentIndex)
      ..writeU64(BigInt.from(effectInstanceId ?? 0))
      ..writeStringUtf8(effectParameterId);
    writer.writeList<int>(resolvedTimeUnits, (timeUnit) {
      if (timeUnit < 0) {
        throw ArgumentError.value(timeUnit, 'timeUnits', 'must be >= 0');
      }
      writer.writeI64(timeUnit);
    });
    writer
      ..writeU32(inTangentMode.value)
      ..writeU32(outTangentMode.value)
      ..writeF32(inTangentSlope)
      ..writeF32(outTangentSlope)
      ..writeF32(inTangentFrameDelta)
      ..writeF32(outTangentFrameDelta);
    await _invokeEngineStatusCommand(
      EngineCommandType.setKeyframeTangents,
      operation: 'setKeyframeTangents',
      payload: writer.toBytes(),
    );
  }

  int _frameIndexToTimeUnits(int? frameIndex) {
    if (frameIndex == null) {
      throw ArgumentError('frameIndex or timeUnits is required');
    }
    if (frameIndex < 0) {
      throw ArgumentError.value(frameIndex, 'frameIndex', 'must be >= 0');
    }
    return frameIndex * engineAnimationTimeUnitsPerFrame;
  }

  List<int> _resolveKeyframeTimes({List<int>? frames, List<int>? timeUnits}) {
    if (timeUnits != null) {
      return timeUnits;
    }
    if (frames == null) {
      throw ArgumentError('frames or timeUnits is required');
    }
    return [for (final frame in frames) _frameIndexToTimeUnits(frame)];
  }

  Future<void> deleteLayer({
    required int compositionId,
    required int layerId,
  }) async {
    _requireProjectReady();
    await _invokeEngineStatusCommand(
      EngineCommandType.deleteLayer,
      operation: 'deleteLayer',
      payload:
          (BinaryWriter()
                ..writeU32(_commandPayloadVersion)
                ..writeU32(compositionId)
                ..writeU32(layerId))
              .toBytes(),
    );
  }

  Future<Uint8List> deleteLayerForUndo({
    required int compositionId,
    required int layerId,
  }) async {
    _requireProjectReady();
    return _invokeEnginePayloadCommand(
      EngineCommandType.deleteLayerForUndo,
      operation: 'deleteLayerForUndo',
      payload:
          (BinaryWriter()
                ..writeU32(_commandPayloadVersion)
                ..writeU32(compositionId)
                ..writeU32(layerId))
              .toBytes(),
    );
  }

  Future<Uint8List> deleteCompositionForUndo(int compositionId) async {
    _requireProjectReady();
    return _invokeEnginePayloadCommand(
      EngineCommandType.deleteCompositionForUndo,
      operation: 'deleteCompositionForUndo',
      payload:
          (BinaryWriter()
                ..writeU32(_commandPayloadVersion)
                ..writeU32(compositionId))
              .toBytes(),
    );
  }

  Future<void> restoreLayerFromUndoSnapshot(Uint8List snapshot) =>
      restoreNativeUndoToken(snapshot);

  Future<void> restoreCompositionFromUndoSnapshot(Uint8List snapshot) =>
      restoreNativeUndoToken(snapshot);

  Future<void> moveLayer({
    required int compositionId,
    required int layerId,
    required int beforeLayerId,
  }) async {
    _requireProjectReady();
    await _invokeEngineStatusCommand(
      EngineCommandType.moveLayer,
      operation: 'moveLayer',
      payload:
          (BinaryWriter()
                ..writeU32(_commandPayloadVersion)
                ..writeU32(compositionId)
                ..writeU32(layerId)
                ..writeU32(beforeLayerId))
              .toBytes(),
    );
  }

  /// Best-effort high-frequency pointer dispatch.
  ///
  /// Intentionally unawaited to avoid stalling UI input handlers.
  void postPointerUnawaited(EnginePointerEvent event) {
    if (!state.initialized) return;
    BridgeTransportMetrics.instance.recordPointerEvent();
    _logBucketFillPointerEvent('send-async', event);
    _input.invokeMethod<void>(
      'pointerBatch',
      EnginePointerInputBatchV2.encode([event]),
    );
  }

  Future<void> postPointerAwaited(EnginePointerEvent event) async {
    if (!state.initialized) return;
    BridgeTransportMetrics.instance.recordPointerEvent();
    _logBucketFillPointerEvent('send-sync', event);
    await _input.invokeMethod<void>(
      'pointerBatchSync',
      EnginePointerInputBatchV2.encode([event]),
    );
  }

  void _logBucketFillPointerEvent(String lane, EnginePointerEvent event) {
    if (event.type != EnginePointerEventType.down) {
      return;
    }
    BridgeTransportMetrics.instance.recordBucketFillDebug(
      'pointer-down lane=$lane kind=${event.kind.name} '
      'coord=${event.coordinateSpace.name} x=${event.x.toStringAsFixed(2)} '
      'y=${event.y.toStringAsFixed(2)} pressure=${event.pressure.toStringAsFixed(3)} '
      'pointerId=${event.pointerId}',
    );
  }

  Future<EngineResponse> getBrushSettingsCommand() {
    return _invokeEngineCommand(EngineCommandType.brushSettingsGet);
  }

  Future<EngineResponse> setBrushSettingsCommand(Uint8List payload) {
    return _invokeEngineCommand(
      EngineCommandType.brushSettingsSet,
      payload: payload,
    );
  }

  Future<EngineResponse> listBrushPresetsCommand() {
    return _invokeEngineCommand(EngineCommandType.brushPresetList);
  }

  Future<EngineResponse> loadBrushPresetCommand(Uint8List payload) {
    return _invokeEngineCommand(
      EngineCommandType.brushPresetLoad,
      payload: payload,
    );
  }

  Future<EngineResponse> saveBrushPresetCommand(Uint8List payload) {
    return _invokeEngineCommand(
      EngineCommandType.brushPresetSave,
      payload: payload,
    );
  }

  Future<EngineResponse> renameBrushPresetCommand(Uint8List payload) {
    return _invokeEngineCommand(
      EngineCommandType.brushPresetRename,
      payload: payload,
    );
  }

  Future<EngineResponse> deleteBrushPresetCommand(Uint8List payload) {
    return _invokeEngineCommand(
      EngineCommandType.brushPresetDelete,
      payload: payload,
    );
  }

  Future<EngineResponse> previewBrushAssetCommand(Uint8List payload) {
    return _invokeEngineCommand(
      EngineCommandType.brushAssetPreview,
      payload: payload,
    );
  }

  Future<EngineResponse> reloadShaders() {
    return _invokeEngineCommand(EngineCommandType.reloadShaders);
  }

  Future<Uint8List> _invokeEnginePayloadCommand(
    EngineCommandType type, {
    required String operation,
    Uint8List? payload,
  }) async {
    final response = await _invokeEngineCommand(type, payload: payload);
    if (response.failure != null) {
      throw PlatformException(
        code: 'ENGINE_COMMAND_TRANSPORT',
        message: response.failure!.message,
        details: response.failure!.details,
      );
    }
    if (response.statusCode != _engineStatusOk) {
      throw PlatformException(
        code: 'ENGINE_COMMAND_STATUS_${response.statusCode}',
        message:
            response.errorMessage ??
            'Engine $operation command failed with status=${response.statusCode}',
        details: <String, Object?>{
          'operation': operation,
          'type': type.value,
          'statusCode': response.statusCode,
        },
      );
    }
    final responsePayload = response.payload;
    if (responsePayload == null || responsePayload.isEmpty) {
      throw PlatformException(
        code: 'ENGINE_COMMAND_EMPTY_PAYLOAD',
        message: 'Engine $operation command returned an empty payload.',
        details: <String, Object?>{'operation': operation, 'type': type.value},
      );
    }
    return responsePayload;
  }

  Future<void> _invokeSnapshotCommand(
    EngineCommandType type, {
    required String operation,
    required Uint8List snapshot,
  }) async {
    _requireProjectReady();
    if (snapshot.isEmpty) {
      throw ArgumentError.value(
        snapshot.length,
        'snapshot',
        'must be non-empty',
      );
    }
    await _invokeEngineStatusCommand(
      type,
      operation: operation,
      payload: snapshot,
    );
  }

  Future<void> _invokeEngineStatusCommand(
    EngineCommandType type, {
    required String operation,
    Uint8List? payload,
  }) async {
    final response = await _invokeEngineCommand(type, payload: payload);
    if (response.failure != null) {
      throw PlatformException(
        code: 'ENGINE_COMMAND_TRANSPORT',
        message: response.failure!.message,
        details: response.failure!.details,
      );
    }
    if (response.statusCode != _engineStatusOk) {
      throw PlatformException(
        code: 'ENGINE_COMMAND_STATUS_${response.statusCode}',
        message:
            response.errorMessage ??
            'Engine $operation command failed with status=${response.statusCode}',
        details: <String, Object?>{
          'operation': operation,
          'type': type.value,
          'statusCode': response.statusCode,
        },
      );
    }
  }

  /// Sends a command over the binary payload bridge.
  ///
  /// Returns an [EngineResponse] with statusCode and optional response payload.
  /// Private by design: callers should use explicit typed command methods.
  Future<EngineResponse> _invokeEngineCommand(
    EngineCommandType type, {
    Uint8List? payload,
  }) async {
    if (!state.initialized) {
      return const EngineResponse(
        statusCode: -1,
        failure: EngineCommandFailure(
          type: EngineCommandFailureType.notInitialized,
          message: 'Engine is not initialized.',
        ),
      );
    }

    final requestBytes = payload?.lengthInBytes ?? 0;
    final stopwatch = Stopwatch()..start();
    void recordMetrics({required int responseBytes}) {
      BridgeTransportMetrics.instance.recordStateCommandRoundTrip(
        commandType: type.value,
        commandName: type.name,
        requestBytes: requestBytes,
        responseBytes: responseBytes,
        elapsedMicros: stopwatch.elapsedMicroseconds,
      );
    }

    try {
      final shouldLogCommand =
          type == EngineCommandType.createBlankFrameForUndo ||
          type == EngineCommandType.duplicateDrawingForUndo ||
          type == EngineCommandType.insertHoldFrameForUndo ||
          type == EngineCommandType.clearExposureForUndo;
      if (shouldLogCommand) {
        debugPrint(
          '[EngineService] engineCommand begin type=${type.name} '
          'value=${type.value} requestBytes=$requestBytes',
        );
      }
      final result = await _lifecycle.invokeMethod<Map<dynamic, dynamic>>(
        'engineCommand',
        {'type': type.value, 'payload': payload ?? Uint8List(0)},
      );

      if (result == null) {
        recordMetrics(responseBytes: 0);
        if (shouldLogCommand) {
          debugPrint(
            '[EngineService] engineCommand null response type=${type.name}',
          );
        }
        return const EngineResponse(
          statusCode: -1,
          failure: EngineCommandFailure(
            type: EngineCommandFailureType.nullResponse,
            message: 'Engine returned a null command response.',
          ),
        );
      }

      final dynamic rawStatusCode = result['statusCode'];
      if (rawStatusCode is! int) {
        recordMetrics(responseBytes: 0);
        if (shouldLogCommand) {
          debugPrint(
            '[EngineService] engineCommand invalid status type=${type.name} '
            'rawStatus=$rawStatusCode',
          );
        }
        return EngineResponse(
          statusCode: -1,
          failure: EngineCommandFailure(
            type: EngineCommandFailureType.invalidResponse,
            message: 'Engine command response missing integer statusCode.',
            details: rawStatusCode,
          ),
        );
      }

      final payloadBytes = result['payload'];
      final responsePayload = payloadBytes is Uint8List ? payloadBytes : null;
      final rawErrorMessage = result['errorMessage'];
      recordMetrics(responseBytes: responsePayload?.lengthInBytes ?? 0);
      if (shouldLogCommand || rawStatusCode != 0) {
        debugPrint(
          '[EngineService] engineCommand end type=${type.name} '
          'status=$rawStatusCode responseBytes='
          '${responsePayload?.lengthInBytes ?? 0} error=$rawErrorMessage',
        );
      }

      return EngineResponse(
        statusCode: rawStatusCode,
        payload: responsePayload,
        errorMessage: rawErrorMessage is String && rawErrorMessage.isNotEmpty
            ? rawErrorMessage
            : null,
      );
    } on PlatformException catch (error) {
      recordMetrics(responseBytes: 0);
      debugPrint(
        '[EngineService] engineCommand PlatformException type=${type.name} '
        'code=${error.code} message=${error.message} details=${error.details}',
      );
      return EngineResponse(
        statusCode: -1,
        failure: EngineCommandFailure(
          type: EngineCommandFailureType.platformError,
          message: error.message ?? 'PlatformException in engine command.',
          platformCode: error.code,
          details: error.details,
        ),
      );
    } on MissingPluginException catch (error) {
      recordMetrics(responseBytes: 0);
      debugPrint(
        '[EngineService] engineCommand MissingPluginException type=${type.name} '
        'message=${error.message}',
      );
      return EngineResponse(
        statusCode: -1,
        failure: EngineCommandFailure(
          type: EngineCommandFailureType.channelError,
          message: 'Engine lifecycle channel not available.',
          details: error.message,
        ),
      );
    } on TypeError catch (error) {
      recordMetrics(responseBytes: 0);
      debugPrint(
        '[EngineService] engineCommand TypeError type=${type.name} error=$error',
      );
      return EngineResponse(
        statusCode: -1,
        failure: EngineCommandFailure(
          type: EngineCommandFailureType.invalidResponse,
          message: 'Engine command response has unexpected shape.',
          details: error,
        ),
      );
    }
  }

  void _throwIfEngineStatusFailed(String operation, int? status) {
    if (status == null || status == _engineStatusOk) return;
    throw PlatformException(
      code: 'ENGINE_STATUS_$status',
      message: 'Engine $operation failed with status=$status',
    );
  }
}
