import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/theme/icons.dart';
import 'package:animation_app/shared/ui/app_tooltip.dart';
import 'package:animation_app/shared/ui/drag_input_field.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_svg/flutter_svg.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart'
    hide Column, Expanded, Row, Positioned, Stack;

enum AnimatedPropertyGroupLayout { inspector, timelineTree }

const double _timelineKeyframeClusterWidth = 46;

enum AnimatedPropertyIconActionTone { accent, neutral }

Color _animatedPropertyHoverSurface(ColorScheme colors) =>
    colors.editorControlSurfaceRaised.withValues(alpha: 0.95);

Color _animatedPropertyDisabledForeground(ColorScheme colors) =>
    colors.mutedForeground.withValues(alpha: 0.45);

Color _animatedPropertyNeutralForeground(ColorScheme colors) =>
    colors.foreground.withValues(alpha: 0.88);

class AnimatedPropertyState {
  const AnimatedPropertyState({
    this.animated = false,
    this.selected = false,
    this.keyAtCurrentFrame = false,
    this.canJumpToPreviousKey = false,
    this.canJumpToNextKey = false,
  });

  static const empty = AnimatedPropertyState();

  final bool animated;
  final bool selected;
  final bool keyAtCurrentFrame;
  final bool canJumpToPreviousKey;
  final bool canJumpToNextKey;

  @override
  bool operator ==(Object other) {
    return other is AnimatedPropertyState &&
        other.animated == animated &&
        other.selected == selected &&
        other.keyAtCurrentFrame == keyAtCurrentFrame &&
        other.canJumpToPreviousKey == canJumpToPreviousKey &&
        other.canJumpToNextKey == canJumpToNextKey;
  }

  @override
  int get hashCode => Object.hash(
    animated,
    selected,
    keyAtCurrentFrame,
    canJumpToPreviousKey,
    canJumpToNextKey,
  );
}

AnimatedPropertyState animatedPropertyStateFromTimeline({
  required List<EngineAnimatedPropertyGroupSnapshot> groups,
  required TimelineAnimatedPropertyId propertyId,
  required int activeFrame,
  required bool selected,
}) {
  final derived = timelineDerivedPropertyState(
    groups: groups,
    propertyId: propertyId,
    activeFrame: activeFrame,
    selected: selected,
  );
  return AnimatedPropertyState(
    animated: derived.animated,
    selected: derived.selected,
    keyAtCurrentFrame: derived.keyAtCurrentFrame,
    canJumpToPreviousKey: derived.canJumpToPreviousKey,
    canJumpToNextKey: derived.canJumpToNextKey,
  );
}

class AnimatedPropertyGroupSection extends StatelessWidget {
  const AnimatedPropertyGroupSection({
    super.key,
    required this.layout,
    required this.title,
    required this.children,
    this.timelineTitle,
    this.expanded = true,
    this.onToggleExpanded,
    this.headerToggleKey,
    this.timelineHeaderKey,
    this.timelineLeadingWidth = 0,
    this.showInspectorHeader = false,
    this.showResetAction = false,
    this.showTimelineResetAction = false,
    this.resetEnabled = true,
    this.onReset,
    this.inspectorHeaderBottomSpacing = 0,
  });

  final AnimatedPropertyGroupLayout layout;
  final String title;
  final String? timelineTitle;
  final List<Widget> children;
  final bool expanded;
  final VoidCallback? onToggleExpanded;
  final Key? headerToggleKey;
  final Key? timelineHeaderKey;
  final double timelineLeadingWidth;
  final bool showInspectorHeader;
  final bool showResetAction;
  final bool showTimelineResetAction;
  final bool resetEnabled;
  final VoidCallback? onReset;
  final double inspectorHeaderBottomSpacing;

  bool get _isTimelineTree =>
      layout == AnimatedPropertyGroupLayout.timelineTree;

  @override
  Widget build(BuildContext context) {
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        if (_isTimelineTree) _buildTimelineHeader(context),
        if (!_isTimelineTree && showInspectorHeader)
          Padding(
            padding: EdgeInsets.only(bottom: inspectorHeaderBottomSpacing),
            child: Row(
              children: [
                Text(title).small.foreground,
                const Spacer(),
                if (showResetAction)
                  AnimatedPropertyTextAction(
                    label: 'Reset',
                    enabled: resetEnabled,
                    onPressed: onReset ?? () {},
                  ),
              ],
            ),
          ),
        if (!_isTimelineTree || expanded) ...children,
      ],
    );
  }

  Widget _buildTimelineHeader(BuildContext context) {
    final headerTitle = timelineTitle ?? title;
    return SizedBox(
      key: timelineHeaderKey,
      height: AppDims.timelineTransformTreeRowHeight,
      child: Row(
        children: [
          SizedBox(width: timelineLeadingWidth),
          KeyedSubtree(
            key: headerToggleKey,
            child: AnimatedPropertyIconAction(
              width: 16,
              enabled: onToggleExpanded != null,
              onPressed: onToggleExpanded,
              child: Icon(
                expanded ? LucideIcons.chevronDown : LucideIcons.chevronRight,
                size: 13,
              ),
            ),
          ),
          Text(headerTitle).xSmall.foreground,
          if (showTimelineResetAction) ...[
            const SizedBox(width: 8),
            AnimatedPropertyTextAction(
              label: 'Reset',
              enabled: resetEnabled,
              onPressed: onReset ?? () {},
            ),
          ],
        ],
      ),
    );
  }
}

class AnimatedPropertyTreeLabelRow extends StatelessWidget {
  const AnimatedPropertyTreeLabelRow({
    required this.leadingWidth,
    required this.label,
    this.indent = 16,
    this.expandLabel = false,
    super.key,
  });

  final double leadingWidth;
  final String label;
  final double indent;
  final bool expandLabel;

  @override
  Widget build(BuildContext context) {
    final labelWidget = Text(label).xSmall.foreground;
    return SizedBox(
      height: AppDims.timelineTransformTreeRowHeight,
      child: Row(
        children: [
          SizedBox(width: leadingWidth + indent),
          if (expandLabel) Expanded(child: labelWidget) else labelWidget,
        ],
      ),
    );
  }
}

class AnimatedPropertyNumericFieldModel {
  const AnimatedPropertyNumericFieldModel({
    required this.id,
    required this.value,
    required this.readOnly,
    required this.decimals,
    required this.onCommit,
    this.onPreview,
    this.percentMode = false,
    this.minValue,
    this.maxValue,
  });

  final String id;
  final double value;
  final bool readOnly;
  final int decimals;
  final bool percentMode;
  final double? minValue;
  final double? maxValue;
  final ValueChanged<double>? onPreview;
  final ValueChanged<double> onCommit;
}

class AnimatedPropertyEditorRow extends StatelessWidget {
  const AnimatedPropertyEditorRow({
    super.key,
    this.rowKey,
    required this.layout,
    required this.timelineLeadingWidth,
    required this.label,
    required this.showStopwatch,
    required this.propertyState,
    required this.values,
    this.onPropertyTap,
    this.onToggleAnimation,
    this.onToggleKeyframe,
    this.animationButtonKey,
    this.keyframeButtonKey,
    this.previousButtonKey,
    this.nextButtonKey,
    this.onPreviousKey,
    this.onNextKey,
    this.leadingControl,
    this.labelWidth,
    this.leadingControlWidth = 14,
    this.padding = EdgeInsets.zero,
    this.animationActionEnabled = true,
    this.keyframeActionEnabled = true,
    this.showKeyframeButton = false,
    this.keyframeIcon,
  });

  final Key? rowKey;
  final AnimatedPropertyGroupLayout layout;
  final double timelineLeadingWidth;
  final String label;
  final bool showStopwatch;
  final AnimatedPropertyState propertyState;
  final Widget values;
  final VoidCallback? onPropertyTap;
  final VoidCallback? onToggleAnimation;
  final VoidCallback? onToggleKeyframe;
  final Key? animationButtonKey;
  final Key? keyframeButtonKey;
  final Key? previousButtonKey;
  final Key? nextButtonKey;
  final VoidCallback? onPreviousKey;
  final VoidCallback? onNextKey;
  final Widget? leadingControl;
  final double? labelWidth;
  final double leadingControlWidth;
  final EdgeInsetsGeometry padding;
  final bool animationActionEnabled;
  final bool keyframeActionEnabled;
  final bool showKeyframeButton;
  final Widget? keyframeIcon;

  bool get _isTimelineTree =>
      layout == AnimatedPropertyGroupLayout.timelineTree;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final highlighted = propertyState.selected;
    final resolvedLabelWidth = labelWidth ?? (_isTimelineTree ? 134.0 : 162.0);
    final renderKeyframeButton = showKeyframeButton || onToggleKeyframe != null;
    final renderTimelineKeyframeCluster =
        propertyState.animated &&
        (renderKeyframeButton || onPreviousKey != null || onNextKey != null);
    return Container(
      key: rowKey,
      decoration: highlighted
          ? BoxDecoration(
              color: colors.primary.withValues(alpha: 0.08),
              borderRadius: BorderRadius.circular(AppDims.radiusSm),
            )
          : null,
      child: SizedBox(
        height: _isTimelineTree ? AppDims.timelineTransformTreeRowHeight : null,
        child: Padding(
          padding: padding,
          child: Stack(
            children: [
              Row(
                children: [
                  if (_isTimelineTree) SizedBox(width: timelineLeadingWidth + 16),
                  SizedBox(
                    width: resolvedLabelWidth,
                    child: Row(
                      children: [
                        if (showStopwatch)
                          AnimatedPropertyStopwatchAction(
                            key: animationButtonKey,
                            tooltip: propertyState.animated
                                ? 'Disable animation'
                                : 'Enable animation',
                            enabled:
                                animationActionEnabled && onToggleAnimation != null,
                            animated: propertyState.animated,
                            onPressed: onToggleAnimation,
                          ),
                        if (showStopwatch) const SizedBox(width: 2),
                        Expanded(
                          child: GestureDetector(
                            behavior: HitTestBehavior.opaque,
                            onTap: onPropertyTap,
                            child: Text(
                              label,
                            ).xSmall.singleLine.ellipsis.foreground,
                          ),
                        ),
                      ],
                    ),
                  ),
                  SizedBox(
                    width: leadingControlWidth,
                    child: Align(
                      alignment: Alignment.centerLeft,
                      child: leadingControl ?? const SizedBox.shrink(),
                    ),
                  ),
                  Align(
                    alignment: Alignment.centerLeft,
                    child: values,
                  ),
                ],
              ),
              if (showStopwatch)
                Positioned(
                  left: 0,
                  top: 0,
                  bottom: 0,
                  width: _timelineKeyframeClusterWidth,
                  child: Align(
                    alignment: Alignment.centerLeft,
                    child: renderTimelineKeyframeCluster
                        ? Row(
                            mainAxisSize: MainAxisSize.min,
                            children: [
                              if (onPreviousKey != null)
                                AnimatedPropertyIconAction(
                                  key: previousButtonKey,
                                  tooltip: 'Previous key',
                                  enabled:
                                      propertyState.canJumpToPreviousKey &&
                                      onPreviousKey != null,
                                  tone: AnimatedPropertyIconActionTone.neutral,
                                  onPressed: onPreviousKey,
                                  child: const Icon(
                                    LucideIcons.chevronLeft,
                                    size: 11,
                                  ),
                                ),
                              if (renderKeyframeButton)
                                Visibility(
                                  key: keyframeButtonKey,
                                  visible: propertyState.animated,
                                  maintainState: true,
                                  maintainAnimation: true,
                                  maintainSize: true,
                                  child: AnimatedPropertyIconAction(
                                    tooltip:
                                        propertyState.keyAtCurrentFrame
                                        ? 'Remove key at current frame'
                                        : 'Add key at current frame',
                                    enabled:
                                        propertyState.animated &&
                                        keyframeActionEnabled &&
                                        onToggleKeyframe != null,
                                    tone: AnimatedPropertyIconActionTone.neutral,
                                    onPressed: onToggleKeyframe,
                                    child: keyframeIcon ??
                                        _AnimatedPropertyDiamondIcon(
                                          filled:
                                              propertyState.keyAtCurrentFrame,
                                        ),
                                  ),
                                ),
                              if (onNextKey != null)
                                AnimatedPropertyIconAction(
                                  key: nextButtonKey,
                                  tooltip: 'Next key',
                                  enabled:
                                      propertyState.canJumpToNextKey &&
                                      onNextKey != null,
                                  tone: AnimatedPropertyIconActionTone.neutral,
                                  onPressed: onNextKey,
                                  child: const Icon(
                                    LucideIcons.chevronRight,
                                    size: 11,
                                  ),
                                ),
                            ],
                          )
                        : const SizedBox.shrink(),
                  ),
                ),
            ],
          ),
        ),
      ),
    );
  }
}

class AnimatedPropertyTextAction extends StatefulWidget {
  const AnimatedPropertyTextAction({
    super.key,
    required this.label,
    required this.enabled,
    required this.onPressed,
  });

  final String label;
  final bool enabled;
  final VoidCallback onPressed;

  @override
  State<AnimatedPropertyTextAction> createState() =>
      _AnimatedPropertyTextActionState();
}

class _AnimatedPropertyTextActionState
    extends State<AnimatedPropertyTextAction> {
  bool _hovered = false;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final enabled = widget.enabled;
    final color = enabled
        ? (_hovered ? colors.primary : colors.editorValueText)
        : colors.mutedForeground.withValues(alpha: 0.45);
    return MouseRegion(
      cursor: enabled ? SystemMouseCursors.click : MouseCursor.defer,
      onEnter: (_) {
        if (enabled) {
          setState(() => _hovered = true);
        }
      },
      onExit: (_) {
        if (_hovered) {
          setState(() => _hovered = false);
        }
      },
      child: GestureDetector(
        behavior: HitTestBehavior.opaque,
        onTap: enabled ? widget.onPressed : null,
        child: AnimatedContainer(
          duration: const Duration(milliseconds: 80),
          curve: Curves.easeOut,
          padding: const EdgeInsets.symmetric(horizontal: 3, vertical: 2),
          decoration: BoxDecoration(
            color: _hovered && enabled
                ? _animatedPropertyHoverSurface(colors)
                : Colors.transparent,
            borderRadius: BorderRadius.circular(AppDims.radiusSm),
          ),
          child: Text(
            widget.label,
            style: TextStyle(color: color, fontSize: 11, height: 1),
          ),
        ),
      ),
    );
  }
}

class AnimatedPropertyStopwatchAction extends StatefulWidget {
  const AnimatedPropertyStopwatchAction({
    super.key,
    required this.enabled,
    required this.animated,
    required this.onPressed,
    this.tooltip,
  });

  final bool enabled;
  final bool animated;
  final VoidCallback? onPressed;
  final String? tooltip;

  @override
  State<AnimatedPropertyStopwatchAction> createState() =>
      _AnimatedPropertyStopwatchActionState();
}

class _AnimatedPropertyStopwatchActionState
    extends State<AnimatedPropertyStopwatchAction> {
  bool _hovered = false;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final enabled = widget.enabled && widget.onPressed != null;
    final iconColor = widget.animated
        ? colors.editorValueText
        : enabled
        ? _animatedPropertyNeutralForeground(colors)
        : _animatedPropertyDisabledForeground(colors);
    final body = MouseRegion(
      cursor: enabled ? SystemMouseCursors.click : MouseCursor.defer,
      onEnter: (_) {
        if (enabled) {
          setState(() => _hovered = true);
        }
      },
      onExit: (_) {
        if (_hovered) {
          setState(() => _hovered = false);
        }
      },
      child: GestureDetector(
        behavior: HitTestBehavior.opaque,
        onTap: enabled ? widget.onPressed : null,
        child: AnimatedContainer(
          duration: const Duration(milliseconds: 80),
          curve: Curves.easeOut,
          width: 14,
          height: 16,
          decoration: BoxDecoration(
            color: _hovered && enabled
                ? _animatedPropertyHoverSurface(colors)
                : Colors.transparent,
            borderRadius: BorderRadius.circular(AppDims.radiusSm),
          ),
          child: Center(
            child: SvgPicture.asset(
              widget.animated
                  ? CustomIcon.stopwatch
                  : CustomIcon.stopwatchNoHand,
              width: 12,
              height: 12,
              colorFilter: ColorFilter.mode(iconColor, BlendMode.srcIn),
            ),
          ),
        ),
      ),
    );
    final tooltip = widget.tooltip;
    if (tooltip == null || tooltip.isEmpty) {
      return body;
    }
    return AppTooltip(message: tooltip, child: body);
  }
}

class AnimatedPropertyIconAction extends StatefulWidget {
  const AnimatedPropertyIconAction({
    required this.enabled,
    required this.onPressed,
    required this.child,
    this.tooltip,
    this.selected = false,
    this.tone = AnimatedPropertyIconActionTone.accent,
    this.width = 14,
    super.key,
  });

  final bool enabled;
  final VoidCallback? onPressed;
  final Widget child;
  final String? tooltip;
  final bool selected;
  final AnimatedPropertyIconActionTone tone;
  final double width;

  @override
  State<AnimatedPropertyIconAction> createState() =>
      _AnimatedPropertyIconActionState();
}

class _AnimatedPropertyIconActionState
    extends State<AnimatedPropertyIconAction> {
  bool _hovered = false;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final enabled = widget.enabled && widget.onPressed != null;
    final background = widget.selected
        ? Color.lerp(colors.editorControlSurfaceRaised, colors.primary, 0.5)!
        : _hovered && enabled
        ? _animatedPropertyHoverSurface(colors)
        : Colors.transparent;
    final enabledColor = switch (widget.tone) {
      AnimatedPropertyIconActionTone.accent => _hovered
          ? colors.primary
          : colors.editorValueText,
      AnimatedPropertyIconActionTone.neutral =>
        _animatedPropertyNeutralForeground(colors),
    };
    final body = MouseRegion(
      cursor: enabled ? SystemMouseCursors.click : MouseCursor.defer,
      onEnter: (_) {
        if (enabled) {
          setState(() => _hovered = true);
        }
      },
      onExit: (_) {
        if (_hovered) {
          setState(() => _hovered = false);
        }
      },
      child: GestureDetector(
        behavior: HitTestBehavior.opaque,
        onTap: enabled ? widget.onPressed : null,
        child: AnimatedContainer(
          duration: const Duration(milliseconds: 80),
          curve: Curves.easeOut,
          width: widget.width,
          height: 16,
          decoration: BoxDecoration(
            color: background,
            borderRadius: BorderRadius.circular(AppDims.radiusSm),
          ),
          child: IconTheme.merge(
            data: IconThemeData(
              color: widget.selected
                  ? colors.foreground
                  : enabled
                  ? enabledColor
                  : _animatedPropertyDisabledForeground(colors),
              size: 11,
            ),
            child: Center(child: widget.child),
          ),
        ),
      ),
    );
    final tooltip = widget.tooltip;
    if (tooltip == null || tooltip.isEmpty) {
      return body;
    }
    return AppTooltip(message: tooltip, child: body);
  }
}

class AnimatedPropertyNumericField extends StatefulWidget {
  const AnimatedPropertyNumericField({super.key, required this.model});

  final AnimatedPropertyNumericFieldModel model;

  @override
  State<AnimatedPropertyNumericField> createState() =>
      _AnimatedPropertyNumericFieldState();
}

class _AnimatedPropertyNumericFieldState
    extends State<AnimatedPropertyNumericField> {
  late final TextEditingController _controller;

  @override
  void initState() {
    super.initState();
    _controller = TextEditingController(text: _format(widget.model.value));
  }

  @override
  void didUpdateWidget(covariant AnimatedPropertyNumericField oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (oldWidget.model.value != widget.model.value &&
        !_controllerTextMatchesModel()) {
      _controller.text = _format(widget.model.value);
    }
  }

  @override
  void dispose() {
    _controller.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final shownMin = widget.model.percentMode && widget.model.minValue != null
        ? widget.model.minValue! * 100
        : widget.model.minValue;
    final shownMax = widget.model.percentMode && widget.model.maxValue != null
        ? widget.model.maxValue! * 100
        : widget.model.maxValue;
    return DragInputField(
      fieldKey: ValueKey(widget.model.id),
      controller: _controller,
      enabled: !widget.model.readOnly,
      min: shownMin,
      max: shownMax,
      step: 1,
      wholeNumbers: false,
      decimalPlaces: widget.model.decimals,
      trimTrailingZeros: false,
      filled: true,
      border: Border.all(color: colors.primary),
      borderRadius: BorderRadius.circular(AppDims.radiusSm),
      padding: const EdgeInsets.fromLTRB(4, 1, 4, 2),
      style: TextStyle(color: colors.foreground, fontSize: 11),
      textAlign: TextAlign.left,
      onChanged: (text) => _commitText(text, reformat: false, preview: true),
      onSubmitted: (text) => _commitText(text, reformat: true, preview: false),
      inlineEditing: true,
    );
  }

  void _commitText(
    String text, {
    required bool reformat,
    required bool preview,
  }) {
    final parsed = double.tryParse(text.trim());
    if (parsed == null) {
      if (reformat) {
        _controller.text = _format(widget.model.value);
      }
      return;
    }
    final normalized = widget.model.percentMode ? parsed / 100 : parsed;
    final clamped = _clamp(normalized);
    if (preview) {
      widget.model.onPreview?.call(clamped);
    } else {
      widget.model.onCommit(clamped);
      if (reformat) {
        _controller.text = _format(clamped);
      }
    }
  }

  double _clamp(double value) {
    if (widget.model.minValue != null && value < widget.model.minValue!) {
      return widget.model.minValue!;
    }
    if (widget.model.maxValue != null && value > widget.model.maxValue!) {
      return widget.model.maxValue!;
    }
    return value;
  }

  String _format(double value) {
    final shown = widget.model.percentMode ? value * 100 : value;
    return shown.toStringAsFixed(widget.model.decimals);
  }

  bool _controllerTextMatchesModel() {
    return _controller.text.trim() == _format(widget.model.value);
  }
}

class _AnimatedPropertyDiamondIcon extends StatelessWidget {
  const _AnimatedPropertyDiamondIcon({this.filled = false});

  final bool filled;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final strokeColor = filled ? colors.editorValueText : colors.foreground;
    return Transform.rotate(
      angle: 0.7853981633974483,
      child: Container(
        width: 7,
        height: 7,
        decoration: BoxDecoration(
          color: filled ? colors.editorValueText : Colors.transparent,
          border: Border.all(color: strokeColor, width: 1),
        ),
      ),
    );
  }
}
