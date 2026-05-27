import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_asset_control.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_layout.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_panel_section_descriptor.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_section.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_fields.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_labels.dart';
import 'package:animation_app/features/right_panel/presentation/brush_sections/brush_section_updates.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:animation_app/shared/engine/brush_settings_service.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/app_tooltip.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

const BrushPanelSectionDescriptor maskingBrushSection =
    BrushPanelSectionDescriptor(
      id: 'masking',
      widget: Consumer(builder: _buildMaskingBrushSection),
    );

Widget _buildMaskingBrushSection(
  BuildContext context,
  WidgetRef ref,
  Widget? child,
) {
  final selected = brushPanelSelect(
    ref,
    (s) => (masking: s.maskingBrush, maskUri: s.maskUri),
  );
  final settings = selected.masking;

  BrushSettings updateMasking(
    BrushSettings current,
    MaskingBrushSettings Function(MaskingBrushSettings masking) set,
  ) {
    return current.copyWith(maskingBrush: set(current.maskingBrush));
  }

  BrushSettings updateMaskMirror(
    BrushSettings current,
    MirrorSettings Function(MirrorSettings mirror) set,
  ) {
    return updateMasking(
      current,
      (masking) => masking.copyWith(maskMirror: set(masking.maskMirror)),
    );
  }

  Widget maskBool({
    required String fieldId,
    required String label,
    required bool value,
    required MaskingBrushSettings Function(
      MaskingBrushSettings masking,
      bool next,
    )
    set,
  }) {
    return brushBool(
      ref,
      fieldId: fieldId,
      label: label,
      value: value,
      set: (current, next) =>
          updateMasking(current, (masking) => set(masking, next)),
    );
  }

  Widget maskParam({
    required String fieldId,
    required String label,
    required ParameterSettings value,
    required String specId,
    required MaskingBrushSettings Function(
      MaskingBrushSettings masking,
      ParameterSettings next,
    )
    set,
  }) {
    return brushParam(
      ref,
      fieldId: fieldId,
      label: label,
      value: value,
      specId: specId,
      set: (current, next) =>
          updateMasking(current, (masking) => set(masking, next)),
    );
  }

  Widget maskFloat({
    required String fieldId,
    required String label,
    required double value,
    required String specId,
    required MaskingBrushSettings Function(
      MaskingBrushSettings masking,
      double next,
    )
    set,
  }) {
    return brushFloat(
      ref,
      fieldId: fieldId,
      label: label,
      value: value,
      specId: specId,
      set: (current, next) =>
          updateMasking(current, (masking) => set(masking, next)),
    );
  }

  Widget maskEnum<T extends Enum>({
    required String label,
    required T value,
    required List<T> values,
    required String Function(T value) labelBuilder,
    required MaskingBrushSettings Function(MaskingBrushSettings masking, T next)
    set,
  }) {
    return brushEnum<T>(
      ref,
      label: label,
      value: value,
      values: values,
      labelBuilder: labelBuilder,
      set: (current, next) =>
          updateMasking(current, (masking) => set(masking, next)),
    );
  }

  return BrushSection(
    key: const Key('brush-section-masking'),
    title: 'Masking Brush',
    child: Column(
      spacing: AppDims.gapSm,
      children: [
        BrushAssetControl(
          kind: BrushAssetKind.mask,
          label: 'Mask Asset',
          uri: selected.maskUri,
          onUriChanged: (next) => brushPanelUpdate(
            ref,
            (current) => current.copyWith(maskUri: next),
          ),
        ),
        maskBool(
          fieldId: 'masking-enabled',
          label: 'Masking Enabled',
          value: settings.enabled,
          set: (masking, next) => masking.copyWith(enabled: next),
        ),
        maskEnum<MaskCompositeOp>(
          label: 'Composite Op',
          value: settings.compositeOp,
          values: MaskCompositeOp.values,
          labelBuilder: maskCompositeName,
          set: (masking, next) => masking.copyWith(compositeOp: next),
        ),
        maskEnum<LayerSelectionMode>(
          label: 'Layer Selection',
          value: settings.maskLayerSelection,
          values: LayerSelectionMode.values,
          labelBuilder: layerSelectionName,
          set: (masking, next) => masking.copyWith(maskLayerSelection: next),
        ),
        maskFloat(
          fieldId: 'masking-masterSizeCoeff',
          label: 'Master Size Coeff',
          value: settings.masterSizeCoeff,
          specId: 'masking.masterSizeCoeff',
          set: (masking, next) => masking.copyWith(masterSizeCoeff: next),
        ),
        maskBool(
          fieldId: 'masking-useMasterSize',
          label: 'Use Master Size',
          value: settings.useMasterSize,
          set: (masking, next) => masking.copyWith(useMasterSize: next),
        ),
        maskFloat(
          fieldId: 'masking-maskAngle',
          label: 'Mask Angle',
          value: settings.maskAngle,
          specId: 'masking.maskAngle',
          set: (masking, next) => masking.copyWith(maskAngle: next),
        ),
        const _MaskSpacingDeferredRow(),
        maskParam(
          fieldId: 'masking.maskSize',
          label: 'Mask Size',
          value: settings.maskSize,
          specId: 'masking.maskSize.baseValue',
          set: (masking, next) => masking.copyWith(maskSize: next),
        ),
        maskParam(
          fieldId: 'masking.maskOpacity',
          label: 'Mask Opacity',
          value: settings.maskOpacity,
          specId: 'masking.maskOpacity.baseValue',
          set: (masking, next) => masking.copyWith(maskOpacity: next),
        ),
        maskParam(
          fieldId: 'masking.maskFlow',
          label: 'Mask Flow',
          value: settings.maskFlow,
          specId: 'masking.maskFlow.baseValue',
          set: (masking, next) => masking.copyWith(maskFlow: next),
        ),
        maskParam(
          fieldId: 'masking.maskRotation',
          label: 'Mask Rotation',
          value: settings.maskRotation,
          specId: 'masking.maskRotation.baseValue',
          set: (masking, next) => masking.copyWith(maskRotation: next),
        ),
        maskParam(
          fieldId: 'masking.maskScatter',
          label: 'Mask Scatter',
          value: settings.maskScatter,
          specId: 'masking.maskScatter.baseValue',
          set: (masking, next) => masking.copyWith(maskScatter: next),
        ),
        maskParam(
          fieldId: 'masking.maskRatio',
          label: 'Mask Ratio',
          value: settings.maskRatio,
          specId: 'masking.maskRatio.baseValue',
          set: (masking, next) => masking.copyWith(maskRatio: next),
        ),
        BrushSubsection(
          title: 'Mask Pressure Flags',
          child: Column(
            spacing: AppDims.gapSm,
            children: [
              maskBool(
                fieldId: 'masking-pressureSize',
                label: 'Pressure Size',
                value: settings.pressureSize,
                set: (masking, next) => masking.copyWith(pressureSize: next),
              ),
              maskBool(
                fieldId: 'masking-pressureRotation',
                label: 'Pressure Rotation',
                value: settings.pressureRotation,
                set: (masking, next) =>
                    masking.copyWith(pressureRotation: next),
              ),
              maskBool(
                fieldId: 'masking-pressureScatter',
                label: 'Pressure Scatter',
                value: settings.pressureScatter,
                set: (masking, next) => masking.copyWith(pressureScatter: next),
              ),
              maskBool(
                fieldId: 'masking-pressureRatio',
                label: 'Pressure Ratio',
                value: settings.pressureRatio,
                set: (masking, next) => masking.copyWith(pressureRatio: next),
              ),
              maskBool(
                fieldId: 'masking-pressureMirror',
                label: 'Pressure Mirror',
                value: settings.pressureMirror,
                set: (masking, next) => masking.copyWith(pressureMirror: next),
              ),
            ],
          ),
        ),
        BrushSubsection(
          title: 'Mask Mirror',
          child: Column(
            spacing: AppDims.gapSm,
            children: [
              brushBool(
                ref,
                fieldId: 'masking-maskMirror-horizontal',
                label: 'Horizontal',
                value: settings.maskMirror.horizontalEnabled,
                set: (current, next) => updateMaskMirror(
                  current,
                  (mirror) => mirror.copyWith(horizontalEnabled: next),
                ),
              ),
              brushBool(
                ref,
                fieldId: 'masking-maskMirror-vertical',
                label: 'Vertical',
                value: settings.maskMirror.verticalEnabled,
                set: (current, next) => updateMaskMirror(
                  current,
                  (mirror) => mirror.copyWith(verticalEnabled: next),
                ),
              ),
              brushParam(
                ref,
                fieldId: 'masking.maskMirror.sensor',
                label: 'Sensor',
                value: settings.maskMirror.sensor,
                specId: 'masking.maskMirror.sensor.baseValue',
                set: (current, next) => updateMaskMirror(
                  current,
                  (mirror) => mirror.copyWith(sensor: next),
                ),
              ),
            ],
          ),
        ),
      ],
    ),
  );
}

class _MaskSpacingDeferredRow extends StatelessWidget {
  const _MaskSpacingDeferredRow();

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return AppTooltip(
      message:
          'Deferred: native currently stamps mask texture with brush cadence.',
      child: BrushControlRow(
        label: 'Mask Spacing',
        child: BrushControlFrame(
          child: Align(
            alignment: Alignment.centerLeft,
            child: Padding(
              padding: const EdgeInsets.symmetric(horizontal: AppDims.gapMd),
              child: Text(
                'Deferred',
                style: TextStyle(color: colors.mutedForeground, fontSize: 12),
              ),
            ),
          ),
        ),
      ),
    );
  }
}
