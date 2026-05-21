import 'dart:async';

import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/app_tooltip.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' hide IconButton;

class TimelinePlaybackButton extends StatelessWidget {
  const TimelinePlaybackButton({
    required this.active,
    required this.onTap,
    super.key,
  });

  final bool active;
  final VoidCallback onTap;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return AppTooltip(
      message: active ? 'Pause playback' : 'Play timeline',
      child: GestureDetector(
        behavior: HitTestBehavior.opaque,
        onTap: onTap,
        child: Container(
          width: 24,
          height: 20,
          alignment: Alignment.center,
          decoration: BoxDecoration(
            color: active
                ? Color.lerp(
                    colors.editorControlSurfaceRaised,
                    colors.primary,
                    0.5,
                  )!
                : colors.editorControlSurfaceRaised,
            border: Border.all(
              color: active ? colors.primary : colors.editorControlBorder,
            ),
            borderRadius: BorderRadius.circular(AppDims.radiusSm),
          ),
          child: Icon(
            active ? Icons.pause_rounded : Icons.play_arrow_rounded,
            size: 14,
            color: colors.foreground,
          ),
        ),
      ),
    );
  }
}

class TimelineCommandGroup extends StatelessWidget {
  const TimelineCommandGroup({
    required this.label,
    required this.children,
    super.key,
  });

  final String label;
  final List<Widget> children;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Padding(
      padding: const EdgeInsets.only(right: 5),
      child: DecoratedBox(
        decoration: BoxDecoration(
          color: colors.editorControlSurface.withValues(alpha: 0.58),
          border: Border.all(color: colors.editorControlBorder),
          borderRadius: BorderRadius.circular(AppDims.radiusSm),
        ),
        child: Padding(
          padding: const EdgeInsets.fromLTRB(5, 2, 3, 2),
          child: Row(
            mainAxisSize: MainAxisSize.min,
            children: [
              Padding(
                padding: const EdgeInsets.only(right: 5),
                child: Text(label).xSmall.muted,
              ),
              ...children,
            ],
          ),
        ),
      ),
    );
  }
}

class TimelineFrameReadout extends StatelessWidget {
  const TimelineFrameReadout({
    required this.frameIndex,
    required this.fpsNumerator,
    required this.fpsDenominator,
    super.key,
  });

  final int frameIndex;
  final int fpsNumerator;
  final int fpsDenominator;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final fps = (fpsNumerator / (fpsDenominator == 0 ? 1 : fpsDenominator))
        .round()
        .clamp(1, 999);
    final seconds = frameIndex ~/ fps;
    final frames = frameIndex % fps;
    final timecode =
        '${(seconds ~/ 60).toString().padLeft(2, '0')}:'
        '${(seconds % 60).toString().padLeft(2, '0')}:'
        '${frames.toString().padLeft(2, '0')}';
    return Container(
      key: const ValueKey('timeline-frame-readout'),
      height: 20,
      alignment: Alignment.center,
      padding: const EdgeInsets.symmetric(horizontal: 7),
      decoration: BoxDecoration(
        color: colors.editorControlSurfaceRaised,
        border: Border.all(color: colors.editorControlBorder),
        borderRadius: BorderRadius.circular(AppDims.radiusSm),
      ),
      child: Text('F ${frameIndex + 1}  $timecode').xSmall.foreground,
    );
  }
}

class TimelineCommandButton extends StatelessWidget {
  const TimelineCommandButton({
    required this.label,
    required this.enabled,
    required this.onTap,
    this.icon,
    super.key,
  });

  final String label;
  final IconData? icon;
  final bool enabled;
  final Future<void> Function() onTap;

  @override
  Widget build(BuildContext context) {
    return TimelineTinyButton(
      label: label,
      icon: icon,
      enabled: enabled,
      selected: false,
      onTap: () => unawaited(onTap()),
    );
  }
}

class TimelineModeButton extends StatelessWidget {
  const TimelineModeButton({
    required this.label,
    required this.selected,
    required this.enabled,
    required this.onTap,
    super.key,
  });

  final String label;
  final bool selected;
  final bool enabled;
  final Future<void> Function() onTap;

  @override
  Widget build(BuildContext context) {
    return TimelineTinyButton(
      label: label,
      enabled: enabled,
      selected: selected,
      onTap: () => unawaited(onTap()),
    );
  }
}

class TimelineIconTinyButton extends StatelessWidget {
  const TimelineIconTinyButton({
    required this.tooltip,
    required this.icon,
    required this.enabled,
    required this.selected,
    required this.onTap,
    super.key,
  });

  final String tooltip;
  final IconData icon;
  final bool enabled;
  final bool selected;
  final VoidCallback onTap;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final background = selected
        ? Color.lerp(colors.editorControlSurfaceRaised, colors.primary, 0.5)!
        : colors.editorControlSurfaceRaised;
    return Padding(
      padding: const EdgeInsets.only(right: 2),
      child: AppTooltip(
        message: tooltip,
        child: GestureDetector(
          behavior: HitTestBehavior.opaque,
          onTap: enabled ? onTap : null,
          child: Container(
            width: 22,
            height: 20,
            alignment: Alignment.center,
            decoration: BoxDecoration(
              color: enabled
                  ? background
                  : colors.editorControlSurface.withValues(alpha: 0.45),
              border: Border.all(
                color: selected ? colors.primary : colors.editorControlBorder,
              ),
              borderRadius: BorderRadius.circular(AppDims.radiusSm),
            ),
            child: Icon(icon, size: 13, color: colors.foreground),
          ),
        ),
      ),
    );
  }
}

class TimelineTinyButton extends StatelessWidget {
  const TimelineTinyButton({
    required this.label,
    required this.enabled,
    required this.selected,
    required this.onTap,
    this.icon,
    super.key,
  });

  final String label;
  final IconData? icon;
  final bool enabled;
  final bool selected;
  final VoidCallback onTap;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final background = selected
        ? Color.lerp(colors.editorControlSurfaceRaised, colors.primary, 0.5)!
        : colors.editorControlSurfaceRaised;
    return Padding(
      padding: const EdgeInsets.only(right: 2),
      child: GestureDetector(
        behavior: HitTestBehavior.opaque,
        onTap: enabled ? onTap : null,
        child: Container(
          height: 20,
          constraints: const BoxConstraints(minWidth: 28),
          alignment: Alignment.center,
          padding: const EdgeInsets.symmetric(horizontal: 6),
          decoration: BoxDecoration(
            color: enabled
                ? background
                : colors.editorControlSurface.withValues(alpha: 0.45),
            border: Border.all(
              color: selected ? colors.primary : colors.editorControlBorder,
            ),
            borderRadius: BorderRadius.circular(AppDims.radiusSm),
          ),
          child: icon == null
              ? Text(
                  label,
                  overflow: TextOverflow.ellipsis,
                ).xSmall.singleLine.ellipsis.foreground
              : Row(
                  mainAxisSize: MainAxisSize.min,
                  children: [
                    Icon(icon, size: 12, color: colors.foreground),
                    const SizedBox(width: 3),
                    Text(
                      label,
                      overflow: TextOverflow.ellipsis,
                    ).xSmall.singleLine.ellipsis.foreground,
                  ],
                ),
        ),
      ),
    );
  }
}
