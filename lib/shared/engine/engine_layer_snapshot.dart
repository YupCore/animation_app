import 'package:flutter/services.dart';

enum EngineLayerKind {
  raster(0),
  media(1),
  composition(2),
  audio(3),
  adjustment(4),
  solid(5);

  const EngineLayerKind(this.value);
  final int value;

  static EngineLayerKind fromValue(int value) {
    for (final kind in EngineLayerKind.values) {
      if (kind.value == value) {
        return kind;
      }
    }
    throw const FormatException('unsupported layer kind');
  }
}

enum EngineMediaSourceType {
  staticImage(0),
  imageSequence(1),
  video(2),
  audio(3);

  const EngineMediaSourceType(this.value);
  final int value;

  static EngineMediaSourceType fromValue(int value) {
    for (final type in EngineMediaSourceType.values) {
      if (type.value == value) {
        return type;
      }
    }
    throw const FormatException('unsupported media source type');
  }
}

enum EngineLayerBlendMode {
  normal(0),
  dissolve(1),
  darken(2),
  multiply(3),
  colorBurn(4),
  linearBurn(5),
  darkerColor(6),
  lighten(7),
  screen(8),
  colorDodge(9),
  linearDodge(10),
  lighterColor(11),
  overlay(12),
  softLight(13),
  hardLight(14),
  vividLight(15),
  linearLight(16),
  pinLight(17),
  hardMix(18),
  difference(19),
  exclusion(20),
  subtract(21),
  divide(22),
  hue(23),
  saturation(24),
  color(25),
  luminosity(26);

  const EngineLayerBlendMode(this.value);
  final int value;

  static EngineLayerBlendMode fromValue(int value) {
    for (final mode in EngineLayerBlendMode.values) {
      if (mode.value == value) {
        return mode;
      }
    }
    throw const FormatException('unsupported layer blend mode');
  }
}

enum EngineLayerMaskMode {
  none(0),
  add(1),
  subtract(2),
  intersect(3),
  lighten(4),
  darken(5),
  difference(6);

  const EngineLayerMaskMode(this.value);
  final int value;

  static EngineLayerMaskMode fromValue(int value) {
    for (final mode in EngineLayerMaskMode.values) {
      if (mode.value == value) {
        return mode;
      }
    }
    throw const FormatException('unsupported layer mask mode');
  }
}

class EngineLayerSnapshot {
  const EngineLayerSnapshot({
    required this.compositionId,
    required this.id,
    required this.order,
    required this.kind,
    required this.name,
    this.labelSlot = 0,
    required this.visible,
    this.audioEnabled = true,
    required this.fxCount,
    this.blendMode = EngineLayerBlendMode.normal,
    required this.sourceCompositionId,
    this.maskCount = 0,
    this.isMaskSource = false,
    this.maskTargetLayerId = 0,
    this.startFrame = 0,
    this.endFrameExclusive = 600,
    this.anchorX = 0,
    this.anchorY = 0,
    this.positionX = 0,
    this.positionY = 0,
    this.scaleX = 1,
    this.scaleY = 1,
    this.rotationDegrees = 0,
    this.opacity = 1,
    this.mediaSourceType,
    this.mediaWidth = 0,
    this.mediaHeight = 0,
    this.mediaDurationFrames = 0,
    this.mediaFpsNumerator = 0,
    this.mediaFpsDenominator = 0,
    this.mediaResolved = false,
    this.mediaMissing = false,
    this.audioSourceId = 0,
    this.audioStreamIndex = 0,
    this.audioSourceStartSample = 0,
    this.audioSourceLengthSamples = 0,
    this.audioGain = 1,
    this.audioPan = 0,
    this.audioMuted = false,
    this.audioSolo = false,
    this.solidR = 1,
    this.solidG = 1,
    this.solidB = 1,
    this.solidA = 1,
  });

  final int compositionId;
  final int id;
  final int order;
  final EngineLayerKind kind;
  final String name;
  final int labelSlot;
  final bool visible;
  final bool audioEnabled;
  final int fxCount;
  final EngineLayerBlendMode blendMode;
  final int sourceCompositionId;
  final int maskCount;
  final bool isMaskSource;
  final int maskTargetLayerId;
  final int startFrame;
  final int endFrameExclusive;
  final double anchorX;
  final double anchorY;
  final double positionX;
  final double positionY;
  final double scaleX;
  final double scaleY;
  final double rotationDegrees;
  final double opacity;
  final EngineMediaSourceType? mediaSourceType;
  final int mediaWidth;
  final int mediaHeight;
  final int mediaDurationFrames;
  final int mediaFpsNumerator;
  final int mediaFpsDenominator;
  final bool mediaResolved;
  final bool mediaMissing;
  final int audioSourceId;
  final int audioStreamIndex;
  final int audioSourceStartSample;
  final int audioSourceLengthSamples;
  final double audioGain;
  final double audioPan;
  final bool audioMuted;
  final bool audioSolo;
  final double solidR;
  final double solidG;
  final double solidB;
  final double solidA;

  int get durationFrames => endFrameExclusive - startFrame;

  bool containsFrame(int frameIndex) {
    return frameIndex >= startFrame && frameIndex < endFrameExclusive;
  }

  factory EngineLayerSnapshot.fromMethodChannelMap(Map<dynamic, dynamic> map) {
    final compositionId = map['compositionId'];
    final id = map['id'];
    final order = map['order'];
    final kind = map['kind'];
    final name = map['name'];
    final labelSlot = map['labelSlot'] ?? 0;
    final visible = map['visible'];
    final audioEnabled = map['audioEnabled'] ?? true;
    final fxCount = map['fxCount'];
    final blendMode = map['blendMode'] ?? EngineLayerBlendMode.normal.value;
    final sourceCompositionId = map['sourceCompositionId'];
    final maskCount = map['maskCount'] ?? 0;
    final isMaskSource = map['isMaskSource'] ?? false;
    final maskTargetLayerId = map['maskTargetLayerId'] ?? 0;
    final startFrame = map['startFrame'];
    final endFrameExclusive = map['endFrameExclusive'];
    final anchorX = map['anchorX'];
    final anchorY = map['anchorY'];
    final positionX = map['positionX'];
    final positionY = map['positionY'];
    final scaleX = map['scaleX'];
    final scaleY = map['scaleY'];
    final rotationDegrees = map['rotationDegrees'];
    final opacity = map['opacity'];
    final mediaSourceType = map['mediaSourceType'] ?? 0;
    final mediaWidth = map['mediaWidth'] ?? 0;
    final mediaHeight = map['mediaHeight'] ?? 0;
    final mediaDurationFrames = map['mediaDurationFrames'] ?? 0;
    final mediaFpsNumerator = map['mediaFpsNumerator'] ?? 0;
    final mediaFpsDenominator = map['mediaFpsDenominator'] ?? 0;
    final mediaResolved = map['mediaResolved'] ?? false;
    final mediaMissing = map['mediaMissing'] ?? false;
    final audioSourceId = map['audioSourceId'] ?? 0;
    final audioStreamIndex = map['audioStreamIndex'] ?? 0;
    final audioSourceStartSample = map['audioSourceStartSample'] ?? 0;
    final audioSourceLengthSamples = map['audioSourceLengthSamples'] ?? 0;
    final audioGain = map['audioGain'] ?? 1.0;
    final audioPan = map['audioPan'] ?? 0.0;
    final audioMuted = map['audioMuted'] ?? false;
    final audioSolo = map['audioSolo'] ?? false;
    final hasSolidColor = map['hasSolidColor'] ?? false;
    final solidRRaw = map['solidR'] ?? 0;
    final solidGRaw = map['solidG'] ?? 0;
    final solidBRaw = map['solidB'] ?? 0;
    final solidARaw = map['solidA'] ?? 0;
    if (compositionId is! int || compositionId <= 0) {
      throw const FormatException('layer compositionId must be > 0');
    }
    if (id is! int || id <= 0) {
      throw const FormatException('layer id must be > 0');
    }
    if (order is! int || order < 0) {
      throw const FormatException('layer order must be >= 0');
    }
    if (kind is! int) {
      throw const FormatException('layer kind must be int');
    }
    if (name is! String || name.trim().isEmpty) {
      throw const FormatException('layer name missing');
    }
    if (labelSlot is! int || labelSlot < 0 || labelSlot > 16) {
      throw const FormatException('layer labelSlot must be between 0 and 16');
    }
    if (visible is! bool) {
      throw const FormatException('layer visible must be bool');
    }
    if (audioEnabled is! bool) {
      throw const FormatException('layer audioEnabled must be bool');
    }
    if (fxCount is! int || fxCount < 0) {
      throw const FormatException('layer fxCount must be >= 0');
    }
    if (blendMode is! int) {
      throw const FormatException('layer blendMode must be int');
    }
    if (sourceCompositionId is! int || sourceCompositionId < 0) {
      throw const FormatException('layer sourceCompositionId must be >= 0');
    }
    if (maskCount is! int || maskCount < 0) {
      throw const FormatException('layer maskCount must be >= 0');
    }
    if (isMaskSource is! bool) {
      throw const FormatException('layer isMaskSource must be bool');
    }
    if (maskTargetLayerId is! int || maskTargetLayerId < 0) {
      throw const FormatException('layer maskTargetLayerId must be >= 0');
    }
    if (startFrame is! int || startFrame < 0) {
      throw const FormatException('layer startFrame must be >= 0');
    }
    if (endFrameExclusive is! int || endFrameExclusive <= startFrame) {
      throw const FormatException(
        'layer endFrameExclusive must be > startFrame',
      );
    }
    if (anchorX is! num || !anchorX.isFinite) {
      throw const FormatException('layer anchorX must be finite number');
    }
    if (anchorY is! num || !anchorY.isFinite) {
      throw const FormatException('layer anchorY must be finite number');
    }
    if (positionX is! num || !positionX.isFinite) {
      throw const FormatException('layer positionX must be finite number');
    }
    if (positionY is! num || !positionY.isFinite) {
      throw const FormatException('layer positionY must be finite number');
    }
    if (scaleX is! num || !scaleX.isFinite) {
      throw const FormatException('layer scaleX must be finite number');
    }
    if (scaleY is! num || !scaleY.isFinite) {
      throw const FormatException('layer scaleY must be finite number');
    }
    if (rotationDegrees is! num || !rotationDegrees.isFinite) {
      throw const FormatException(
        'layer rotationDegrees must be finite number',
      );
    }
    if (opacity is! num || !opacity.isFinite) {
      throw const FormatException('layer opacity must be finite number');
    }
    if (mediaSourceType is! int) {
      throw const FormatException('layer mediaSourceType must be int');
    }
    if (mediaWidth is! int || mediaWidth < 0) {
      throw const FormatException('layer mediaWidth must be >= 0');
    }
    if (mediaHeight is! int || mediaHeight < 0) {
      throw const FormatException('layer mediaHeight must be >= 0');
    }
    if (mediaDurationFrames is! int || mediaDurationFrames < 0) {
      throw const FormatException('layer mediaDurationFrames must be >= 0');
    }
    if (mediaFpsNumerator is! int || mediaFpsNumerator < 0) {
      throw const FormatException('layer mediaFpsNumerator must be >= 0');
    }
    if (mediaFpsDenominator is! int || mediaFpsDenominator < 0) {
      throw const FormatException('layer mediaFpsDenominator must be >= 0');
    }
    if (mediaResolved is! bool) {
      throw const FormatException('layer mediaResolved must be bool');
    }
    if (mediaMissing is! bool) {
      throw const FormatException('layer mediaMissing must be bool');
    }
    if (audioSourceId is! int || audioSourceId < 0) {
      throw const FormatException('layer audioSourceId must be >= 0');
    }
    if (audioStreamIndex is! int || audioStreamIndex < 0) {
      throw const FormatException('layer audioStreamIndex must be >= 0');
    }
    if (audioSourceStartSample is! int || audioSourceStartSample < 0) {
      throw const FormatException('layer audioSourceStartSample must be >= 0');
    }
    if (audioSourceLengthSamples is! int || audioSourceLengthSamples < 0) {
      throw const FormatException(
        'layer audioSourceLengthSamples must be >= 0',
      );
    }
    if (audioGain is! num || !audioGain.isFinite) {
      throw const FormatException('layer audioGain must be finite number');
    }
    if (audioPan is! num || !audioPan.isFinite) {
      throw const FormatException('layer audioPan must be finite number');
    }
    if (audioMuted is! bool) {
      throw const FormatException('layer audioMuted must be bool');
    }
    if (audioSolo is! bool) {
      throw const FormatException('layer audioSolo must be bool');
    }
    if (hasSolidColor is! bool) {
      throw const FormatException('layer hasSolidColor must be bool');
    }
    // Solid color is opt-in. When the snapshot's bridge payload omits the
    // solid fields the defaults above cover them. We still validate the
    // runtime type and finiteness when a non-numeric / non-finite value
    // is supplied.
    if (solidRRaw is! num || !solidRRaw.isFinite) {
      throw const FormatException('layer solidR must be finite number');
    }
    if (solidGRaw is! num || !solidGRaw.isFinite) {
      throw const FormatException('layer solidG must be finite number');
    }
    if (solidBRaw is! num || !solidBRaw.isFinite) {
      throw const FormatException('layer solidB must be finite number');
    }
    if (solidARaw is! num || !solidARaw.isFinite) {
      throw const FormatException('layer solidA must be finite number');
    }

    EngineMediaSourceType? parsedMediaSourceType;
    if (kind == EngineLayerKind.media.value) {
      parsedMediaSourceType = EngineMediaSourceType.fromValue(mediaSourceType);
      if (mediaWidth <= 0 || mediaHeight <= 0 || mediaDurationFrames <= 0) {
        throw const FormatException(
          'media layers must include positive media dimensions and duration',
        );
      }
    }

    return EngineLayerSnapshot(
      compositionId: compositionId,
      id: id,
      order: order,
      kind: EngineLayerKind.fromValue(kind),
      name: name,
      labelSlot: labelSlot,
      visible: visible,
      audioEnabled: audioEnabled,
      fxCount: fxCount,
      blendMode: EngineLayerBlendMode.fromValue(blendMode),
      sourceCompositionId: sourceCompositionId,
      maskCount: maskCount,
      isMaskSource: isMaskSource,
      maskTargetLayerId: maskTargetLayerId,
      startFrame: startFrame,
      endFrameExclusive: endFrameExclusive,
      anchorX: anchorX.toDouble(),
      anchorY: anchorY.toDouble(),
      positionX: positionX.toDouble(),
      positionY: positionY.toDouble(),
      scaleX: scaleX.toDouble(),
      scaleY: scaleY.toDouble(),
      rotationDegrees: rotationDegrees.toDouble(),
      opacity: opacity.toDouble(),
      mediaSourceType: parsedMediaSourceType,
      mediaWidth: mediaWidth,
      mediaHeight: mediaHeight,
      mediaDurationFrames: mediaDurationFrames,
      mediaFpsNumerator: mediaFpsNumerator,
      mediaFpsDenominator: mediaFpsDenominator,
      mediaResolved: mediaResolved,
      mediaMissing: mediaMissing,
      audioSourceId: audioSourceId,
      audioStreamIndex: audioStreamIndex,
      audioSourceStartSample: audioSourceStartSample,
      audioSourceLengthSamples: audioSourceLengthSamples,
      audioGain: audioGain.toDouble(),
      audioPan: audioPan.toDouble(),
      audioMuted: audioMuted,
      audioSolo: audioSolo,
      solidR: hasSolidColor ? solidRRaw.toDouble() : 1.0,
      solidG: hasSolidColor ? solidGRaw.toDouble() : 1.0,
      solidB: hasSolidColor ? solidBRaw.toDouble() : 1.0,
      solidA: hasSolidColor ? solidARaw.toDouble() : 1.0,
    );
  }

  @override
  bool operator ==(Object other) {
    return other is EngineLayerSnapshot &&
        other.compositionId == compositionId &&
        other.id == id &&
        other.order == order &&
        other.kind == kind &&
        other.name == name &&
        other.labelSlot == labelSlot &&
        other.visible == visible &&
        other.audioEnabled == audioEnabled &&
        other.fxCount == fxCount &&
        other.blendMode == blendMode &&
        other.sourceCompositionId == sourceCompositionId &&
        other.maskCount == maskCount &&
        other.isMaskSource == isMaskSource &&
        other.maskTargetLayerId == maskTargetLayerId &&
        other.startFrame == startFrame &&
        other.endFrameExclusive == endFrameExclusive &&
        other.anchorX == anchorX &&
        other.anchorY == anchorY &&
        other.positionX == positionX &&
        other.positionY == positionY &&
        other.scaleX == scaleX &&
        other.scaleY == scaleY &&
        other.rotationDegrees == rotationDegrees &&
        other.opacity == opacity &&
        other.mediaSourceType == mediaSourceType &&
        other.mediaWidth == mediaWidth &&
        other.mediaHeight == mediaHeight &&
        other.mediaDurationFrames == mediaDurationFrames &&
        other.mediaFpsNumerator == mediaFpsNumerator &&
        other.mediaFpsDenominator == mediaFpsDenominator &&
        other.mediaResolved == mediaResolved &&
        other.mediaMissing == mediaMissing &&
        other.audioSourceId == audioSourceId &&
        other.audioStreamIndex == audioStreamIndex &&
        other.audioSourceStartSample == audioSourceStartSample &&
        other.audioSourceLengthSamples == audioSourceLengthSamples &&
        other.audioGain == audioGain &&
        other.audioPan == audioPan &&
        other.audioMuted == audioMuted &&
        other.audioSolo == audioSolo;
  }

  @override
  int get hashCode => Object.hashAll(<Object?>[
    compositionId,
    id,
    order,
    kind,
    name,
    labelSlot,
    visible,
    audioEnabled,
    fxCount,
    blendMode,
    sourceCompositionId,
    maskCount,
    isMaskSource,
    maskTargetLayerId,
    startFrame,
    endFrameExclusive,
    anchorX,
    anchorY,
    positionX,
    positionY,
    scaleX,
    scaleY,
    rotationDegrees,
    opacity,
    mediaSourceType,
    mediaWidth,
    mediaHeight,
    mediaDurationFrames,
    mediaFpsNumerator,
    mediaFpsDenominator,
    mediaResolved,
    mediaMissing,
    audioSourceId,
    audioStreamIndex,
    audioSourceStartSample,
    audioSourceLengthSamples,
    audioGain,
    audioPan,
    audioMuted,
    audioSolo,
  ]);
}

class EngineCompositionLayerList {
  const EngineCompositionLayerList({
    required this.compositionId,
    required this.activeLayerId,
    required this.layers,
  });

  final int compositionId;
  final int activeLayerId;
  final List<EngineLayerSnapshot> layers;

  factory EngineCompositionLayerList.fromMethodChannelMap(
    Map<dynamic, dynamic> map,
  ) {
    final compositionId = map['compositionId'];
    final activeLayerId = map['activeLayerId'];
    final layerCount = map['layerCount'];
    final layerList = map['layers'];
    if (compositionId is! int || compositionId <= 0) {
      throw const FormatException('composition layer list id must be > 0');
    }
    if (activeLayerId is! int || activeLayerId < 0) {
      throw const FormatException('composition activeLayerId must be >= 0');
    }
    if (layerList is! List) {
      throw const FormatException('composition layer list missing layers');
    }
    if (layerCount is! int || layerCount != layerList.length) {
      throw const FormatException('composition layerCount mismatch');
    }

    final layers = <EngineLayerSnapshot>[];
    for (var index = 0; index < layerList.length; index += 1) {
      final layer = layerList[index];
      if (layer is! Map<dynamic, dynamic>) {
        throw const FormatException('invalid layer summary entry');
      }
      final snapshot = EngineLayerSnapshot.fromMethodChannelMap(layer);
      if (snapshot.compositionId != compositionId || snapshot.order != index) {
        throw const FormatException('layer summary order mismatch');
      }
      layers.add(snapshot);
    }
    if (activeLayerId != 0 &&
        !layers.any((layer) => layer.id == activeLayerId)) {
      throw const FormatException('active layer id missing from layer list');
    }

    return EngineCompositionLayerList(
      compositionId: compositionId,
      activeLayerId: activeLayerId,
      layers: List.unmodifiable(layers),
    );
  }

  static EngineCompositionLayerList readFromLifecycleResult(Object? result) {
    if (result is! Map) {
      throw PlatformException(
        code: 'BAD_ENGINE_RESPONSE',
        message: 'Composition layers response has unexpected shape.',
        details: result,
      );
    }
    final layerList = result['compositionLayerList'];
    if (layerList is! Map) {
      throw PlatformException(
        code: 'BAD_ENGINE_RESPONSE',
        message: 'Composition layers response missing compositionLayerList.',
        details: result,
      );
    }
    return EngineCompositionLayerList.fromMethodChannelMap(layerList);
  }

  @override
  bool operator ==(Object other) {
    return other is EngineCompositionLayerList &&
        other.compositionId == compositionId &&
        other.activeLayerId == activeLayerId &&
        _listEquals(other.layers, layers);
  }

  @override
  int get hashCode =>
      Object.hash(compositionId, activeLayerId, Object.hashAll(layers));
}

class EngineLayerMaskStackSnapshot {
  const EngineLayerMaskStackSnapshot({
    required this.compositionId,
    required this.targetLayerId,
    required this.slots,
  });

  final int compositionId;
  final int targetLayerId;
  final List<EngineLayerMaskSlotSnapshot> slots;

  factory EngineLayerMaskStackSnapshot.fromMethodChannelMap(
    Map<dynamic, dynamic> map,
  ) {
    final compositionId = map['compositionId'];
    final targetLayerId = map['targetLayerId'];
    final slotCount = map['slotCount'];
    final rawSlots = map['slots'];
    if (compositionId is! int || compositionId <= 0) {
      throw const FormatException('mask stack compositionId must be > 0');
    }
    if (targetLayerId is! int || targetLayerId <= 0) {
      throw const FormatException('mask stack targetLayerId must be > 0');
    }
    if (slotCount is! int || slotCount < 0) {
      throw const FormatException('mask stack slotCount must be >= 0');
    }
    if (rawSlots is! List || rawSlots.length != slotCount) {
      throw const FormatException('mask stack slots mismatch');
    }
    final slots = <EngineLayerMaskSlotSnapshot>[];
    for (var index = 0; index < rawSlots.length; index += 1) {
      final rawSlot = rawSlots[index];
      if (rawSlot is! Map<dynamic, dynamic>) {
        throw const FormatException('mask stack slot entry must be map');
      }
      final slot = EngineLayerMaskSlotSnapshot.fromMethodChannelMap(rawSlot);
      if (slot.compositionId != compositionId ||
          slot.targetLayerId != targetLayerId ||
          slot.order != index) {
        throw const FormatException('mask stack slot order mismatch');
      }
      slots.add(slot);
    }
    return EngineLayerMaskStackSnapshot(
      compositionId: compositionId,
      targetLayerId: targetLayerId,
      slots: List.unmodifiable(slots),
    );
  }

  static EngineLayerMaskStackSnapshot readFromLifecycleResult(Object? result) {
    if (result is! Map) {
      throw PlatformException(
        code: 'BAD_ENGINE_RESPONSE',
        message: 'Mask stack response has unexpected shape.',
        details: result,
      );
    }
    final stack = result['layerMaskStack'];
    if (stack is! Map) {
      throw PlatformException(
        code: 'BAD_ENGINE_RESPONSE',
        message: 'Mask stack response missing layerMaskStack.',
        details: result,
      );
    }
    return EngineLayerMaskStackSnapshot.fromMethodChannelMap(stack);
  }

  @override
  bool operator ==(Object other) {
    return other is EngineLayerMaskStackSnapshot &&
        other.compositionId == compositionId &&
        other.targetLayerId == targetLayerId &&
        _listEquals(other.slots, slots);
  }

  @override
  int get hashCode =>
      Object.hash(compositionId, targetLayerId, Object.hashAll(slots));
}

class EngineLayerMaskSlotSnapshot {
  const EngineLayerMaskSlotSnapshot({
    required this.compositionId,
    required this.targetLayerId,
    required this.slotId,
    required this.order,
    required this.sourceLayerId,
    required this.enabled,
    required this.inverted,
    this.mode = EngineLayerMaskMode.add,
    required this.opacity,
    required this.featherRadius,
  });

  final int compositionId;
  final int targetLayerId;
  final int slotId;
  final int order;
  final int sourceLayerId;
  final bool enabled;
  final bool inverted;
  final EngineLayerMaskMode mode;
  final double opacity;
  final double featherRadius;
  EngineLayerMaskMode get effectiveMode =>
      enabled ? mode : EngineLayerMaskMode.none;

  factory EngineLayerMaskSlotSnapshot.fromMethodChannelMap(
    Map<dynamic, dynamic> map,
  ) {
    final compositionId = map['compositionId'];
    final targetLayerId = map['targetLayerId'];
    final slotId = map['slotId'];
    final order = map['order'];
    final sourceLayerId = map['sourceLayerId'] ?? 0;
    final enabled = map['enabled'];
    final inverted = map['inverted'];
    final mode = map['mode'] ?? EngineLayerMaskMode.add.value;
    final opacity = map['opacity'];
    final featherRadius = map['featherRadius'];
    if (compositionId is! int || compositionId <= 0) {
      throw const FormatException('mask slot compositionId must be > 0');
    }
    if (targetLayerId is! int || targetLayerId <= 0) {
      throw const FormatException('mask slot targetLayerId must be > 0');
    }
    if (slotId is! int || slotId <= 0) {
      throw const FormatException('mask slot slotId must be > 0');
    }
    if (order is! int || order < 0) {
      throw const FormatException('mask slot order must be >= 0');
    }
    if (sourceLayerId is! int || sourceLayerId <= 0) {
      throw const FormatException('mask slot sourceLayerId must be > 0');
    }
    if (enabled is! bool) {
      throw const FormatException('mask slot enabled must be bool');
    }
    if (inverted is! bool) {
      throw const FormatException('mask slot inverted must be bool');
    }
    if (mode is! int) {
      throw const FormatException('mask slot mode must be int');
    }
    if (opacity is! num || !opacity.isFinite) {
      throw const FormatException('mask slot opacity must be finite number');
    }
    if (featherRadius is! num || !featherRadius.isFinite || featherRadius < 0) {
      throw const FormatException(
        'mask slot featherRadius must be finite number >= 0',
      );
    }

    return EngineLayerMaskSlotSnapshot(
      compositionId: compositionId,
      targetLayerId: targetLayerId,
      slotId: slotId,
      order: order,
      sourceLayerId: sourceLayerId,
      enabled: enabled,
      inverted: inverted,
      mode: EngineLayerMaskMode.fromValue(mode),
      opacity: opacity.toDouble(),
      featherRadius: featherRadius.toDouble(),
    );
  }

  @override
  bool operator ==(Object other) {
    return other is EngineLayerMaskSlotSnapshot &&
        other.compositionId == compositionId &&
        other.targetLayerId == targetLayerId &&
        other.slotId == slotId &&
        other.order == order &&
        other.sourceLayerId == sourceLayerId &&
        other.enabled == enabled &&
        other.inverted == inverted &&
        other.mode == mode &&
        other.opacity == opacity &&
        other.featherRadius == featherRadius;
  }

  @override
  int get hashCode => Object.hash(
    compositionId,
    targetLayerId,
    slotId,
    order,
    sourceLayerId,
    enabled,
    inverted,
    mode,
    opacity,
    featherRadius,
  );
}

bool _listEquals<T>(List<T> left, List<T> right) {
  if (identical(left, right)) {
    return true;
  }
  if (left.length != right.length) {
    return false;
  }
  for (var index = 0; index < left.length; index += 1) {
    if (left[index] != right[index]) {
      return false;
    }
  }
  return true;
}
