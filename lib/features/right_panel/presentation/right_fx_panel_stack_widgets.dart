part of 'right_fx_panel.dart';

class _FxHeader extends StatelessWidget {
  const _FxHeader({required this.layer});

  final EngineLayerSnapshot? layer;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Container(
      height: AppDims.editorTabBarHeight,
      padding: const EdgeInsets.symmetric(horizontal: AppDims.panelPadLg),
      decoration: BoxDecoration(
        color: colors.tracksHeader,
        border: Border(bottom: BorderSide(color: colors.border)),
      ),
      child: Row(
        children: [
          Text(
            'fx',
            style: TextStyle(
              color: colors.mutedForeground,
              fontSize: 11,
              fontFeatures: const [FontFeature.tabularFigures()],
            ),
          ),
          const SizedBox(width: AppDims.gapMd),
          Text(
            layer == null ? 'Effects' : 'Effects — ${layer!.name}',
          ).small.semiBold(),
        ],
      ),
    );
  }
}

class _EffectCard extends StatefulWidget {
  const _EffectCard({
    required this.layer,
    required this.effect,
    required this.package,
    required this.readOnly,
    required this.reorderEnabled,
    required this.dragging,
    required this.onDragStarted,
    required this.onDragEnded,
    required this.onChanged,
    required this.onPreviewChanged,
    required this.onEnabledChanged,
    required this.onRemove,
  });

  final EngineLayerSnapshot layer;
  final EngineLayerEffectSnapshot effect;
  final EngineEffectPackageInfo? package;
  final bool readOnly;
  final bool reorderEnabled;
  final bool dragging;
  final VoidCallback onDragStarted;
  final VoidCallback onDragEnded;
  final ValueChanged<Map<String, Object?>> onChanged;
  final ValueChanged<Map<String, Object?>> onPreviewChanged;
  final ValueChanged<bool> onEnabledChanged;
  final VoidCallback onRemove;

  @override
  State<_EffectCard> createState() => _EffectCardState();
}

class _EffectCardState extends State<_EffectCard> {
  late bool _expanded;
  bool _handleHovered = false;

  @override
  void initState() {
    super.initState();
    _expanded = true;
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final package = widget.package;
    final defaultParameters = package?.defaultParameterMap();
    final canResetAll =
        defaultParameters != null &&
        !_parameterMapsEqual(widget.effect.parameters, defaultParameters);
    return Container(
      decoration: BoxDecoration(
        color: widget.dragging
            ? colors.editorControlSurfaceRaised
            : colors.editorControlSurface,
        border: Border.all(
          color: widget.dragging
              ? colors.primary
              : colors.editorControlBorderStrong,
        ),
        borderRadius: BorderRadius.circular(8),
        boxShadow: [
          BoxShadow(
            color: colors.foreground.withValues(
              alpha: widget.dragging ? 0.12 : 0.06,
            ),
            blurRadius: widget.dragging ? 12 : 8,
            offset: const Offset(0, 1),
          ),
        ],
      ),
      child: ClipRRect(
        borderRadius: BorderRadius.circular(8),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            Container(
              padding: const EdgeInsets.symmetric(
                horizontal: AppDims.gapLg,
                vertical: AppDims.gapLg,
              ),
              color: colors.editorControlSurfaceRaised,
              child: Row(
                children: [
                  MouseRegion(
                    cursor: widget.reorderEnabled
                        ? (widget.dragging
                              ? m.SystemMouseCursors.grabbing
                              : m.SystemMouseCursors.grab)
                        : m.SystemMouseCursors.basic,
                    onEnter: (_) => setState(() => _handleHovered = true),
                    onExit: (_) => setState(() => _handleHovered = false),
                    child: Draggable<int>(
                      data: widget.effect.effectInstanceId,
                      maxSimultaneousDrags: widget.reorderEnabled ? 1 : 0,
                      onDragStarted: widget.onDragStarted,
                      onDragEnd: (_) => widget.onDragEnded(),
                      onDraggableCanceled: (_, _) => widget.onDragEnded(),
                      feedback: _EffectHandle(
                        active: true,
                        foreground: colors.foreground,
                      ),
                      childWhenDragging: _EffectHandle(
                        active: true,
                        foreground: colors.mutedForeground.withValues(
                          alpha: 0.72,
                        ),
                      ),
                      child: _EffectHandle(
                        active:
                            widget.dragging ||
                            (_handleHovered && widget.reorderEnabled),
                        foreground: colors.mutedForeground,
                      ),
                    ),
                  ),
                  const SizedBox(width: AppDims.gapSm),
                  GestureDetector(
                    behavior: HitTestBehavior.opaque,
                    onTap: () => setState(() => _expanded = !_expanded),
                    child: Row(
                      children: [
                        Icon(
                          _expanded
                              ? LucideIcons.chevronDown
                              : LucideIcons.chevronRight,
                          size: 12,
                          color: colors.mutedForeground,
                        ),
                        const SizedBox(width: AppDims.gapSm),
                      ],
                    ),
                  ),
                  Expanded(
                    child: GestureDetector(
                      behavior: HitTestBehavior.opaque,
                      onTap: () => setState(() => _expanded = !_expanded),
                      child: Text(
                        package?.name ?? widget.effect.effectId,
                      ).small.semiBold(),
                    ),
                  ),
                  if (package != null) ...[
                    AnimatedPropertyTextAction(
                      label: 'Reset',
                      enabled: !widget.readOnly && canResetAll,
                      onPressed: () => widget.onChanged(defaultParameters!),
                    ),
                    const SizedBox(width: AppDims.gapMd),
                  ],
                  if (package != null) ...[
                    _EffectCategoryTag(label: _effectTagLabel(package)),
                    const SizedBox(width: AppDims.gapLg),
                  ],
                  EditorSwitch(
                    value: widget.effect.enabled,
                    enabled: !widget.readOnly,
                    onChanged: widget.onEnabledChanged,
                  ),
                  const SizedBox(width: AppDims.gapMd),
                  IconButton.ghost(
                    enabled: !widget.readOnly,
                    onPressed: widget.onRemove,
                    icon: const Icon(m.Icons.close, size: 14),
                  ),
                ],
              ),
            ),
            if (_expanded)
              Container(
                padding: const EdgeInsets.all(AppDims.gapLg),
                decoration: BoxDecoration(
                  color: colors.background,
                  border: Border(top: BorderSide(color: colors.border)),
                ),
                child: package == null
                    ? const Text('Package manifest is missing.').small.muted
                    : Column(
                        crossAxisAlignment: CrossAxisAlignment.stretch,
                        children: [
                          for (
                            var index = 0;
                            index < package.parameterGroups.length;
                            index += 1
                          ) ...[
                            _EffectParameterGroup(
                              layer: widget.layer,
                              effect: widget.effect,
                              package: package,
                              group: package.parameterGroups[index],
                              effectParameters: widget.effect.parameters,
                              readOnly: widget.readOnly,
                              onChanged: widget.onChanged,
                              onPreviewChanged: widget.onPreviewChanged,
                            ),
                            if (index != package.parameterGroups.length - 1)
                              const SizedBox(height: AppDims.gapMd),
                          ],
                        ],
                      ),
              ),
          ],
        ),
      ),
    );
  }
}

class _EffectHandle extends StatelessWidget {
  const _EffectHandle({required this.active, required this.foreground});

  final bool active;
  final m.Color foreground;

  @override
  Widget build(BuildContext context) {
    return AnimatedContainer(
      duration: const Duration(milliseconds: 120),
      curve: Curves.easeOut,
      padding: const EdgeInsets.symmetric(horizontal: 4, vertical: 3),
      decoration: BoxDecoration(
        color: active
            ? foreground.withValues(alpha: 0.12)
            : m.Colors.transparent,
        borderRadius: BorderRadius.circular(4),
      ),
      child: Text(
        '⠿',
        style: TextStyle(
          color: active ? foreground : foreground.withValues(alpha: 0.88),
          fontSize: 11,
          height: 1,
        ),
      ),
    );
  }
}

class _EffectDropZone extends StatelessWidget {
  const _EffectDropZone({
    required this.active,
    required this.visible,
    required this.onHover,
    required this.onLeave,
    required this.onAccept,
  });

  final bool active;
  final bool visible;
  final VoidCallback? onHover;
  final VoidCallback? onLeave;
  final ValueChanged<int>? onAccept;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return DragTarget<int>(
      onWillAcceptWithDetails: (details) {
        onHover?.call();
        return onAccept != null;
      },
      onMove: (_) => onHover?.call(),
      onLeave: (_) => onLeave?.call(),
      onAcceptWithDetails: (details) => onAccept?.call(details.data),
      builder: (context, candidateData, rejectedData) {
        final highlighted = active || candidateData.isNotEmpty;
        return AnimatedContainer(
          duration: const Duration(milliseconds: 120),
          curve: Curves.easeOut,
          height: visible ? (highlighted ? 16 : 8) : AppDims.gapMd,
          alignment: Alignment.center,
          child: AnimatedContainer(
            duration: const Duration(milliseconds: 120),
            curve: Curves.easeOut,
            height: highlighted ? 3 : 1,
            decoration: BoxDecoration(
              color: highlighted
                  ? colors.primary
                  : colors.primary.withValues(alpha: visible ? 0.24 : 0),
              borderRadius: BorderRadius.circular(999),
            ),
          ),
        );
      },
    );
  }
}

class _EffectCategoryTag extends StatelessWidget {
  const _EffectCategoryTag({required this.label});

  final String label;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Container(
      padding: const EdgeInsets.symmetric(horizontal: 6, vertical: 2),
      decoration: BoxDecoration(
        color: colors.editorControlSurface,
        borderRadius: BorderRadius.circular(4),
      ),
      child: Text(
        label,
        style: TextStyle(
          color: colors.mutedForeground,
          fontSize: 10,
          fontFeatures: const [FontFeature.tabularFigures()],
        ),
      ),
    );
  }
}

String _effectTagLabel(EngineEffectPackageInfo package) {
  final category = package.category?.trim();
  if (category != null && category.isNotEmpty) {
    return category.toLowerCase();
  }
  if (package.tags.isNotEmpty) {
    return package.tags.first.toLowerCase();
  }
  return package.id;
}
