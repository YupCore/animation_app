import 'brush_decode.dart';
import 'brush_dynamics.dart';
import 'brush_enums.dart';
import 'brush_parameter.dart';
import 'brush_settings_codec.dart';
import 'brush_settings_keys.dart';
import '../binary/binary_reader.dart';
import '../binary/binary_writer.dart';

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
    MaskingKeys.enabled: enabled,
    MaskingKeys.compositeOp: compositeOp.value,
    MaskingKeys.masterSizeCoeff: masterSizeCoeff,
    MaskingKeys.useMasterSize: useMasterSize,
    MaskingKeys.maskLayerSelection: maskLayerSelection.value,
    MaskingKeys.maskSize: maskSize.toMap(),
    MaskingKeys.maskOpacity: maskOpacity.toMap(),
    MaskingKeys.maskFlow: maskFlow.toMap(),
    MaskingKeys.maskRotation: maskRotation.toMap(),
    MaskingKeys.maskScatter: maskScatter.toMap(),
    MaskingKeys.maskRatio: maskRatio.toMap(),
    MaskingKeys.maskAngle: maskAngle,
    MaskingKeys.maskSpacing: maskSpacing,
    MaskingKeys.pressureSize: pressureSize,
    MaskingKeys.pressureRotation: pressureRotation,
    MaskingKeys.pressureScatter: pressureScatter,
    MaskingKeys.pressureRatio: pressureRatio,
    MaskingKeys.pressureMirror: pressureMirror,
    MaskingKeys.maskMirror: maskMirror.toMap(),
  };

  void writeTo(BinaryWriter writer) {
    writer.writeBoolU8(enabled);
    writer.writeU32(compositeOp.value);
    writer.writeF32(masterSizeCoeff);
    writer.writeBoolU8(useMasterSize);
    writer.writeU32(maskLayerSelection.value);
    maskSize.writeTo(writer);
    maskOpacity.writeTo(writer);
    maskFlow.writeTo(writer);
    maskRotation.writeTo(writer);
    maskScatter.writeTo(writer);
    maskRatio.writeTo(writer);
    writer.writeF32(maskAngle);
    writer.writeF32(maskSpacing);
    writer.writeBoolU8(pressureSize);
    writer.writeBoolU8(pressureRotation);
    writer.writeBoolU8(pressureScatter);
    writer.writeBoolU8(pressureRatio);
    writer.writeBoolU8(pressureMirror);
    maskMirror.writeTo(writer);
  }

  factory MaskingBrushSettings.readFrom(BinaryReader reader) {
    return MaskingBrushSettings(
      enabled: reader.readBoolU8(),
      compositeOp: _maskCompositeOpFromValue(reader.readU32()),
      masterSizeCoeff: reader.readF32(),
      useMasterSize: reader.readBoolU8(),
      maskLayerSelection: _layerSelectionModeFromValue(reader.readU32()),
      maskSize: ParameterSettings.readFrom(reader),
      maskOpacity: ParameterSettings.readFrom(reader),
      maskFlow: ParameterSettings.readFrom(reader),
      maskRotation: ParameterSettings.readFrom(reader),
      maskScatter: ParameterSettings.readFrom(reader),
      maskRatio: ParameterSettings.readFrom(reader),
      maskAngle: reader.readF32(),
      maskSpacing: reader.readF32(),
      pressureSize: reader.readBoolU8(),
      pressureRotation: reader.readBoolU8(),
      pressureScatter: reader.readBoolU8(),
      pressureRatio: reader.readBoolU8(),
      pressureMirror: reader.readBoolU8(),
      maskMirror: MirrorSettings.readFrom(reader),
    );
  }

  factory MaskingBrushSettings.fromDynamic(Object? value) {
    final map = asBrushMap(value);
    return MaskingBrushSettings(
      enabled: readBool(map, MaskingKeys.enabled, false),
      compositeOp: readEnumValue(
        MaskCompositeOp.values,
        map[MaskingKeys.compositeOp],
        (value) => value.value,
        MaskCompositeOp.multiply,
      ),
      masterSizeCoeff: readDouble(map, MaskingKeys.masterSizeCoeff, 1.0),
      useMasterSize: readBool(map, MaskingKeys.useMasterSize, true),
      maskLayerSelection: readEnumValue(
        LayerSelectionMode.values,
        map[MaskingKeys.maskLayerSelection],
        (value) => value.value,
        LayerSelectionMode.random,
      ),
      maskSize: readParameter(map, MaskingKeys.maskSize, fallbackValue: 1.0),
      maskOpacity: readParameter(
        map,
        MaskingKeys.maskOpacity,
        fallbackValue: 1.0,
      ),
      maskFlow: readParameter(map, MaskingKeys.maskFlow, fallbackValue: 1.0),
      maskRotation: readParameter(
        map,
        MaskingKeys.maskRotation,
        fallbackValue: 0.0,
      ),
      maskScatter: readParameter(
        map,
        MaskingKeys.maskScatter,
        fallbackValue: 0.0,
      ),
      maskRatio: readParameter(map, MaskingKeys.maskRatio, fallbackValue: 1.0),
      maskAngle: readDouble(map, MaskingKeys.maskAngle, 0.0),
      maskSpacing: readDouble(map, MaskingKeys.maskSpacing, 0.25),
      pressureSize: readBool(map, MaskingKeys.pressureSize, false),
      pressureRotation: readBool(map, MaskingKeys.pressureRotation, false),
      pressureScatter: readBool(map, MaskingKeys.pressureScatter, false),
      pressureRatio: readBool(map, MaskingKeys.pressureRatio, false),
      pressureMirror: readBool(map, MaskingKeys.pressureMirror, false),
      maskMirror: MirrorSettings.fromDynamic(map[MaskingKeys.maskMirror]),
    );
  }
}

MaskCompositeOp _maskCompositeOpFromValue(int value) {
  for (final op in MaskCompositeOp.values) {
    if (op.value == value) {
      return op;
    }
  }
  return MaskCompositeOp.multiply;
}

LayerSelectionMode _layerSelectionModeFromValue(int value) {
  for (final mode in LayerSelectionMode.values) {
    if (mode.value == value) {
      return mode;
    }
  }
  return LayerSelectionMode.random;
}
