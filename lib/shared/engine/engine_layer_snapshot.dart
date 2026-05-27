import 'package:flutter/services.dart';

enum EngineLayerKind {
  raster(0),
  image(1),
  video(2),
  text(3),
  shape(4),
  adjustment(5),
  audio(6),
  composition(7);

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

class EngineLayerSnapshot {
  const EngineLayerSnapshot({
    required this.compositionId,
    required this.id,
    required this.order,
    required this.kind,
    required this.name,
    this.labelSlot = 0,
    required this.visible,
    required this.locked,
    required this.fxCount,
    required this.sourceCompositionId,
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
  });

  final int compositionId;
  final int id;
  final int order;
  final EngineLayerKind kind;
  final String name;
  final int labelSlot;
  final bool visible;
  final bool locked;
  final int fxCount;
  final int sourceCompositionId;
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
    final locked = map['locked'];
    final fxCount = map['fxCount'];
    final sourceCompositionId = map['sourceCompositionId'];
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
    if (locked is! bool) {
      throw const FormatException('layer locked must be bool');
    }
    if (fxCount is! int || fxCount < 0) {
      throw const FormatException('layer fxCount must be >= 0');
    }
    if (sourceCompositionId is! int || sourceCompositionId < 0) {
      throw const FormatException('layer sourceCompositionId must be >= 0');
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

    return EngineLayerSnapshot(
      compositionId: compositionId,
      id: id,
      order: order,
      kind: EngineLayerKind.fromValue(kind),
      name: name,
      labelSlot: labelSlot,
      visible: visible,
      locked: locked,
      fxCount: fxCount,
      sourceCompositionId: sourceCompositionId,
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
        other.locked == locked &&
        other.fxCount == fxCount &&
        other.sourceCompositionId == sourceCompositionId &&
        other.startFrame == startFrame &&
        other.endFrameExclusive == endFrameExclusive &&
        other.anchorX == anchorX &&
        other.anchorY == anchorY &&
        other.positionX == positionX &&
        other.positionY == positionY &&
        other.scaleX == scaleX &&
        other.scaleY == scaleY &&
        other.rotationDegrees == rotationDegrees &&
        other.opacity == opacity;
  }

  @override
  int get hashCode => Object.hash(
    compositionId,
    id,
    order,
    kind,
    name,
    labelSlot,
    visible,
    locked,
    fxCount,
    sourceCompositionId,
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
  );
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
