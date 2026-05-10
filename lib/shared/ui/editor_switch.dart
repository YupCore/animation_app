import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter/services.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class EditorSwitch extends StatefulWidget {
  const EditorSwitch({
    required this.value,
    required this.onChanged,
    super.key,
    this.enabled = true,
  });

  final bool value;
  final ValueChanged<bool> onChanged;
  final bool enabled;

  @override
  State<EditorSwitch> createState() => _EditorSwitchState();
}

class _EditorSwitchState extends State<EditorSwitch> {
  static const _duration = Duration(milliseconds: 110);
  bool _focused = false;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final trackColor = widget.value
        ? colors.editorSwitchTrackActive
        : colors.editorSwitchTrackInactive;
    final thumbColor = widget.value
        ? colors.editorSwitchThumbActive
        : colors.editorSwitchThumbInactive;

    return FocusOutline(
      focused: _focused && widget.enabled,
      borderRadius: BorderRadius.circular(AppDims.radius),
      child: GestureDetector(
        onTap: widget.enabled ? () => widget.onChanged(!widget.value) : null,
        child: FocusableActionDetector(
          enabled: widget.enabled,
          mouseCursor: widget.enabled
              ? SystemMouseCursors.click
              : SystemMouseCursors.forbidden,
          onShowFocusHighlight: (focused) => setState(() => _focused = focused),
          actions: {
            ActivateIntent: CallbackAction<ActivateIntent>(
              onInvoke: (_) {
                widget.onChanged(!widget.value);
                return null;
              },
            ),
          },
          shortcuts: const {
            SingleActivator(LogicalKeyboardKey.enter): ActivateIntent(),
            SingleActivator(LogicalKeyboardKey.space): ActivateIntent(),
          },
          child: AnimatedContainer(
            duration: _duration,
            width: 36,
            height: 20,
            padding: const EdgeInsets.all(3),
            decoration: BoxDecoration(
              color: widget.enabled ? trackColor : colors.muted,
              borderRadius: BorderRadius.circular(AppDims.radius),
              border: Border.all(color: colors.editorControlBorder),
            ),
            child: Stack(
              children: [
                AnimatedPositioned(
                  duration: _duration,
                  curve: Curves.easeOutCubic,
                  left: widget.value ? 16 : 0,
                  top: 0,
                  bottom: 0,
                  child: AnimatedContainer(
                    duration: _duration,
                    width: 14,
                    decoration: BoxDecoration(
                      color: widget.enabled
                          ? thumbColor
                          : colors.mutedForeground,
                      borderRadius: BorderRadius.circular(AppDims.radiusSm),
                    ),
                  ),
                ),
              ],
            ),
          ),
        ),
      ),
    );
  }
}
