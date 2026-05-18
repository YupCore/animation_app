import 'dart:async';

import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/theme/icons.dart';
import 'package:animation_app/shared/ui/editor_icon_slot.dart';
import 'package:flutter/services.dart';
import 'package:flutter_svg/flutter_svg.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class TrackNamesPanel extends StatelessWidget {
  const TrackNamesPanel({super.key});

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);

    return Container(
      decoration: BoxDecoration(
        color: colors.trackNames,
        border: Border(right: BorderSide(color: colors.border)),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          // Timecode
          Container(
            height: AppDims.timelineTimecodeHeight,
            alignment: Alignment.center,
            child: const Text('00:00:00:00').medium.small.foreground,
          ),
          // Track header icons row
          Container(
            height: AppDims.timelineTrackHeaderHeight,
            color: colors.tracksHeader,
            padding: const EdgeInsets.symmetric(horizontal: AppDims.panelPad),
            child: LayoutBuilder(
              builder: (context, constraints) {
                final compact = constraints.maxWidth < 250;
                return Row(
                  children: [
                    SvgPicture.asset(CustomIcon.eye, width: 20),
                    if (!compact) ...[
                      const SizedBox(width: AppDims.gapXl),
                      SvgPicture.asset(CustomIcon.soundSpeaker, width: 19),
                      const SizedBox(width: AppDims.gapXl),
                      SvgPicture.asset(CustomIcon.lock, width: 11),
                    ],
                    const SizedBox(width: AppDims.gapXl),
                    const Text('#').xSmall.foreground,
                    const SizedBox(width: AppDims.panelPadLg),
                    Expanded(
                      child: const Text(
                        'Layers',
                        overflow: TextOverflow.ellipsis,
                      ).xSmall.singleLine.ellipsis.foreground,
                    ),
                    if (!compact) ...[
                      SizedBox(
                        width: 23,
                        child: SvgPicture.asset(CustomIcon.fx, width: 19),
                      ),
                      const SizedBox(width: AppDims.gapMd),
                      SizedBox(
                        width: AppDims.timelineBlendModeWidth,
                        child: const Text('Mode').xSmall.textCenter.foreground,
                      ),
                    ],
                  ],
                );
              },
            ),
          ),
          const _TrackRowsColumn(),
        ],
      ),
    );
  }
}

class _TrackRowsColumn extends ConsumerWidget {
  const _TrackRowsColumn();

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final layers = ref.watch(
      timelinePanelControllerProvider.select((state) => state.layers),
    );
    if (layers.isEmpty) {
      return const Expanded(
        child: _TimelineCompositionDropTarget(child: _TimelineEmptyLayerArea()),
      );
    }

    return Expanded(
      child: _TimelineCompositionDropTarget(
        child: Padding(
          padding: const EdgeInsets.only(left: 1, right: 1),
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.stretch,
            children: [
              for (var index = 0; index < layers.length; index += 1) ...[
                _TimelineLayerDropTarget(
                  targetIndex: index,
                  child: _TimelineLayerRow(layer: layers[index]),
                ),
                if (index != layers.length - 1)
                  _TimelineLayerDropSlot(targetIndex: index + 1),
              ],
              _TimelineLayerDropSlot(targetIndex: layers.length),
            ],
          ),
        ),
      ),
    );
  }
}

class _TimelineEmptyLayerArea extends ConsumerWidget {
  const _TimelineEmptyLayerArea();

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final engineReady = ref.watch(
      engineServiceProvider.select(
        (state) => state.initialized && state.projectReady,
      ),
    );
    final hasActiveComposition = ref.watch(
      viewportPanelControllerProvider.select(
        (state) => state.activeCompositionId > 0,
      ),
    );
    final canCreate = engineReady && hasActiveComposition;
    return ContextMenu(
      enabled: canCreate,
      items: [
        MenuButton(
          enabled: canCreate,
          onPressed: canCreate
              ? (context) {
                  unawaited(
                    ref
                        .read(timelinePanelControllerProvider.notifier)
                        .createRasterLayerAndEditName(),
                  );
                }
              : null,
          child: const Text('New Layer'),
        ),
      ],
      child: const SizedBox(
        key: ValueKey('timeline-empty-layer-area'),
        width: double.infinity,
      ),
    );
  }
}

class _TimelineCompositionDropTarget extends ConsumerStatefulWidget {
  const _TimelineCompositionDropTarget({required this.child});

  final Widget child;

  @override
  ConsumerState<_TimelineCompositionDropTarget> createState() =>
      _TimelineCompositionDropTargetState();
}

class _TimelineCompositionDropTargetState
    extends ConsumerState<_TimelineCompositionDropTarget> {
  bool _hovered = false;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return DragTarget<EngineCompositionSnapshot>(
      onWillAcceptWithDetails: (details) {
        final canDrop = ref
            .read(timelinePanelControllerProvider.notifier)
            .canCreateCompositionLayerFromMedia(details.data.id);
        if (canDrop && !_hovered) {
          setState(() => _hovered = true);
        }
        return canDrop;
      },
      onLeave: (_) {
        if (_hovered) {
          setState(() => _hovered = false);
        }
      },
      onAcceptWithDetails: (details) {
        if (_hovered) {
          setState(() => _hovered = false);
        }
        unawaited(
          ref
              .read(timelinePanelControllerProvider.notifier)
              .createCompositionLayerFromMedia(details.data.id),
        );
      },
      builder: (context, candidates, rejects) {
        return DecoratedBox(
          decoration: BoxDecoration(
            border: Border.all(
              color: _hovered
                  ? colors.primary.withValues(alpha: 0.8)
                  : const Color(0x00000000),
              width: 2,
            ),
          ),
          child: widget.child,
        );
      },
    );
  }
}

class _TimelineLayerRow extends ConsumerStatefulWidget {
  const _TimelineLayerRow({required this.layer});

  final EngineLayerSnapshot layer;

  @override
  ConsumerState<_TimelineLayerRow> createState() => _TimelineLayerRowState();
}

class _TimelineLayerRowState extends ConsumerState<_TimelineLayerRow> {
  bool _hovered = false;
  bool _editingName = false;
  bool _committingName = false;
  int _lastInlineRenameRequestId = 0;
  late final TextEditingController _nameController;
  late final FocusNode _nameFocusNode;

  @override
  void initState() {
    super.initState();
    _nameController = TextEditingController(text: widget.layer.name);
    _nameFocusNode = FocusNode(
      debugLabel: 'timeline-layer-name-${widget.layer.id}',
    );
  }

  @override
  void didUpdateWidget(covariant _TimelineLayerRow oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (!_editingName && oldWidget.layer.name != widget.layer.name) {
      _nameController.text = widget.layer.name;
    }
  }

  @override
  void dispose() {
    _nameController.dispose();
    _nameFocusNode.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final active = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.activeLayerId == widget.layer.id,
      ),
    );
    final inlineRenameRequest = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => (state.inlineRenameLayerId, state.inlineRenameRequestId),
      ),
    );
    if (inlineRenameRequest.$1 == widget.layer.id &&
        inlineRenameRequest.$2 > 0 &&
        inlineRenameRequest.$2 != _lastInlineRenameRequestId) {
      _lastInlineRenameRequestId = inlineRenameRequest.$2;
      WidgetsBinding.instance.addPostFrameCallback((_) {
        if (!mounted) {
          return;
        }
        _startInlineRename();
        ref
            .read(timelinePanelControllerProvider.notifier)
            .consumeInlineRenameRequest(
              layerId: widget.layer.id,
              requestId: inlineRenameRequest.$2,
            );
      });
    }
    final rowColor = active
        ? Color.lerp(colors.trackItem, colors.primary, 0.28)!
        : _hovered
        ? Color.lerp(colors.trackItem, colors.foreground, 0.06)!
        : colors.trackItem;

    final row = MouseRegion(
      onEnter: (_) => setState(() => _hovered = true),
      onExit: (_) => setState(() => _hovered = false),
      child: Draggable<int>(
        data: widget.layer.id,
        axis: Axis.vertical,
        feedback: _buildDragFeedback(colors),
        childWhenDragging: Opacity(
          opacity: 0.35,
          child: _buildRow(colors, rowColor),
        ),
        child: GestureDetector(
          key: ValueKey('timeline-layer-row-${widget.layer.id}'),
          behavior: HitTestBehavior.opaque,
          onTap: () {
            unawaited(
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .selectLayer(widget.layer),
            );
          },
          child: _buildRow(colors, rowColor),
        ),
      ),
    );

    return ContextMenu(
      items: [
        MenuButton(
          onPressed: (context) => _startInlineRename(),
          child: const Text('Rename'),
        ),
        MenuButton(
          onPressed: (context) {
            unawaited(
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .deleteLayer(widget.layer),
            );
          },
          child: const Text('Delete'),
        ),
      ],
      child: row,
    );
  }

  Widget _buildRow(ColorScheme colors, Color rowColor) {
    return Container(
      height: AppDims.timelineTrackRowHeight,
      color: rowColor,
      padding: const EdgeInsets.symmetric(horizontal: AppDims.panelPad),
      child: LayoutBuilder(
        builder: (context, constraints) {
          final compact = constraints.maxWidth < 250;
          return Row(
            children: [
              _TimelineIconButton(
                key: ValueKey('timeline-layer-visibility-${widget.layer.id}'),
                width: 21,
                enabled: true,
                onTap: () {
                  unawaited(
                    ref
                        .read(timelinePanelControllerProvider.notifier)
                        .toggleLayerVisibility(widget.layer),
                  );
                },
                child: SvgPicture.asset(
                  widget.layer.visible
                      ? CustomIcon.eye
                      : CustomIcon.eyeHalfObscured,
                  width: 15,
                ),
              ),
              if (!compact) ...[
                const SizedBox(width: AppDims.gapLg),
                _TimelineIconButton(
                  width: 23,
                  child: SvgPicture.asset(CustomIcon.soundSpeaker, width: 17),
                ),
                const SizedBox(width: AppDims.gapMd),
                _TimelineIconButton(
                  width: 15,
                  child: SvgPicture.asset(CustomIcon.lock, width: 14),
                ),
              ],
              const SizedBox(width: AppDims.gapXl),
              SizedBox(
                width: 10,
                child: (Text(
                  '${widget.layer.order + 1}',
                  textAlign: TextAlign.center,
                ).xSmall.foreground),
              ),
              const SizedBox(width: 14),
              Expanded(child: _buildNameCell()),
              _TimelineIconButton(
                key: ValueKey('timeline-layer-delete-${widget.layer.id}'),
                width: 20,
                enabled: true,
                onTap: () {
                  unawaited(
                    ref
                        .read(timelinePanelControllerProvider.notifier)
                        .deleteLayer(widget.layer),
                  );
                },
                child: Icon(
                  Icons.delete_outline,
                  size: 13,
                  color: colors.mutedForeground,
                ),
              ),
              if (!compact) ...[
                const SizedBox(width: AppDims.gapSm),
                _TimelineIconButton(
                  key: ValueKey('timeline-layer-fx-${widget.layer.id}'),
                  width: 23,
                  child: SvgPicture.asset(
                    CustomIcon.fx,
                    width: 14,
                    colorFilter: ColorFilter.mode(
                      colors.mutedForeground.withValues(alpha: 0.5),
                      BlendMode.srcIn,
                    ),
                  ),
                ),
                const SizedBox(width: AppDims.gapMd),
                SizedBox(
                  width: AppDims.timelineBlendModeWidth,
                  child: Text(
                    _layerKindLabel(widget.layer.kind),
                    overflow: TextOverflow.ellipsis,
                  ).xSmall.singleLine.ellipsis.muted,
                ),
              ],
            ],
          );
        },
      ),
    );
  }

  Widget _buildDragFeedback(ColorScheme colors) {
    return SizedBox(
      width: AppDims.timelineTrackNamesWidth - 2,
      height: AppDims.timelineTrackRowHeight,
      child: DecoratedBox(
        decoration: BoxDecoration(
          color: Color.lerp(colors.trackItem, colors.primary, 0.35)!,
          border: Border.all(color: colors.primary.withValues(alpha: 0.65)),
        ),
        child: Padding(
          padding: const EdgeInsets.symmetric(horizontal: AppDims.panelPad),
          child: Align(
            alignment: Alignment.centerLeft,
            child: Text(
              widget.layer.name,
              overflow: TextOverflow.ellipsis,
            ).xSmall.singleLine.ellipsis.foreground,
          ),
        ),
      ),
    );
  }

  Widget _buildNameCell() {
    if (!_editingName) {
      return Text(
        widget.layer.name,
        overflow: TextOverflow.ellipsis,
      ).xSmall.singleLine.ellipsis.foreground;
    }

    return Focus(
      focusNode: _nameFocusNode,
      onFocusChange: (focused) {
        if (!focused) {
          unawaited(_commitInlineRename());
        }
      },
      onKeyEvent: (_, event) {
        if (event is KeyDownEvent &&
            event.logicalKey == LogicalKeyboardKey.escape) {
          _cancelInlineRename();
          return KeyEventResult.handled;
        }
        return KeyEventResult.ignored;
      },
      child: SizedBox(
        key: ValueKey('timeline-layer-name-input-${widget.layer.id}'),
        height: AppDims.timelineTrackRowHeight - 12,
        child: TextField(
          controller: _nameController,
          onSubmitted: (_) => unawaited(_commitInlineRename()),
        ),
      ),
    );
  }

  void _startInlineRename() {
    if (!_editingName) {
      setState(() => _editingName = true);
    }
    _nameController.value = TextEditingValue(
      text: widget.layer.name,
      selection: TextSelection(
        baseOffset: 0,
        extentOffset: widget.layer.name.length,
      ),
    );
    WidgetsBinding.instance.addPostFrameCallback((_) {
      if (!mounted) {
        return;
      }
      _nameFocusNode.requestFocus();
    });
  }

  Future<void> _commitInlineRename() async {
    if (!_editingName || _committingName) {
      return;
    }
    _committingName = true;
    final trimmed = _nameController.text.trim();
    final oldName = widget.layer.name;
    if (trimmed.isNotEmpty && trimmed != oldName) {
      await ref
          .read(timelinePanelControllerProvider.notifier)
          .renameLayer(
            compositionId: widget.layer.compositionId,
            layerId: widget.layer.id,
            name: trimmed,
          );
    } else {
      _nameController.text = oldName;
    }
    if (mounted) {
      setState(() => _editingName = false);
    }
    _committingName = false;
  }

  void _cancelInlineRename() {
    if (!_editingName) {
      return;
    }
    _nameController.text = widget.layer.name;
    _nameFocusNode.unfocus();
    setState(() => _editingName = false);
  }
}

class _TimelineLayerDropSlot extends ConsumerStatefulWidget {
  const _TimelineLayerDropSlot({required this.targetIndex});

  final int targetIndex;

  @override
  ConsumerState<_TimelineLayerDropSlot> createState() =>
      _TimelineLayerDropSlotState();
}

class _TimelineLayerDropSlotState
    extends ConsumerState<_TimelineLayerDropSlot> {
  bool _hovered = false;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return DragTarget<int>(
      onWillAcceptWithDetails: (details) {
        final canDrop = _canDropLayerAtIndex(
          details.data,
          widget.targetIndex,
          ref.read(timelinePanelControllerProvider).layers,
        );
        if (canDrop && !_hovered) {
          setState(() => _hovered = true);
        }
        return canDrop;
      },
      onLeave: (_) {
        if (_hovered) {
          setState(() => _hovered = false);
        }
      },
      onAcceptWithDetails: (details) {
        if (_hovered) {
          setState(() => _hovered = false);
        }
        unawaited(
          ref
              .read(timelinePanelControllerProvider.notifier)
              .moveLayerToIndex(
                layerId: details.data,
                targetIndex: widget.targetIndex,
              ),
        );
      },
      builder: (context, candidates, rejects) {
        return SizedBox(
          key: ValueKey('timeline-layer-drop-slot-${widget.targetIndex}'),
          height: 4,
          child: ColoredBox(
            color: _hovered
                ? colors.primary.withValues(alpha: 0.75)
                : const Color(0x00000000),
          ),
        );
      },
    );
  }
}

class _TimelineLayerDropTarget extends ConsumerStatefulWidget {
  const _TimelineLayerDropTarget({
    required this.targetIndex,
    required this.child,
  });

  final int targetIndex;
  final Widget child;

  @override
  ConsumerState<_TimelineLayerDropTarget> createState() =>
      _TimelineLayerDropTargetState();
}

class _TimelineLayerDropTargetState
    extends ConsumerState<_TimelineLayerDropTarget> {
  bool _hovered = false;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return DragTarget<int>(
      onWillAcceptWithDetails: (details) {
        final canDrop = _canDropLayerAtIndex(
          details.data,
          widget.targetIndex,
          ref.read(timelinePanelControllerProvider).layers,
        );
        if (canDrop && !_hovered) {
          setState(() => _hovered = true);
        }
        return canDrop;
      },
      onLeave: (_) {
        if (_hovered) {
          setState(() => _hovered = false);
        }
      },
      onAcceptWithDetails: (details) {
        if (_hovered) {
          setState(() => _hovered = false);
        }
        unawaited(
          ref
              .read(timelinePanelControllerProvider.notifier)
              .moveLayerToIndex(
                layerId: details.data,
                targetIndex: widget.targetIndex,
              ),
        );
      },
      builder: (context, candidates, rejects) {
        if (!_hovered) {
          return widget.child;
        }
        return DecoratedBox(
          decoration: BoxDecoration(
            border: Border(top: BorderSide(color: colors.primary, width: 2)),
          ),
          child: widget.child,
        );
      },
    );
  }
}

class _TimelineIconButton extends StatelessWidget {
  const _TimelineIconButton({
    required this.width,
    required this.child,
    this.enabled = false,
    this.onTap,
    super.key,
  });

  final double width;
  final Widget child;
  final bool enabled;
  final VoidCallback? onTap;

  @override
  Widget build(BuildContext context) {
    return GestureDetector(
      behavior: HitTestBehavior.opaque,
      onTap: enabled ? onTap : () {},
      child: EditorIconSlot(
        width: width,
        child: enabled ? child : Opacity(opacity: 0.55, child: child),
      ),
    );
  }
}

bool _canDropLayerAtIndex(
  int layerId,
  int targetIndex,
  List<EngineLayerSnapshot> layers,
) {
  final oldIndex = layers.indexWhere((layer) => layer.id == layerId);
  if (oldIndex < 0 || layers.length < 2) {
    return false;
  }
  final boundedTargetIndex = targetIndex.clamp(0, layers.length);
  return boundedTargetIndex != oldIndex && boundedTargetIndex != oldIndex + 1;
}

String _layerKindLabel(EngineLayerKind kind) {
  return switch (kind) {
    EngineLayerKind.raster => 'Normal',
    EngineLayerKind.composition => 'Comp',
  };
}
