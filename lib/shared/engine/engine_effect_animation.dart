import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';

import 'engine_effect_package.dart';
import 'engine_layer_effect_snapshot.dart';

class EngineEffectAnimatedPropertyDescriptor {
  const EngineEffectAnimatedPropertyDescriptor({
    required this.effectInstanceId,
    required this.effectId,
    required this.effectLabel,
    required this.parameterId,
    required this.parameterLabel,
    required this.slotIndex,
    required this.componentLabels,
  });

  final int effectInstanceId;
  final String effectId;
  final String effectLabel;
  final String parameterId;
  final String parameterLabel;
  final int slotIndex;
  final List<String> componentLabels;

  TimelineAnimatedPropertyId get propertyId =>
      TimelineAnimatedPropertyId.fromEffectParameter(
        effectInstanceId: effectInstanceId,
        slotIndex: slotIndex,
        label: '$effectLabel > $parameterLabel',
        componentLabels: componentLabels,
        effectParameterId: parameterId,
      );
}

List<EngineEffectAnimatedPropertyDescriptor>
buildEffectAnimatedPropertyDescriptors({
  required EngineLayerEffectStackSnapshot? stack,
  required Map<String, EngineEffectPackageInfo> packagesById,
}) {
  if (stack == null || stack.effects.isEmpty) {
    return const <EngineEffectAnimatedPropertyDescriptor>[];
  }
  final descriptors = <EngineEffectAnimatedPropertyDescriptor>[];
  for (final effect in stack.effects) {
    descriptors.addAll(
      buildEffectAnimatedPropertyDescriptorsForEffect(
        effect: effect,
        package: packagesById[effect.effectId],
      ),
    );
  }
  return List<EngineEffectAnimatedPropertyDescriptor>.unmodifiable(descriptors);
}

List<EngineEffectAnimatedPropertyDescriptor>
buildEffectAnimatedPropertyDescriptorsForEffect({
  required EngineLayerEffectSnapshot effect,
  required EngineEffectPackageInfo? package,
}) {
  if (package == null) {
    return const <EngineEffectAnimatedPropertyDescriptor>[];
  }
  final parameters = <EngineEffectParameter>[
    for (final group in package.parameterGroups)
      for (final parameter in group.parameters)
        if (parameter.animatable) parameter,
  ]..sort((left, right) => left.id.compareTo(right.id));
  return List<EngineEffectAnimatedPropertyDescriptor>.unmodifiable([
    for (var slotIndex = 0; slotIndex < parameters.length; slotIndex += 1)
      EngineEffectAnimatedPropertyDescriptor(
        effectInstanceId: effect.effectInstanceId,
        effectId: effect.effectId,
        effectLabel: package.name,
        parameterId: parameters[slotIndex].id,
        parameterLabel: parameters[slotIndex].label,
        slotIndex: slotIndex,
        componentLabels: _componentLabelsForParameter(parameters[slotIndex]),
      ),
  ]);
}

EngineEffectAnimatedPropertyDescriptor? findEffectAnimatedPropertyDescriptor({
  required EngineLayerEffectStackSnapshot? stack,
  required Map<String, EngineEffectPackageInfo> packagesById,
  required TimelineAnimatedPropertyId propertyId,
}) {
  final effectInstanceId = propertyId.effectInstanceId;
  if (propertyId.domain.name != 'layerEffect' ||
      effectInstanceId == null ||
      effectInstanceId <= 0) {
    return null;
  }
  for (final descriptor in buildEffectAnimatedPropertyDescriptors(
    stack: stack,
    packagesById: packagesById,
  )) {
    if (descriptor.effectInstanceId == effectInstanceId &&
        descriptor.slotIndex == propertyId.slotIndex) {
      return descriptor;
    }
  }
  return null;
}

List<String> _componentLabelsForParameter(EngineEffectParameter parameter) {
  switch (parameter.type) {
    case 'vec2':
      return const ['X', 'Y'];
    case 'color':
      return const ['R', 'G', 'B', 'A'];
    default:
      return const ['Value'];
  }
}
