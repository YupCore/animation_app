import 'brush_dynamics.dart';
import 'brush_enums.dart';
import 'brush_parameter.dart';
import 'brush_settings_codec.dart';

class MaskingBrushSettings {
  const MaskingBrushSettings({
    this.enabled = false,
    this.compositeOp = MaskCompositeOp.multiply,
    this.masterSizeCoeff = 1.0,
    this.useMasterSize = true,
    this.maskLayerSelection = LayerSelectionMode.random,
    this.maskSize = const ParameterSettings(baseValue: 1.0),
    this.maskOpacity = const ParameterSettings(baseValue: 1.0),
    this.maskFlow = const ParameterSettings(baseValue: 1.0),
    this.maskRotation = const ParameterSettings(baseValue: 0.0),
    this.maskScatter = const ParameterSettings(baseValue: 0.0),
    this.maskRatio = const ParameterSettings(baseValue: 1.0),
    this.maskAngle = 0.0,
    this.maskSpacing = 0.25,
    this.pressureSize = false,
    this.pressureRotation = false,
    this.pressureScatter = false,
    this.pressureRatio = false,
    this.pressureMirror = false,
    this.maskMirror = const MirrorSettings(),
  });

  final bool enabled;
  final MaskCompositeOp compositeOp;
  final double masterSizeCoeff;
  final bool useMasterSize;
  final LayerSelectionMode maskLayerSelection;
  final ParameterSettings maskSize;
  final ParameterSettings maskOpacity;
  final ParameterSettings maskFlow;
  final ParameterSettings maskRotation;
  final ParameterSettings maskScatter;
  final ParameterSettings maskRatio;
  final double maskAngle;
  final double maskSpacing;
  final bool pressureSize;
  final bool pressureRotation;
  final bool pressureScatter;
  final bool pressureRatio;
  final bool pressureMirror;
  final MirrorSettings maskMirror;

  MaskingBrushSettings copyWith({
    bool? enabled,
    MaskCompositeOp? compositeOp,
    double? masterSizeCoeff,
    bool? useMasterSize,
    LayerSelectionMode? maskLayerSelection,
    ParameterSettings? maskSize,
    ParameterSettings? maskOpacity,
    ParameterSettings? maskFlow,
    ParameterSettings? maskRotation,
    ParameterSettings? maskScatter,
    ParameterSettings? maskRatio,
    double? maskAngle,
    double? maskSpacing,
    bool? pressureSize,
    bool? pressureRotation,
    bool? pressureScatter,
    bool? pressureRatio,
    bool? pressureMirror,
    MirrorSettings? maskMirror,
  }) {
    return MaskingBrushSettings(
      enabled: enabled ?? this.enabled,
      compositeOp: compositeOp ?? this.compositeOp,
      masterSizeCoeff: masterSizeCoeff ?? this.masterSizeCoeff,
      useMasterSize: useMasterSize ?? this.useMasterSize,
      maskLayerSelection: maskLayerSelection ?? this.maskLayerSelection,
      maskSize: maskSize ?? this.maskSize,
      maskOpacity: maskOpacity ?? this.maskOpacity,
      maskFlow: maskFlow ?? this.maskFlow,
      maskRotation: maskRotation ?? this.maskRotation,
      maskScatter: maskScatter ?? this.maskScatter,
      maskRatio: maskRatio ?? this.maskRatio,
      maskAngle: maskAngle ?? this.maskAngle,
      maskSpacing: maskSpacing ?? this.maskSpacing,
      pressureSize: pressureSize ?? this.pressureSize,
      pressureRotation: pressureRotation ?? this.pressureRotation,
      pressureScatter: pressureScatter ?? this.pressureScatter,
      pressureRatio: pressureRatio ?? this.pressureRatio,
      pressureMirror: pressureMirror ?? this.pressureMirror,
      maskMirror: maskMirror ?? this.maskMirror,
    );
  }

  Map<String, Object> toMap() => {
    'enabled': enabled,
    'compositeOp': compositeOp.value,
    'masterSizeCoeff': masterSizeCoeff,
    'useMasterSize': useMasterSize,
    'maskLayerSelection': maskLayerSelection.value,
    'maskSize': maskSize.toMap(),
    'maskOpacity': maskOpacity.toMap(),
    'maskFlow': maskFlow.toMap(),
    'maskRotation': maskRotation.toMap(),
    'maskScatter': maskScatter.toMap(),
    'maskRatio': maskRatio.toMap(),
    'maskAngle': maskAngle,
    'maskSpacing': maskSpacing,
    'pressureSize': pressureSize,
    'pressureRotation': pressureRotation,
    'pressureScatter': pressureScatter,
    'pressureRatio': pressureRatio,
    'pressureMirror': pressureMirror,
    'maskMirror': maskMirror.toMap(),
  };

  factory MaskingBrushSettings.fromDynamic(Object? value) {
    final map = asBrushMap(value);
    return MaskingBrushSettings(
      enabled: readBool(map, 'enabled', false),
      compositeOp: readEnumIndex(
        MaskCompositeOp.values,
        map['compositeOp'],
        MaskCompositeOp.multiply,
      ),
      masterSizeCoeff: readDouble(map, 'masterSizeCoeff', 1.0),
      useMasterSize: readBool(map, 'useMasterSize', true),
      maskLayerSelection: readEnumIndex(
        LayerSelectionMode.values,
        map['maskLayerSelection'],
        LayerSelectionMode.random,
      ),
      maskSize: readParameter(map, 'maskSize', fallbackValue: 1.0),
      maskOpacity: readParameter(map, 'maskOpacity', fallbackValue: 1.0),
      maskFlow: readParameter(map, 'maskFlow', fallbackValue: 1.0),
      maskRotation: readParameter(map, 'maskRotation', fallbackValue: 0.0),
      maskScatter: readParameter(map, 'maskScatter', fallbackValue: 0.0),
      maskRatio: readParameter(map, 'maskRatio', fallbackValue: 1.0),
      maskAngle: readDouble(map, 'maskAngle', 0.0),
      maskSpacing: readDouble(map, 'maskSpacing', 0.25),
      pressureSize: readBool(map, 'pressureSize', false),
      pressureRotation: readBool(map, 'pressureRotation', false),
      pressureScatter: readBool(map, 'pressureScatter', false),
      pressureRatio: readBool(map, 'pressureRatio', false),
      pressureMirror: readBool(map, 'pressureMirror', false),
      maskMirror: MirrorSettings.fromDynamic(map['maskMirror']),
    );
  }
}
