class EngineEffectPackageInfo {
  const EngineEffectPackageInfo({
    required this.id,
    required this.version,
    required this.name,
    required this.description,
    required this.category,
    required this.tags,
    required this.thumbnailRef,
    required this.boundsExpansionPx,
    required this.timeDependent,
    required this.parameterGroups,
    required this.parameterGroupCount,
    required this.programCount,
    required this.operationCount,
  });

  final String id;
  final String version;
  final String name;
  final String? description;
  final String? category;
  final List<String> tags;
  final String? thumbnailRef;
  final double boundsExpansionPx;
  final bool timeDependent;
  final List<EngineEffectParameterGroup> parameterGroups;
  final int parameterGroupCount;
  final int programCount;
  final int operationCount;

  factory EngineEffectPackageInfo.fromMethodChannelMap(
    Map<dynamic, dynamic> map,
  ) {
    final groups = map['parameterGroups'];
    return EngineEffectPackageInfo(
      id: _requiredString(map, 'id'),
      version: _requiredString(map, 'version'),
      name: _requiredString(map, 'name'),
      description: _optionalString(map, 'description'),
      category: _optionalString(map, 'category'),
      tags: _stringList(map['tags']),
      thumbnailRef: _optionalString(map, 'thumbnailRef'),
      boundsExpansionPx: _requiredNumber(map, 'boundsExpansionPx').toDouble(),
      timeDependent: _requiredBool(map, 'timeDependent'),
      parameterGroups: List.unmodifiable([
        for (final group in groups is List ? groups : const <Object?>[])
          if (group is Map<dynamic, dynamic>)
            EngineEffectParameterGroup.fromMethodChannelMap(group)
          else
            throw const FormatException('invalid effect parameter group'),
      ]),
      parameterGroupCount: _requiredInt(map, 'parameterGroupCount'),
      programCount: _requiredInt(map, 'programCount'),
      operationCount: _requiredInt(map, 'operationCount'),
    );
  }

  Map<String, Object?> defaultParameterMap() {
    return {
      for (final group in parameterGroups)
        for (final parameter in group.parameters)
          parameter.id: parameter.defaultValue,
    };
  }
}

class EngineEffectParameterGroup {
  const EngineEffectParameterGroup({
    required this.id,
    required this.label,
    required this.parameters,
  });

  final String? id;
  final String label;
  final List<EngineEffectParameter> parameters;

  factory EngineEffectParameterGroup.fromMethodChannelMap(
    Map<dynamic, dynamic> map,
  ) {
    final parameters = map['parameters'];
    return EngineEffectParameterGroup(
      id: _optionalString(map, 'id'),
      label: _requiredString(map, 'label'),
      parameters: List.unmodifiable([
        for (final parameter
            in parameters is List ? parameters : const <Object?>[])
          if (parameter is Map<dynamic, dynamic>)
            EngineEffectParameter.fromMethodChannelMap(parameter)
          else
            throw const FormatException('invalid effect parameter'),
      ]),
    );
  }
}

class EngineEffectParameter {
  const EngineEffectParameter({
    required this.id,
    required this.type,
    required this.label,
    required this.defaultValue,
    required this.min,
    required this.max,
    required this.step,
    required this.choices,
    required this.animatable,
    required this.enabledWhen,
  });

  final String id;
  final String type;
  final String label;
  final Object? defaultValue;
  final double? min;
  final double? max;
  final double? step;
  final List<EngineEffectEnumChoice> choices;
  final bool animatable;
  final Object? enabledWhen;

  factory EngineEffectParameter.fromMethodChannelMap(
    Map<dynamic, dynamic> map,
  ) {
    final choices = map['choices'];
    return EngineEffectParameter(
      id: _requiredString(map, 'id'),
      type: _requiredString(map, 'type'),
      label: _requiredString(map, 'label'),
      defaultValue: decodeEffectParameterValue(map['default']),
      min: _optionalNumber(map, 'min')?.toDouble(),
      max: _optionalNumber(map, 'max')?.toDouble(),
      step: _optionalNumber(map, 'step')?.toDouble(),
      choices: List.unmodifiable([
        for (final choice in choices is List ? choices : const <Object?>[])
          if (choice is Map<dynamic, dynamic>)
            EngineEffectEnumChoice.fromMethodChannelMap(choice)
          else
            throw const FormatException('invalid effect enum choice'),
      ]),
      animatable: map['animatable'] is bool ? map['animatable'] as bool : true,
      enabledWhen: _jsonLikeValue(map['enabledWhen']),
    );
  }
}

class EngineEffectEnumChoice {
  const EngineEffectEnumChoice({required this.label, required this.value});

  final String label;
  final String value;

  factory EngineEffectEnumChoice.fromMethodChannelMap(
    Map<dynamic, dynamic> map,
  ) {
    return EngineEffectEnumChoice(
      label: _requiredString(map, 'label'),
      value: _requiredString(map, 'value'),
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

  factory EngineEffectDiagnostic.fromMethodChannelMap(
    Map<dynamic, dynamic> map,
  ) {
    return EngineEffectDiagnostic(
      packagePath: _requiredString(map, 'packagePath'),
      effectId: _requiredString(map, 'effectId', allowEmpty: true),
      category: _requiredString(map, 'category'),
      fieldPath: _requiredString(map, 'fieldPath'),
      message: _requiredString(map, 'message'),
    );
  }
}

Object? decodeEffectParameterValue(Object? value) {
  if (value is! Map) {
    return value;
  }
  final type = value['type'];
  final raw = value['value'];
  if (type == 'enum' && raw is int) {
    return raw;
  }
  if (type == 'percent' && raw is num) {
    return raw.toDouble();
  }
  if ((type == 'vec2' || type == 'vec4') && raw is List) {
    return List<double>.unmodifiable(
      raw.map((entry) => (entry as num).toDouble()),
    );
  }
  return raw;
}

String _requiredString(
  Map<dynamic, dynamic> map,
  String key, {
  bool allowEmpty = false,
}) {
  final value = map[key];
  if (value is String && (allowEmpty || value.isNotEmpty)) {
    return value;
  }
  throw FormatException('effect package $key must be string');
}

String? _optionalString(Map<dynamic, dynamic> map, String key) {
  final value = map[key];
  if (value == null) {
    return null;
  }
  if (value is String) {
    return value;
  }
  throw FormatException('effect package $key must be string or null');
}

num _requiredNumber(Map<dynamic, dynamic> map, String key) {
  final value = map[key];
  if (value is num && value.isFinite) {
    return value;
  }
  throw FormatException('effect package $key must be finite number');
}

num? _optionalNumber(Map<dynamic, dynamic> map, String key) {
  final value = map[key];
  if (value == null) {
    return null;
  }
  if (value is num && value.isFinite) {
    return value;
  }
  throw FormatException('effect package $key must be finite number or null');
}

int _requiredInt(Map<dynamic, dynamic> map, String key) {
  final value = map[key];
  if (value is int && value >= 0) {
    return value;
  }
  throw FormatException('effect package $key must be non-negative int');
}

bool _requiredBool(Map<dynamic, dynamic> map, String key) {
  final value = map[key];
  if (value is bool) {
    return value;
  }
  throw FormatException('effect package $key must be bool');
}

List<String> _stringList(Object? value) {
  if (value is! List) {
    return const [];
  }
  return List.unmodifiable([
    for (final entry in value)
      if (entry is String)
        entry
      else
        throw const FormatException(
          'effect package list entries must be strings',
        ),
  ]);
}

Object? _jsonLikeValue(Object? value) {
  if (value is Map) {
    return Map<String, Object?>.unmodifiable({
      for (final entry in value.entries)
        if (entry.key is String)
          entry.key as String: _jsonLikeValue(entry.value),
    });
  }
  if (value is List) {
    return List<Object?>.unmodifiable(value.map(_jsonLikeValue));
  }
  return value;
}
