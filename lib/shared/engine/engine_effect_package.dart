class EngineEffectPackageInfo {
  const EngineEffectPackageInfo({
    required this.id,
    required this.version,
    required this.name,
    required this.category,
    required this.tags,
    required this.thumbnailRef,
    required this.boundsExpansionPx,
    required this.timeDependent,
    required this.parameterGroupCount,
    required this.programCount,
    required this.operationCount,
  });

  final String id;
  final String version;
  final String name;
  final String? category;
  final List<String> tags;
  final String? thumbnailRef;
  final double boundsExpansionPx;
  final bool timeDependent;
  final int parameterGroupCount;
  final int programCount;
  final int operationCount;

  static EngineEffectPackageInfo fromMethodChannelMap(
    Map<dynamic, dynamic> map,
  ) {
    final id = map['id'];
    final version = map['version'];
    final name = map['name'];
    final category = map['category'];
    final tags = map['tags'];
    final thumbnailRef = map['thumbnailRef'];
    final boundsExpansionPx = map['boundsExpansionPx'];
    final timeDependent = map['timeDependent'];
    final parameterGroupCount = map['parameterGroupCount'];
    final programCount = map['programCount'];
    final operationCount = map['operationCount'];
    if (id is! String || id.isEmpty) {
      throw const FormatException('effect package id must be non-empty string');
    }
    if (version is! String || version.isEmpty) {
      throw const FormatException(
        'effect package version must be non-empty string',
      );
    }
    if (name is! String || name.isEmpty) {
      throw const FormatException(
        'effect package name must be non-empty string',
      );
    }
    if (category != null && category is! String) {
      throw const FormatException('effect package category must be string');
    }
    if (thumbnailRef != null && thumbnailRef is! String) {
      throw const FormatException('effect package thumbnailRef must be string');
    }
    if (tags is! List) {
      throw const FormatException('effect package tags must be a list');
    }
    final typedTags = tags
        .map((entry) {
          if (entry is! String) {
            throw const FormatException(
              'effect package tags must contain strings',
            );
          }
          return entry;
        })
        .toList(growable: false);
    if (boundsExpansionPx is! num || !boundsExpansionPx.isFinite) {
      throw const FormatException(
        'effect package boundsExpansionPx must be finite number',
      );
    }
    if (timeDependent is! bool) {
      throw const FormatException('effect package timeDependent must be bool');
    }
    if (parameterGroupCount is! int || parameterGroupCount < 0) {
      throw const FormatException(
        'effect package parameterGroupCount must be >= 0',
      );
    }
    if (programCount is! int || programCount < 0) {
      throw const FormatException('effect package programCount must be >= 0');
    }
    if (operationCount is! int || operationCount < 0) {
      throw const FormatException('effect package operationCount must be >= 0');
    }

    return EngineEffectPackageInfo(
      id: id,
      version: version,
      name: name,
      category: category as String?,
      tags: List.unmodifiable(typedTags),
      thumbnailRef: thumbnailRef as String?,
      boundsExpansionPx: boundsExpansionPx.toDouble(),
      timeDependent: timeDependent,
      parameterGroupCount: parameterGroupCount,
      programCount: programCount,
      operationCount: operationCount,
    );
  }
}

class EngineEffectDiagnostic {
  const EngineEffectDiagnostic({
    required this.packagePath,
    required this.effectId,
    required this.category,
    required this.fieldPath,
    required this.message,
  });

  final String packagePath;
  final String effectId;
  final String category;
  final String fieldPath;
  final String message;

  static EngineEffectDiagnostic fromMethodChannelMap(
    Map<dynamic, dynamic> map,
  ) {
    final packagePath = map['packagePath'];
    final effectId = map['effectId'];
    final category = map['category'];
    final fieldPath = map['fieldPath'];
    final message = map['message'];
    if (packagePath is! String || packagePath.isEmpty) {
      throw const FormatException(
        'effect diagnostic packagePath must be non-empty string',
      );
    }
    if (effectId is! String) {
      throw const FormatException('effect diagnostic effectId must be string');
    }
    if (category is! String || category.isEmpty) {
      throw const FormatException(
        'effect diagnostic category must be non-empty string',
      );
    }
    if (fieldPath is! String || fieldPath.isEmpty) {
      throw const FormatException(
        'effect diagnostic fieldPath must be non-empty string',
      );
    }
    if (message is! String || message.isEmpty) {
      throw const FormatException(
        'effect diagnostic message must be non-empty string',
      );
    }

    return EngineEffectDiagnostic(
      packagePath: packagePath,
      effectId: effectId,
      category: category,
      fieldPath: fieldPath,
      message: message,
    );
  }
}
