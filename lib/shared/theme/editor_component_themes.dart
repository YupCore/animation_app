import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

/// Centralized editor-wide component styling knobs.
///
/// Tune shared control look here instead of per-widget overrides.
class EditorComponentThemes extends StatelessWidget {
  const EditorComponentThemes({required this.child, super.key});

  final Widget child;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return ComponentTheme<TooltipTheme>(
      data: TooltipTheme(
        surfaceOpacity: 1,
        surfaceBlur: 0,
        padding: const EdgeInsets.symmetric(horizontal: 8, vertical: 6),
        backgroundColor: colors.tooltipBackground,
        borderRadius: BorderRadius.circular(AppDims.radius),
      ),
      child: ComponentTheme<TextFieldTheme>(
        data: TextFieldTheme(
          filled: true,
          borderRadius: BorderRadius.circular(4),
          padding: const EdgeInsets.symmetric(horizontal: 9, vertical: 6),
          border: Border.all(color: colors.editorControlBorder),
        ),
        child: ComponentTheme<SelectTheme>(
          data: SelectTheme(
            borderRadius: BorderRadius.circular(4),
            padding: const EdgeInsets.symmetric(horizontal: 9, vertical: 6),
          ),
          child: ComponentTheme<SliderTheme>(
            data: SliderTheme(
              trackHeight: 4,
              trackColor: colors.editorSliderTrack,
              valueColor: colors.editorSliderValue,
              disabledTrackColor: colors.editorSliderTrackDisabled,
              disabledValueColor: colors.editorSliderValueDisabled,
              thumbColor: colors.editorSliderThumb,
              thumbBorderColor: colors.editorControlBorderStrong,
              thumbFocusedBorderColor: colors.ring,
              thumbSize: 14,
            ),
            child: ComponentTheme<SwitchTheme>(
              data: SwitchTheme(
                activeColor: colors.editorSwitchTrackActive,
                inactiveColor: colors.editorSwitchTrackInactive,
                activeThumbColor: colors.editorSwitchThumbActive,
                inactiveThumbColor: colors.editorSwitchThumbInactive,
                borderRadius: BorderRadius.circular(AppDims.radius),
              ),
              child: ComponentTheme<CheckboxTheme>(
                data: CheckboxTheme(
                  backgroundColor: colors.editorCheckboxBackground,
                  activeColor: colors.editorCheckboxActive,
                  borderColor: colors.editorCheckboxBorder,
                  borderRadius: BorderRadius.circular(AppDims.radiusSm),
                ),
                child: ComponentTheme<RadioTheme>(
                  data: RadioTheme(
                    activeColor: colors.editorRadioActive,
                    borderColor: colors.editorRadioBorder,
                    backgroundColor: colors.editorRadioBackground,
                  ),
                  child: child,
                ),
              ),
            ),
          ),
        ),
      ),
    );
  }
}
