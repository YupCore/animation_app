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
import 'package:flutter/gestures.dart';
import 'package:flutter/services.dart';
import 'package:flutter_svg/flutter_svg.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

const double _timelineLayerNameInputMinWidth = 72;
const double _timelineLayerNameInputHeight = AppDims.timelineTrackRowHeight - 2;
const double _timelineColumnMaxWidth = 220;
const double _timelineVisibilityColumnMinWidth = 22;
const double _timelineOrderColumnMinWidth = 24;
const double _timelineNameColumnMinWidth = 72;
const double _timelineModeColumnMinWidth = 36;
const Color _timelineReorderAccent = Color(0xFF2F8CFF);

class _TimelineLayerColumnWidths {
  const _TimelineLayerColumnWidths({
    required this.visibility,
    required this.sound,
    required this.lock,
    required this.order,
    required this.name,
    required this.delete,
    required this.fx,
    required this.mode,
  });

  final double visibility;
  final double sound;
  final double lock;
  final double order;
  final double name;
  final double delete;
  final double fx;
  final double mode;

  double get total =>
      visibility + sound + lock + order + name + delete + fx + mode;
}

class TrackNamesPanel extends StatelessWidget {
  const TrackNamesPanel({this.verticalScrollController, super.key});

  final ScrollController? verticalScrollController;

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
          const SizedBox(height: AppDims.timelineCommandBarHeight),
          const _TimelineTimecode(),
          Expanded(
            child: _TimelineLayerTable(
              verticalScrollController: verticalScrollController,
            ),
          ),
        ],
      ),
    );
  }
}

class _TimelineTimecode extends ConsumerWidget {
  const _TimelineTimecode();

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final frame = ref.watch(
      timelinePanelControllerProvider.select((state) => state.activeFrame),
    );
    final fps = ref.watch(
      timelinePanelControllerProvider.select((state) {
        final denominator = state.fpsDenominator == 0
            ? 1
            : state.fpsDenominator;
        return (state.fpsNumerator / denominator).round().clamp(1, 999);
      }),
    );
    final seconds = frame ~/ fps;
    final frames = frame % fps;
    final label =
        '00:${(seconds ~/ 60).toString().padLeft(2, '0')}:'
        '${(seconds % 60).toString().padLeft(2, '0')}:'
        '${frames.toString().padLeft(2, '0')}';
    return Container(
      height: AppDims.timelineTimecodeHeight,
      alignment: Alignment.center,
      child: Text(label).medium.small.foreground,
    );
  }
}

class _TimelineLayerTable extends ConsumerStatefulWidget {
  const _TimelineLayerTable({required this.verticalScrollController});

  final ScrollController? verticalScrollController;

  @override
  ConsumerState<_TimelineLayerTable> createState() =>
      _TimelineLayerTableState();
}

class _TimelineLayerTableState extends ConsumerState<_TimelineLayerTable> {
  double _visibilityWidth = 24;
  final double _soundWidth = 24;
  final double _lockWidth = 20;
  double _orderWidth = 28;
  double _nameWidth = 92;
  final double _deleteWidth = 22;
  final double _fxWidth = 24;
  double _modeWidth = 48;

  @override
  Widget build(BuildContext context) {
    final layers = ref.watch(
      timelinePanelControllerProvider.select((state) => state.layers),
    );
    final visualLayers = _visualLayerStack(layers);
    return LayoutBuilder(
      builder: (context, constraints) {
        final baseWidths = _TimelineLayerColumnWidths(
          visibility: _visibilityWidth,
          sound: _soundWidth,
          lock: _lockWidth,
          order: _orderWidth,
          name: _nameWidth,
          delete: _deleteWidth,
          fx: _fxWidth,
          mode: _modeWidth,
        );
        final tableWidth = baseWidths.total < constraints.maxWidth
            ? constraints.maxWidth
            : baseWidths.total;
        final widths = _TimelineLayerColumnWidths(
          visibility: baseWidths.visibility,
          sound: baseWidths.sound,
          lock: baseWidths.lock,
          order: baseWidths.order,
          name: baseWidths.name + tableWidth - baseWidths.total,
          delete: baseWidths.delete,
          fx: baseWidths.fx,
          mode: baseWidths.mode,
        );

        return SingleChildScrollView(
          scrollDirection: Axis.horizontal,
          child: SizedBox(
            width: tableWidth,
            height: constraints.maxHeight,
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.stretch,
              children: [
                _TimelineLayerHeaderRow(
                  widths: widths,
                  onResizeVisibility: (delta) {
                    setState(() {
                      _visibilityWidth = (_visibilityWidth + delta).clamp(
                        _timelineVisibilityColumnMinWidth,
                        _timelineColumnMaxWidth,
                      );
                    });
                  },
                  onResizeOrder: (delta) {
                    setState(() {
                      _orderWidth = (_orderWidth + delta).clamp(
                        _timelineOrderColumnMinWidth,
                        _timelineColumnMaxWidth,
                      );
                    });
                  },
                  onResizeName: (delta) {
                    setState(() {
                      _nameWidth = (_nameWidth + delta).clamp(
                        _timelineNameColumnMinWidth,
                        _timelineColumnMaxWidth,
                      );
                    });
                  },
                  onResizeMode: (delta) {
                    setState(() {
                      _modeWidth = (_modeWidth + delta).clamp(
                        _timelineModeColumnMinWidth,
                        _timelineColumnMaxWidth,
                      );
                    });
                  },
                ),
                Expanded(
                  child: LayoutBuilder(
                    builder: (context, bodyConstraints) {
                      return SingleChildScrollView(
                        key: const ValueKey('timeline-layer-name-v-scroll'),
                        controller: widget.verticalScrollController,
                        child: ConstrainedBox(
                          constraints: BoxConstraints(
                            minHeight: bodyConstraints.maxHeight,
                          ),
                          child: layers.isEmpty
                              ? const _TimelineCompositionDropTarget(
                                  child: SizedBox(
                                    height: 1,
                                    child: _TimelineEmptyLayerArea(),
                                  ),
                                )
                              : _TimelineCompositionDropTarget(
                                  child: Column(
                                    crossAxisAlignment:
                                        CrossAxisAlignment.stretch,
                                    children: [
                                      for (
                                        var index = 0;
                                        index < visualLayers.length;
                                        index += 1
                                      ) ...[
                                        _TimelineLayerDropTarget(
                                          key: ValueKey(
                                            'timeline-layer-drop-target-${visualLayers[index].compositionId}-${visualLayers[index].id}',
                                          ),
                                          visualIndex: index,
                                          targetIndexBefore:
                                              _nativeInsertionIndexForVisualDrop(
                                                index,
                                                layers.length,
                                              ),
                                          targetIndexAfter:
                                              _nativeInsertionIndexForVisualDrop(
                                                index,
                                                layers.length,
                                              ) -
                                              1,
                                          child: _TimelineLayerTableRow(
                                            key: ValueKey(
                                              'timeline-layer-table-row-${visualLayers[index].compositionId}-${visualLayers[index].id}',
                                            ),
                                            layer: visualLayers[index],
                                            displayOrder: index + 1,
                                            widths: widths,
                                            tableWidth: tableWidth,
                                          ),
                                        ),
                                        if (index != visualLayers.length - 1)
                                          _TimelineLayerDropSlot(
                                            targetIndex:
                                                _nativeInsertionIndexForVisualDrop(
                                                  index + 1,
                                                  layers.length,
                                                ),
                                          ),
                                      ],
                                      _TimelineLayerDropSlot(
                                        targetIndex:
                                            _nativeInsertionIndexForVisualDrop(
                                              visualLayers.length,
                                              layers.length,
                                            ),
                                      ),
                                      _TimelineLayerTailDropTarget(
                                        targetIndex:
                                            _nativeInsertionIndexForVisualDrop(
                                              visualLayers.length,
                                              layers.length,
                                            ),
                                        child: SizedBox(
                                          height: bodyConstraints.maxHeight,
                                          child:
                                              const _TimelineEmptyLayerArea(),
                                        ),
                                      ),
                                    ],
                                  ),
                                ),
                        ),
                      );
                    },
                  ),
                ),
              ],
            ),
          ),
        );
      },
    );
  }
}

class _TimelineLayerHeaderRow extends StatelessWidget {
  const _TimelineLayerHeaderRow({
    required this.widths,
    required this.onResizeVisibility,
    required this.onResizeOrder,
    required this.onResizeName,
    required this.onResizeMode,
  });

  final _TimelineLayerColumnWidths widths;
  final ValueChanged<double> onResizeVisibility;
  final ValueChanged<double> onResizeOrder;
  final ValueChanged<double> onResizeName;
  final ValueChanged<double> onResizeMode;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Container(
      height: AppDims.timelineTrackHeaderHeight,
      color: colors.tracksHeader,
      child: Row(
        children: [
          _resizableCell(
            key: const ValueKey('timeline-layer-header-cell-visibility'),
            width: widths.visibility,
            handleKey: const ValueKey('timeline-layer-resize-visibility'),
            onResize: onResizeVisibility,
            child: SvgPicture.asset(CustomIcon.eye, width: 16),
          ),
          SizedBox(
            key: const ValueKey('timeline-layer-header-cell-sound'),
            width: widths.sound,
            child: Center(
              child: SvgPicture.asset(CustomIcon.soundSpeaker, width: 16),
            ),
          ),
          SizedBox(
            key: const ValueKey('timeline-layer-header-cell-lock'),
            width: widths.lock,
            child: Center(child: SvgPicture.asset(CustomIcon.lock, width: 11)),
          ),
          _resizableCell(
            key: const ValueKey('timeline-layer-header-cell-order'),
            width: widths.order,
            handleKey: const ValueKey('timeline-layer-resize-order'),
            onResize: onResizeOrder,
            child: const Text('#').xSmall.foreground,
          ),
          _resizableCell(
            key: const ValueKey('timeline-layer-header-cell-name'),
            width: widths.name,
            handleKey: const ValueKey('timeline-layer-resize-name'),
            onResize: onResizeName,
            alignment: Alignment.centerLeft,
            child: Padding(
              padding: const EdgeInsets.only(left: 4, right: 6),
              child: const Text(
                'Layers',
                overflow: TextOverflow.ellipsis,
              ).xSmall.singleLine.ellipsis.foreground,
            ),
          ),
          SizedBox(
            key: const ValueKey('timeline-layer-header-cell-delete'),
            width: widths.delete,
          ),
          SizedBox(
            key: const ValueKey('timeline-layer-header-cell-fx'),
            width: widths.fx,
            child: Center(child: SvgPicture.asset(CustomIcon.fx, width: 16)),
          ),
          _resizableCell(
            key: const ValueKey('timeline-layer-header-cell-mode'),
            width: widths.mode,
            handleKey: const ValueKey('timeline-layer-resize-mode'),
            onResize: onResizeMode,
            child: const Text('Mode').xSmall.textCenter.foreground,
          ),
        ],
      ),
    );
  }

  Widget _resizableCell({
    required Key key,
    required double width,
    required Key handleKey,
    required ValueChanged<double> onResize,
    required Widget child,
    Alignment alignment = Alignment.center,
  }) {
    return SizedBox(
      key: key,
      width: width,
      child: Stack(
        children: [
          Positioned.fill(
            child: Align(alignment: alignment, child: child),
          ),
          Positioned(
            top: 0,
            right: 0,
            bottom: 0,
            child: _TimelineColumnResizeHandle(
              key: handleKey,
              onDragDelta: onResize,
            ),
          ),
        ],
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
      items: [_newLayerMenuButton(ref, enabled: canCreate)],
      child: const SizedBox(
        key: ValueKey('timeline-empty-layer-area'),
        width: double.infinity,
      ),
    );
  }
}

MenuButton _newLayerMenuButton(WidgetRef ref, {required bool enabled}) {
  return MenuButton(
    enabled: enabled,
    onPressed: enabled
        ? (context) {
            unawaited(
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .createRasterLayerAndEditName(),
            );
          }
        : null,
    child: const Text('New Layer'),
  );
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

class _TimelineLayerTableRow extends ConsumerStatefulWidget {
  const _TimelineLayerTableRow({
    required this.layer,
    required this.displayOrder,
    required this.widths,
    required this.tableWidth,
    super.key,
  });

  final EngineLayerSnapshot layer;
  final int displayOrder;
  final _TimelineLayerColumnWidths widths;
  final double tableWidth;

  @override
  ConsumerState<_TimelineLayerTableRow> createState() =>
      _TimelineLayerTableRowState();
}

class _TimelineLayerTableRowState
    extends ConsumerState<_TimelineLayerTableRow> {
  bool _hovered = false;
  bool _editingName = false;
  bool _committingName = false;
  int _lastInlineRenameRequestId = 0;
  DateTime? _lastNamePointerDownAt;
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
  void didUpdateWidget(covariant _TimelineLayerTableRow oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (oldWidget.layer.id != widget.layer.id ||
        oldWidget.layer.compositionId != widget.layer.compositionId) {
      _editingName = false;
      _committingName = false;
      _lastInlineRenameRequestId = 0;
      _lastNamePointerDownAt = null;
      _nameController.text = widget.layer.name;
      _nameFocusNode.unfocus();
      return;
    }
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
    final timelineController = ref.read(
      timelinePanelControllerProvider.notifier,
    );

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
            unawaited(timelineController.selectLayer(widget.layer));
          },
          child: _buildRow(colors, rowColor),
        ),
      ),
    );

    return ContextMenu(
      items: [
        _newLayerMenuButton(ref, enabled: true),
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
    final widths = widget.widths;
    return Container(
      width: widget.tableWidth,
      height: AppDims.timelineTrackRowHeight,
      color: rowColor,
      child: Row(
        children: [
          SizedBox(
            key: ValueKey('timeline-layer-cell-visibility-${widget.layer.id}'),
            width: widths.visibility,
            child: _TimelineIconButton(
              key: ValueKey('timeline-layer-visibility-${widget.layer.id}'),
              width: widths.visibility,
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
          ),
          SizedBox(
            key: ValueKey('timeline-layer-cell-sound-${widget.layer.id}'),
            width: widths.sound,
            child: _TimelineIconButton(
              width: widths.sound,
              child: SvgPicture.asset(CustomIcon.soundSpeaker, width: 16),
            ),
          ),
          SizedBox(
            key: ValueKey('timeline-layer-cell-lock-${widget.layer.id}'),
            width: widths.lock,
            child: _TimelineIconButton(
              width: widths.lock,
              child: SvgPicture.asset(CustomIcon.lock, width: 13),
            ),
          ),
          SizedBox(
            key: ValueKey('timeline-layer-cell-order-${widget.layer.id}'),
            width: widths.order,
            child: Text(
              '${widget.displayOrder}',
              textAlign: TextAlign.center,
            ).xSmall.foreground,
          ),
          SizedBox(
            key: ValueKey('timeline-layer-cell-name-${widget.layer.id}'),
            width: widths.name,
            child: _buildNameCell(),
          ),
          SizedBox(
            key: ValueKey('timeline-layer-cell-delete-${widget.layer.id}'),
            width: widths.delete,
            child: _TimelineIconButton(
              key: ValueKey('timeline-layer-delete-${widget.layer.id}'),
              width: widths.delete,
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
          ),
          SizedBox(
            key: ValueKey('timeline-layer-cell-fx-${widget.layer.id}'),
            width: widths.fx,
            child: _TimelineIconButton(
              key: ValueKey('timeline-layer-fx-${widget.layer.id}'),
              width: widths.fx,
              child: SvgPicture.asset(
                CustomIcon.fx,
                width: 14,
                colorFilter: ColorFilter.mode(
                  colors.mutedForeground.withValues(alpha: 0.5),
                  BlendMode.srcIn,
                ),
              ),
            ),
          ),
          SizedBox(
            key: ValueKey('timeline-layer-cell-mode-${widget.layer.id}'),
            width: widths.mode,
            child: Text(
              _layerKindLabel(widget.layer.kind),
              overflow: TextOverflow.ellipsis,
              textAlign: TextAlign.center,
            ).xSmall.singleLine.ellipsis.muted,
          ),
        ],
      ),
    );
  }

  Widget _buildDragFeedback(ColorScheme colors) {
    return Opacity(
      opacity: 0.92,
      child: SizedBox(
        key: ValueKey('timeline-layer-drag-feedback-${widget.layer.id}'),
        width: widget.tableWidth,
        height: AppDims.timelineTrackRowHeight,
        child: DecoratedBox(
          decoration: BoxDecoration(
            color: colors.trackItem.withValues(alpha: 0.68),
            border: Border.all(color: _timelineReorderAccent, width: 1.5),
            boxShadow: [
              BoxShadow(
                color: _timelineReorderAccent.withValues(alpha: 0.28),
                blurRadius: 8,
                spreadRadius: 0.5,
              ),
            ],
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
      ),
    );
  }

  Widget _buildNameCell() {
    if (!_editingName) {
      return Listener(
        behavior: HitTestBehavior.opaque,
        onPointerDown: (_) {
          final now = DateTime.now();
          final lastPointerDownAt = _lastNamePointerDownAt;
          _lastNamePointerDownAt = now;
          if (lastPointerDownAt != null &&
              now.difference(lastPointerDownAt) <= kDoubleTapTimeout) {
            _lastNamePointerDownAt = null;
            _startInlineRename();
          }
        },
        child: Align(
          alignment: Alignment.centerLeft,
          child: Text(
            widget.layer.name,
            overflow: TextOverflow.ellipsis,
          ).xSmall.singleLine.ellipsis.foreground,
        ),
      );
    }

    final colors = ColorScheme.of(context);
    return LayoutBuilder(
      builder: (context, constraints) {
        final minWidth = constraints.maxWidth < _timelineLayerNameInputMinWidth
            ? constraints.maxWidth
            : _timelineLayerNameInputMinWidth;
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
          child: ConstrainedBox(
            constraints: BoxConstraints(minWidth: minWidth),
            child: SizedBox(
              key: ValueKey('timeline-layer-name-input-${widget.layer.id}'),
              height: _timelineLayerNameInputHeight,
              child: TextField(
                controller: _nameController,
                filled: true,
                border: Border.all(color: colors.editorControlBorder),
                borderRadius: BorderRadius.circular(AppDims.radiusSm),
                padding: const EdgeInsets.fromLTRB(4, 1, 4, 2),
                style: TextStyle(color: colors.foreground, fontSize: 11),
                cursorColor: colors.primary,
                cursorHeight: 12,
                maxLines: 1,
                textAlignVertical: TextAlignVertical.center,
                onSubmitted: (_) => unawaited(_commitInlineRename()),
              ),
            ),
          ),
        );
      },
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

class _TimelineLayerDropTarget extends ConsumerStatefulWidget {
  const _TimelineLayerDropTarget({
    required this.visualIndex,
    required this.targetIndexBefore,
    required this.targetIndexAfter,
    required this.child,
    super.key,
  });

  final int visualIndex;
  final int targetIndexBefore;
  final int targetIndexAfter;
  final Widget child;

  @override
  ConsumerState<_TimelineLayerDropTarget> createState() =>
      _TimelineLayerDropTargetState();
}

class _TimelineLayerDropTargetState
    extends ConsumerState<_TimelineLayerDropTarget> {
  bool _hovered = false;
  bool _hoverAfter = false;
  int? _hoverTargetIndex;

  int? _resolveTargetIndexForLayer(int layerId) {
    final layers = ref.read(timelinePanelControllerProvider).layers;
    final oldIndex = layers.indexWhere((layer) => layer.id == layerId);
    if (oldIndex < 0 || layers.length < 2) {
      return null;
    }
    final oldVisualIndex = layers.length - oldIndex - 1;
    final movingDown = oldVisualIndex < widget.visualIndex;
    final preferredTargetIndex = movingDown
        ? widget.targetIndexAfter
        : widget.targetIndexBefore;
    final fallbackTargetIndex = movingDown
        ? widget.targetIndexBefore
        : widget.targetIndexAfter;

    if (_canDropLayerAtIndex(layerId, preferredTargetIndex, layers)) {
      return preferredTargetIndex;
    }
    if (_canDropLayerAtIndex(layerId, fallbackTargetIndex, layers)) {
      return fallbackTargetIndex;
    }
    return null;
  }

  bool _updateHover(DragTargetDetails<int> details) {
    final targetIndex = _resolveTargetIndexForLayer(details.data);
    if (targetIndex == null) {
      _clearHover();
      return false;
    }
    final hoverAfter = targetIndex == widget.targetIndexAfter;
    if (_hovered &&
        _hoverAfter == hoverAfter &&
        _hoverTargetIndex == targetIndex) {
      return true;
    }
    setState(() {
      _hovered = true;
      _hoverAfter = hoverAfter;
      _hoverTargetIndex = targetIndex;
    });
    return true;
  }

  void _clearHover() {
    if (!_hovered && _hoverTargetIndex == null) {
      return;
    }
    setState(() {
      _hovered = false;
      _hoverAfter = false;
      _hoverTargetIndex = null;
    });
  }

  @override
  Widget build(BuildContext context) {
    return DragTarget<int>(
      onWillAcceptWithDetails: _updateHover,
      onMove: _updateHover,
      onLeave: (_) => _clearHover(),
      onAcceptWithDetails: (details) {
        final targetIndex =
            _hoverTargetIndex ?? _resolveTargetIndexForLayer(details.data);
        _clearHover();
        if (targetIndex == null) {
          return;
        }
        unawaited(
          ref
              .read(timelinePanelControllerProvider.notifier)
              .moveLayerToIndex(
                layerId: details.data,
                targetIndex: targetIndex,
              ),
        );
      },
      builder: (context, candidates, rejects) {
        if (!_hovered) {
          return widget.child;
        }
        return _TimelineReorderDropLine(
          after: _hoverAfter,
          child: widget.child,
        );
      },
    );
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
          child: _hovered
              ? const _TimelineReorderSlotLine()
              : const SizedBox.shrink(),
        );
      },
    );
  }
}

class _TimelineLayerTailDropTarget extends ConsumerStatefulWidget {
  const _TimelineLayerTailDropTarget({
    required this.targetIndex,
    required this.child,
  });

  final int targetIndex;
  final Widget child;

  @override
  ConsumerState<_TimelineLayerTailDropTarget> createState() =>
      _TimelineLayerTailDropTargetState();
}

class _TimelineLayerTailDropTargetState
    extends ConsumerState<_TimelineLayerTailDropTarget> {
  bool _hovered = false;

  @override
  Widget build(BuildContext context) {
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
        return Stack(
          clipBehavior: Clip.none,
          children: [
            widget.child,
            const Positioned(
              left: 0,
              right: 0,
              top: -1,
              child: IgnorePointer(
                child: _TimelineReorderLine(
                  key: ValueKey('timeline-layer-tail-drop-line'),
                ),
              ),
            ),
          ],
        );
      },
    );
  }
}

class _TimelineReorderDropLine extends StatelessWidget {
  const _TimelineReorderDropLine({required this.after, required this.child});

  final bool after;
  final Widget child;

  @override
  Widget build(BuildContext context) {
    return Stack(
      clipBehavior: Clip.none,
      children: [
        child,
        Positioned(
          left: 0,
          right: 0,
          top: after ? null : -1,
          bottom: after ? -1 : null,
          child: IgnorePointer(
            child: _TimelineReorderLine(
              key: ValueKey(
                after
                    ? 'timeline-layer-drop-line-after'
                    : 'timeline-layer-drop-line-before',
              ),
            ),
          ),
        ),
      ],
    );
  }
}

class _TimelineReorderSlotLine extends StatelessWidget {
  const _TimelineReorderSlotLine();

  @override
  Widget build(BuildContext context) {
    return const Center(
      child: _TimelineReorderLine(
        key: ValueKey('timeline-layer-drop-slot-line'),
      ),
    );
  }
}

class _TimelineReorderLine extends StatelessWidget {
  const _TimelineReorderLine({super.key});

  @override
  Widget build(BuildContext context) {
    return Container(
      height: 2,
      decoration: BoxDecoration(
        color: _timelineReorderAccent,
        boxShadow: [
          BoxShadow(
            color: _timelineReorderAccent.withValues(alpha: 0.45),
            blurRadius: 6,
            spreadRadius: 0.5,
          ),
        ],
      ),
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

class _TimelineColumnResizeHandle extends StatelessWidget {
  const _TimelineColumnResizeHandle({required this.onDragDelta, super.key});

  final ValueChanged<double> onDragDelta;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return MouseRegion(
      cursor: SystemMouseCursors.resizeColumn,
      child: GestureDetector(
        behavior: HitTestBehavior.translucent,
        onHorizontalDragUpdate: (details) {
          onDragDelta(details.delta.dx);
        },
        child: SizedBox(
          width: 7,
          child: Align(
            alignment: Alignment.centerRight,
            child: SizedBox(
              width: 1,
              height: AppDims.timelineTrackHeaderHeight - 4,
              child: ColoredBox(color: colors.border.withValues(alpha: 0.75)),
            ),
          ),
        ),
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

List<EngineLayerSnapshot> _visualLayerStack(List<EngineLayerSnapshot> layers) {
  return layers.reversed.toList(growable: false);
}

int _nativeInsertionIndexForVisualDrop(int visualIndex, int layerCount) {
  return (layerCount - visualIndex).clamp(0, layerCount);
}

String _layerKindLabel(EngineLayerKind kind) {
  return switch (kind) {
    EngineLayerKind.raster => 'Normal',
    EngineLayerKind.composition => 'Comp',
  };
}
