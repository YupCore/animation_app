import 'dart:async';

import 'package:animation_app/features/editor_shell/application/editor_preferences_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_preferences_models.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/theme/icons.dart';
import 'package:animation_app/shared/ui/app_tooltip.dart';
import 'package:animation_app/shared/ui/drag_input_field.dart';
import 'package:animation_app/shared/ui/editor_icon_slot.dart';
import 'package:flutter/gestures.dart';
import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart' as widgets;
import 'package:flutter_svg/flutter_svg.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

const double _timelineLayerNameInputMinWidth = 72;
const double _timelineLayerNameInputHeight = AppDims.timelineTrackRowHeight - 2;
const double _timelineColumnMaxWidth = 220;
const double _timelineVisibilityColumnMinWidth = 22;
const double _timelineLabelColumnMinWidth = 30;
const double _timelineOrderColumnMinWidth = 24;
const double _timelineNameColumnMinWidth = 72;
const double _timelineFxColumnMinWidth = 24;
const double _timelineModeColumnMinWidth = 64;
const double _timelineParentColumnMinWidth = 72;
const double _timelineLayerDropSlotHeight = 4;
const double _timelineVerticalScrollbarGutterWidth = 14;
const double _timelineLayerIconButtonGap = 3;
const double _timelineLayerHeaderSeparatorInset = 3;
const double _timelineColumnResizeHandleWidth = 10;
const double _timelineLayerSearchHeight = 20;
const Color _timelineReorderAccent = Color(0xFF2F8CFF);
const double _timelineLayerPropertiesExpandedHeight = 132;

double get _timelineLayerHeaderSeparatorHeight =>
    AppDims.timelineTrackHeaderHeight -
    (_timelineLayerHeaderSeparatorInset * 2);

class _TimelineLayerColumnWidths {
  const _TimelineLayerColumnWidths({
    required this.visibility,
    required this.sound,
    required this.lock,
    required this.label,
    required this.order,
    required this.name,
    required this.fx,
    required this.mode,
    required this.parent,
    required this.trailingFill,
    required this.scrollbarGutter,
  });

  final double visibility;
  final double sound;
  final double lock;
  final double label;
  final double order;
  final double name;
  final double fx;
  final double mode;
  final double parent;
  final double trailingFill;
  final double scrollbarGutter;

  double get total =>
      visibility +
      sound +
      lock +
      label +
      order +
      name +
      fx +
      mode +
      parent +
      trailingFill +
      scrollbarGutter;
}

class TrackNamesPanel extends widgets.StatefulWidget {
  const TrackNamesPanel({
    this.verticalScrollController,
    this.onPointerSignal,
    super.key,
  });

  final ScrollController? verticalScrollController;
  final void Function(PointerSignalEvent event)? onPointerSignal;

  @override
  widgets.State<TrackNamesPanel> createState() => _TrackNamesPanelState();
}

class _TrackNamesPanelState extends widgets.State<TrackNamesPanel> {
  late final widgets.TextEditingController _searchController;
  String _searchQuery = '';

  @override
  void initState() {
    super.initState();
    _searchController = widgets.TextEditingController();
  }

  @override
  void dispose() {
    _searchController.dispose();
    super.dispose();
  }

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
          _TimelineLayerTopBar(
            searchController: _searchController,
            searchQuery: _searchQuery,
            onSearchChanged: (value) => setState(() => _searchQuery = value),
            onClearSearch: () {
              _searchController.clear();
              setState(() => _searchQuery = '');
            },
          ),
          const SizedBox(
            key: ValueKey('timeline-layer-ruler-spacer'),
            height:
                AppDims.timelineNavigatorHeight +
                AppDims.timelineTimecodeHeight,
          ),
          Expanded(
            child: _TimelineLayerTable(
              verticalScrollController: widget.verticalScrollController,
              searchQuery: _searchQuery,
              onPointerSignal: widget.onPointerSignal,
            ),
          ),
        ],
      ),
    );
  }
}

class _TimelineLayerTopBar extends StatelessWidget {
  const _TimelineLayerTopBar({
    required this.searchController,
    required this.searchQuery,
    required this.onSearchChanged,
    required this.onClearSearch,
  });

  final widgets.TextEditingController searchController;
  final String searchQuery;
  final ValueChanged<String> onSearchChanged;
  final VoidCallback onClearSearch;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return DecoratedBox(
      key: const ValueKey('timeline-layer-top-bar'),
      decoration: BoxDecoration(
        color: colors.trackNames,
        border: Border(bottom: BorderSide(color: colors.border)),
      ),
      child: SizedBox(
        height: AppDims.timelineCommandBarHeight,
        child: Padding(
          padding: const EdgeInsets.fromLTRB(8, 5, 8, 5),
          child: Row(
            children: [
              const SizedBox(width: 104, child: _TimelineTimecode()),
              const SizedBox(width: AppDims.gapMd),
              Expanded(
                child: SizedBox(
                  height: _timelineLayerSearchHeight,
                  child: Stack(
                    children: [
                      TextField(
                        key: const ValueKey('timeline-layer-search-field'),
                        controller: searchController,
                        filled: true,
                        border: Border.all(color: colors.editorControlBorder),
                        borderRadius: BorderRadius.circular(AppDims.radiusSm),
                        padding: EdgeInsets.fromLTRB(
                          22,
                          1,
                          searchQuery.trim().isEmpty ? 6 : 22,
                          2,
                        ),
                        style: TextStyle(
                          color: colors.foreground,
                          fontSize: 11,
                        ),
                        cursorColor: colors.primary,
                        cursorHeight: 12,
                        maxLines: 1,
                        placeholder: Text('Search layers').xSmall.muted,
                        onChanged: onSearchChanged,
                      ),
                      Positioned(
                        left: 6,
                        top: 0,
                        bottom: 0,
                        child: IgnorePointer(
                          child: Icon(
                            LucideIcons.search,
                            size: 13,
                            color: colors.mutedForeground,
                          ),
                        ),
                      ),
                      if (searchQuery.trim().isNotEmpty)
                        Positioned(
                          right: 2,
                          top: 0,
                          bottom: 0,
                          child: GestureDetector(
                            behavior: HitTestBehavior.opaque,
                            onTap: onClearSearch,
                            child: SizedBox.square(
                              dimension: _timelineLayerSearchHeight,
                              child: Icon(
                                LucideIcons.x,
                                size: 13,
                                color: colors.mutedForeground,
                              ),
                            ),
                          ),
                        ),
                    ],
                  ),
                ),
              ),
            ],
          ),
        ),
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
    return Align(
      alignment: Alignment.centerLeft,
      child: Text(
        label,
        key: const ValueKey('timeline-left-timecode'),
        overflow: TextOverflow.ellipsis,
      ).medium.small.foreground,
    );
  }
}

class _TimelineLayerTable extends ConsumerStatefulWidget {
  const _TimelineLayerTable({
    required this.verticalScrollController,
    required this.searchQuery,
    required this.onPointerSignal,
  });

  final ScrollController? verticalScrollController;
  final String searchQuery;
  final void Function(PointerSignalEvent event)? onPointerSignal;

  @override
  ConsumerState<_TimelineLayerTable> createState() =>
      _TimelineLayerTableState();
}

class _TimelineLayerTableState extends ConsumerState<_TimelineLayerTable> {
  double _visibilityWidth = 24;
  final double _soundWidth = 24;
  final double _lockWidth = 20;
  double _labelWidth = 32;
  double _orderWidth = 28;
  double _nameWidth = 92;
  double _fxWidth = 24;
  double _modeWidth = 72;
  double _parentWidth = 92;
  late final widgets.ScrollController _fallbackVerticalScrollController;

  widgets.ScrollController get _verticalScrollController =>
      widget.verticalScrollController ?? _fallbackVerticalScrollController;

  @override
  void initState() {
    super.initState();
    _fallbackVerticalScrollController = widgets.ScrollController();
  }

  @override
  void dispose() {
    _fallbackVerticalScrollController.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final layers = ref.watch(
      timelinePanelControllerProvider.select((state) => state.layers),
    );
    final expandedLayerIds = ref.watch(
      timelinePanelControllerProvider.select((state) => state.expandedLayerIds),
    );
    final visualLayers = _visualLayerStack(layers);
    final visibleRows = _visibleLayerRows(
      visualLayers: visualLayers,
      searchQuery: widget.searchQuery,
    );
    final expandedVisibleCount = visibleRows
        .where((row) => expandedLayerIds.contains(row.layer.id))
        .length;
    final searchActive = widget.searchQuery.trim().isNotEmpty;
    return LayoutBuilder(
      builder: (context, constraints) {
        final baseWidths = _TimelineLayerColumnWidths(
          visibility: _visibilityWidth,
          sound: _soundWidth,
          lock: _lockWidth,
          label: _labelWidth,
          order: _orderWidth,
          name: _nameWidth,
          fx: _fxWidth,
          mode: _modeWidth,
          parent: _parentWidth,
          trailingFill: 0,
          scrollbarGutter: 0,
        );
        final needsVerticalScroll = _needsTimelineLayerVerticalScroll(
          layerCount: visibleRows.length,
          expandedCount: expandedVisibleCount,
          viewportHeight:
              constraints.maxHeight - AppDims.timelineTrackHeaderHeight,
        );
        final scrollbarGutter = needsVerticalScroll
            ? _timelineVerticalScrollbarGutterWidth
            : 0.0;
        final minimumTableWidth = baseWidths.total + scrollbarGutter;
        final trailingFill = constraints.maxWidth > minimumTableWidth
            ? constraints.maxWidth - minimumTableWidth
            : 0.0;
        final tableWidth = minimumTableWidth + trailingFill;
        final widths = _TimelineLayerColumnWidths(
          visibility: baseWidths.visibility,
          sound: baseWidths.sound,
          lock: baseWidths.lock,
          label: baseWidths.label,
          order: baseWidths.order,
          name: baseWidths.name,
          fx: baseWidths.fx,
          mode: baseWidths.mode,
          parent: baseWidths.parent,
          trailingFill: trailingFill,
          scrollbarGutter: scrollbarGutter,
        );

        return SingleChildScrollView(
          scrollDirection: Axis.horizontal,
          child: Listener(
            behavior: HitTestBehavior.translucent,
            onPointerSignal: widget.onPointerSignal,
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
                    onResizeLabel: (delta) {
                      setState(() {
                        _labelWidth = (_labelWidth + delta).clamp(
                          _timelineLabelColumnMinWidth,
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
                    onResizeFx: (delta) {
                      setState(() {
                        _fxWidth = (_fxWidth + delta).clamp(
                          _timelineFxColumnMinWidth,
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
                    onResizeParent: (delta) {
                      setState(() {
                        _parentWidth = (_parentWidth + delta).clamp(
                          _timelineParentColumnMinWidth,
                          _timelineColumnMaxWidth,
                        );
                      });
                    },
                  ),
                  Expanded(
                    child: LayoutBuilder(
                      builder: (context, bodyConstraints) {
                        final layerScrollView = widgets.ScrollConfiguration(
                          behavior: widgets.ScrollConfiguration.of(
                            context,
                          ).copyWith(scrollbars: false),
                          child: SingleChildScrollView(
                            key: const ValueKey('timeline-layer-name-v-scroll'),
                            controller: _verticalScrollController,
                            child: Listener(
                              behavior: HitTestBehavior.translucent,
                              onPointerSignal: widget.onPointerSignal,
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
                                    : visibleRows.isEmpty
                                    ? _TimelineNoLayerSearchResults(
                                        query: widget.searchQuery,
                                      )
                                    : _TimelineCompositionDropTarget(
                                        child: Column(
                                          crossAxisAlignment:
                                              CrossAxisAlignment.stretch,
                                          children: [
                                            for (
                                              var index = 0;
                                              index < visibleRows.length;
                                              index += 1
                                            ) ...[
                                              if (searchActive)
                                                _TimelineLayerTableRow(
                                                  key: ValueKey(
                                                    'timeline-layer-table-row-${visibleRows[index].layer.compositionId}-${visibleRows[index].layer.id}',
                                                  ),
                                                  layer:
                                                      visibleRows[index].layer,
                                                  displayOrder:
                                                      visibleRows[index]
                                                          .displayOrder,
                                                  widths: widths,
                                                  tableWidth: tableWidth,
                                                )
                                              else
                                                _TimelineLayerDropTarget(
                                                  key: ValueKey(
                                                    'timeline-layer-drop-target-${visibleRows[index].layer.compositionId}-${visibleRows[index].layer.id}',
                                                  ),
                                                  visualIndex:
                                                      visibleRows[index]
                                                          .visualIndex,
                                                  targetIndexBefore:
                                                      _nativeInsertionIndexForVisualDrop(
                                                        visibleRows[index]
                                                            .visualIndex,
                                                        layers.length,
                                                      ),
                                                  targetIndexAfter:
                                                      _nativeInsertionIndexForVisualDrop(
                                                        visibleRows[index]
                                                            .visualIndex,
                                                        layers.length,
                                                      ) -
                                                      1,
                                                  child: _TimelineLayerTableRow(
                                                    key: ValueKey(
                                                      'timeline-layer-table-row-${visibleRows[index].layer.compositionId}-${visibleRows[index].layer.id}',
                                                    ),
                                                    layer: visibleRows[index]
                                                        .layer,
                                                    displayOrder:
                                                        visibleRows[index]
                                                            .displayOrder,
                                                    widths: widths,
                                                    tableWidth: tableWidth,
                                                  ),
                                                ),
                                              if (!searchActive &&
                                                  index !=
                                                      visibleRows.length - 1)
                                                _TimelineLayerDropSlot(
                                                  targetIndex:
                                                      _nativeInsertionIndexForVisualDrop(
                                                        visibleRows[index]
                                                                .visualIndex +
                                                            1,
                                                        layers.length,
                                                      ),
                                                ),
                                            ],
                                            if (!searchActive) ...[
                                              _TimelineLayerDropSlot(
                                                targetIndex:
                                                    _nativeInsertionIndexForVisualDrop(
                                                      visibleRows.length,
                                                      layers.length,
                                                    ),
                                              ),
                                              _TimelineLayerTailDropTarget(
                                                targetIndex:
                                                    _nativeInsertionIndexForVisualDrop(
                                                      visibleRows.length,
                                                      layers.length,
                                                    ),
                                                child: SizedBox(
                                                  height:
                                                      _timelineLayerTailHeight(
                                                        layerCount:
                                                            visibleRows.length,
                                                        expandedCount:
                                                            expandedVisibleCount,
                                                        viewportHeight:
                                                            bodyConstraints
                                                                .maxHeight,
                                                      ),
                                                  child:
                                                      const _TimelineEmptyLayerArea(),
                                                ),
                                              ),
                                            ] else
                                              SizedBox(
                                                height:
                                                    _timelineLayerTailHeight(
                                                      layerCount:
                                                          visibleRows.length,
                                                      expandedCount:
                                                          expandedVisibleCount,
                                                      viewportHeight:
                                                          bodyConstraints
                                                              .maxHeight,
                                                    ),
                                                child:
                                                    const _TimelineEmptyLayerArea(),
                                              ),
                                          ],
                                        ),
                                      ),
                              ),
                            ),
                          ),
                        );
                        if (!needsVerticalScroll) {
                          return layerScrollView;
                        }
                        return widgets.RawScrollbar(
                          key: const ValueKey(
                            'timeline-layer-name-v-scrollbar',
                          ),
                          controller: _verticalScrollController,
                          thumbVisibility: true,
                          thickness: 6,
                          radius: const Radius.circular(3),
                          child: layerScrollView,
                        );
                      },
                    ),
                  ),
                ],
              ),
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
    required this.onResizeLabel,
    required this.onResizeOrder,
    required this.onResizeName,
    required this.onResizeFx,
    required this.onResizeMode,
    required this.onResizeParent,
  });

  final _TimelineLayerColumnWidths widths;
  final ValueChanged<double> onResizeVisibility;
  final ValueChanged<double> onResizeLabel;
  final ValueChanged<double> onResizeOrder;
  final ValueChanged<double> onResizeName;
  final ValueChanged<double> onResizeFx;
  final ValueChanged<double> onResizeMode;
  final ValueChanged<double> onResizeParent;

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
          _headerCell(
            key: const ValueKey('timeline-layer-header-cell-sound'),
            width: widths.sound,
            child: Center(
              child: SvgPicture.asset(CustomIcon.soundSpeaker, width: 16),
            ),
          ),
          _headerCell(
            key: const ValueKey('timeline-layer-header-cell-lock'),
            width: widths.lock,
            child: Center(child: SvgPicture.asset(CustomIcon.lock, width: 11)),
          ),
          _resizableCell(
            key: const ValueKey('timeline-layer-header-cell-label'),
            width: widths.label,
            handleKey: const ValueKey('timeline-layer-resize-label'),
            onResize: onResizeLabel,
            child: Icon(
              LucideIcons.tag,
              size: 13,
              color: colors.mutedForeground,
            ),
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
                'Layer Name',
                overflow: TextOverflow.ellipsis,
              ).xSmall.singleLine.ellipsis.foreground,
            ),
          ),
          _resizableCell(
            key: const ValueKey('timeline-layer-header-cell-fx'),
            width: widths.fx,
            handleKey: const ValueKey('timeline-layer-resize-fx'),
            onResize: onResizeFx,
            child: Center(child: SvgPicture.asset(CustomIcon.fx, width: 16)),
          ),
          _resizableCell(
            key: const ValueKey('timeline-layer-header-cell-mode'),
            width: widths.mode,
            handleKey: const ValueKey('timeline-layer-resize-mode'),
            onResize: onResizeMode,
            child: const Text('Mode').xSmall.textCenter.foreground,
          ),
          _resizableCell(
            key: const ValueKey('timeline-layer-header-cell-parent'),
            width: widths.parent,
            handleKey: const ValueKey('timeline-layer-resize-parent'),
            onResize: onResizeParent,
            alignment: Alignment.centerLeft,
            child: Padding(
              padding: const EdgeInsets.only(left: 6, right: 6),
              child: const Text(
                'Parent',
                overflow: TextOverflow.ellipsis,
              ).xSmall.singleLine.ellipsis.foreground,
            ),
          ),
          if (widths.trailingFill > 0)
            SizedBox(
              key: const ValueKey('timeline-layer-trailing-fill-header'),
              width: widths.trailingFill,
            ),
          if (widths.scrollbarGutter > 0)
            SizedBox(
              key: const ValueKey('timeline-layer-scrollbar-gutter-header'),
              width: widths.scrollbarGutter,
            ),
        ],
      ),
    );
  }

  Widget _headerCell({
    required Key key,
    required double width,
    Widget child = const SizedBox.shrink(),
  }) {
    return SizedBox(
      key: key,
      width: width,
      child: Stack(
        children: [
          Positioned.fill(child: child),
          const Positioned(
            top: _timelineLayerHeaderSeparatorInset,
            right: 0,
            bottom: _timelineLayerHeaderSeparatorInset,
            child: _TimelineHeaderSeparator(),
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
    Widget child = const SizedBox.shrink(),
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
      child: GestureDetector(
        key: const ValueKey('timeline-empty-layer-area'),
        behavior: HitTestBehavior.opaque,
        onTap: () {
          unawaited(
            ref
                .read(timelinePanelControllerProvider.notifier)
                .clearActiveLayer(),
          );
        },
        child: const SizedBox(width: double.infinity),
      ),
    );
  }
}

class _TimelineNoLayerSearchResults extends StatelessWidget {
  const _TimelineNoLayerSearchResults({required this.query});

  final String query;

  @override
  Widget build(BuildContext context) {
    return GestureDetector(
      key: const ValueKey('timeline-layer-search-empty'),
      behavior: HitTestBehavior.opaque,
      child: SizedBox(
        width: double.infinity,
        child: Padding(
          padding: const EdgeInsets.fromLTRB(10, 10, 10, 0),
          child: Text(
            'No layers match "$query"',
            overflow: TextOverflow.ellipsis,
          ).xSmall.singleLine.ellipsis.muted,
        ),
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

MenuButton _labelMenuButton(
  WidgetRef ref,
  EngineLayerSnapshot layer,
  EditorPreferences preferences,
) {
  return MenuButton(
    subMenu: [
      _labelMenuItem(
        ref,
        layer,
        EditorPreferences.noneLabelName,
        EditorPreferences.noneLabelSlot,
      ),
      const MenuDivider(),
      for (final entry in preferences.labelPalette)
        _labelMenuItem(ref, layer, entry.name, entry.slot),
    ],
    child: const Text('Label'),
  );
}

MenuButton _labelMenuItem(
  WidgetRef ref,
  EngineLayerSnapshot layer,
  String labelName,
  int labelSlot,
) {
  return MenuButton(
    onPressed: (context) {
      unawaited(
        ref
            .read(timelinePanelControllerProvider.notifier)
            .setLayerLabelSlot(layer: layer, labelSlot: labelSlot),
      );
    },
    child: Text(labelName),
  );
}

class _TimelineLayerLabelButton extends ConsumerWidget {
  const _TimelineLayerLabelButton({
    required this.layer,
    required this.resolvedLabel,
  });

  final EngineLayerSnapshot layer;
  final ResolvedEditorLabel resolvedLabel;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    final swatchColor = resolvedLabel.hasLabel
        ? _colorFromArgb(resolvedLabel.colorArgb)
        : colors.muted.withValues(alpha: 0.36);
    return GestureDetector(
      key: ValueKey('timeline-layer-label-button-${layer.id}'),
      behavior: HitTestBehavior.opaque,
      onTap: () => _openLabelPicker(context),
      child: Center(
        child: AppTooltip(
          message: resolvedLabel.hasLabel
              ? resolvedLabel.missing
                    ? '${resolvedLabel.name} (missing)'
                    : resolvedLabel.name
              : EditorPreferences.noneLabelName,
          child: Container(
            width: 13,
            height: 13,
            decoration: BoxDecoration(
              color: swatchColor,
              border: Border.all(
                color: resolvedLabel.missing
                    ? colors.destructive
                    : colors.border.withValues(alpha: 0.85),
              ),
              borderRadius: BorderRadius.circular(2),
            ),
            child: resolvedLabel.hasLabel
                ? const SizedBox.shrink()
                : Center(
                    child: SizedBox(
                      width: 5,
                      height: 5,
                      child: DecoratedBox(
                        decoration: BoxDecoration(
                          color: colors.mutedForeground.withValues(alpha: 0.5),
                          shape: BoxShape.circle,
                        ),
                      ),
                    ),
                  ),
          ),
        ),
      ),
    );
  }

  void _openLabelPicker(BuildContext context) {
    unawaited(
      showPopover<void>(
        context: context,
        alignment: Alignment.topLeft,
        anchorAlignment: Alignment.topRight,
        widthConstraint: PopoverConstraint.intrinsic,
        heightConstraint: PopoverConstraint.flexible,
        modal: false,
        regionGroupId: 'timeline-layer-label-picker',
        builder: (_) => _TimelineLabelPicker(layer: layer),
      ).future,
    );
  }
}

class _TimelineLabelPicker extends ConsumerWidget {
  const _TimelineLabelPicker({required this.layer});

  final EngineLayerSnapshot layer;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    final preferences = ref.watch(editorPreferencesValueProvider);
    return Container(
      key: ValueKey('timeline-layer-label-picker-${layer.id}'),
      width: 190,
      padding: const EdgeInsets.all(8),
      decoration: BoxDecoration(
        color: colors.popover,
        border: Border.all(color: colors.border),
        borderRadius: BorderRadius.circular(AppDims.radiusSm),
        boxShadow: [
          BoxShadow(
            color: colors.background.withValues(alpha: 0.35),
            blurRadius: 12,
            offset: const Offset(0, 4),
          ),
        ],
      ),
      child: Column(
        mainAxisSize: MainAxisSize.min,
        crossAxisAlignment: CrossAxisAlignment.stretch,
        spacing: 6,
        children: [
          _TimelineLabelPickerRow(
            name: EditorPreferences.noneLabelName,
            color: colors.muted.withValues(alpha: 0.36),
            selected: layer.labelSlot == EditorPreferences.noneLabelSlot,
            missing: false,
            onTap: () => _apply(ref, context, EditorPreferences.noneLabelSlot),
          ),
          for (final entry in preferences.labelPalette)
            _TimelineLabelPickerRow(
              name: entry.name,
              color: _colorFromArgb(entry.colorArgb),
              selected: layer.labelSlot == entry.slot,
              missing: false,
              onTap: () => _apply(ref, context, entry.slot),
            ),
        ],
      ),
    );
  }

  void _apply(WidgetRef ref, BuildContext context, int labelSlot) {
    unawaited(
      ref
          .read(timelinePanelControllerProvider.notifier)
          .setLayerLabelSlot(layer: layer, labelSlot: labelSlot),
    );
    unawaited(closeOverlay(context));
  }
}

class _TimelineLabelPickerRow extends StatelessWidget {
  const _TimelineLabelPickerRow({
    required this.name,
    required this.color,
    required this.selected,
    required this.missing,
    required this.onTap,
  });

  final String name;
  final Color color;
  final bool selected;
  final bool missing;
  final VoidCallback onTap;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return GestureDetector(
      behavior: HitTestBehavior.opaque,
      onTap: onTap,
      child: Container(
        height: 22,
        padding: const EdgeInsets.symmetric(horizontal: 5),
        decoration: BoxDecoration(
          color: selected
              ? colors.primary.withValues(alpha: 0.14)
              : colors.popover,
          borderRadius: BorderRadius.circular(AppDims.radiusSm),
        ),
        child: Row(
          spacing: 7,
          children: [
            Container(
              width: 12,
              height: 12,
              decoration: BoxDecoration(
                color: color,
                border: Border.all(
                  color: missing ? colors.destructive : colors.border,
                ),
                borderRadius: BorderRadius.circular(2),
              ),
            ),
            Expanded(
              child: Text(
                name,
                overflow: TextOverflow.ellipsis,
              ).xSmall.singleLine.ellipsis.foreground,
            ),
            if (selected) Icon(LucideIcons.check, size: 13),
          ],
        ),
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
    _nameFocusNode.addListener(_handleNameFocusChanged);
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
    _nameFocusNode.removeListener(_handleNameFocusChanged);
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
    final selected = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.selectedLayerIds.contains(widget.layer.id),
      ),
    );
    final expanded = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.expandedLayerIds.contains(widget.layer.id),
      ),
    );
    final inlineRenameRequest = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => (state.inlineRenameLayerId, state.inlineRenameRequestId),
      ),
    );
    final preferences = ref.watch(editorPreferencesValueProvider);
    final resolvedLabel = resolveEditorLabel(
      preferences,
      widget.layer.labelSlot,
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
    final baseRowColor = active
        ? Color.lerp(colors.trackItem, colors.primary, 0.28)!
        : selected
        ? Color.lerp(colors.trackItem, colors.primary, 0.16)!
        : _hovered
        ? Color.lerp(colors.trackItem, colors.foreground, 0.06)!
        : colors.trackItem;
    final rowColor = resolvedLabel.hasLabel
        ? Color.lerp(
            baseRowColor,
            _colorFromArgb(resolvedLabel.colorArgb),
            active
                ? 0.34
                : selected
                ? 0.26
                : _hovered
                ? 0.2
                : 0.16,
          )!
        : baseRowColor;
    final timelineController = ref.read(
      timelinePanelControllerProvider.notifier,
    );

    final row = Listener(
      onPointerDown: (event) {
        if (!_isSecondaryPointerDown(event)) {
          return;
        }
        if (_isShiftPressed()) {
          unawaited(timelineController.selectLayerRangeTo(widget.layer));
          return;
        }
        if (_isControlPressed()) {
          unawaited(timelineController.toggleLayerMultiSelection(widget.layer));
        }
      },
      child: MouseRegion(
        onEnter: (_) => setState(() => _hovered = true),
        onExit: (_) => setState(() => _hovered = false),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            Draggable<int>(
              data: widget.layer.id,
              axis: Axis.vertical,
              feedback: _buildDragFeedback(colors),
              childWhenDragging: Opacity(
                opacity: 0.35,
                child: _buildRowHeader(
                  colors,
                  rowColor,
                  resolvedLabel,
                  expanded,
                ),
              ),
              child: GestureDetector(
                key: ValueKey('timeline-layer-row-${widget.layer.id}'),
                behavior: HitTestBehavior.opaque,
                onTap: () {
                  if (_isShiftPressed()) {
                    unawaited(
                      timelineController.selectLayerRangeTo(widget.layer),
                    );
                    return;
                  }
                  if (_isControlPressed()) {
                    unawaited(
                      timelineController.toggleLayerMultiSelection(
                        widget.layer,
                      ),
                    );
                    return;
                  }
                  unawaited(timelineController.selectLayer(widget.layer));
                },
                child: _buildRowHeader(
                  colors,
                  rowColor,
                  resolvedLabel,
                  expanded,
                ),
              ),
            ),
            if (expanded) _buildTransformPanel(colors),
          ],
        ),
      ),
    );

    return ContextMenu(
      items: [
        _newLayerMenuButton(ref, enabled: true),
        _labelMenuButton(ref, widget.layer, preferences),
        MenuButton(
          onPressed: (context) => _startInlineRename(),
          child: const Text('Rename'),
        ),
        MenuButton(
          enabled: ref.watch(
            timelinePanelControllerProvider.select(
              (state) => state.selectedLayerIds.length >= 2,
            ),
          ),
          onPressed: (context) {
            ref
                .read(timelinePanelControllerProvider.notifier)
                .openPrecomposeDialog();
          },
          child: const Text('Pre-compose Selected'),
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

  Widget _buildRowHeader(
    ColorScheme colors,
    Color rowColor,
    ResolvedEditorLabel resolvedLabel,
    bool expanded,
  ) {
    final widths = widget.widths;
    return SizedBox(
      width: widget.tableWidth,
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          Container(
            height: AppDims.timelineTrackRowHeight,
            color: rowColor,
            child: Row(
              children: [
                SizedBox(
                  key: ValueKey(
                    'timeline-layer-cell-visibility-${widget.layer.id}',
                  ),
                  width: widths.visibility,
                  child: _TimelineIconButton(
                    key: ValueKey(
                      'timeline-layer-visibility-${widget.layer.id}',
                    ),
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
                  key: ValueKey('timeline-layer-cell-label-${widget.layer.id}'),
                  width: widths.label,
                  child: _buildDisclosureAndLabel(expanded, resolvedLabel),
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
                  child: _buildNameCell(expanded),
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
                SizedBox(
                  key: ValueKey(
                    'timeline-layer-cell-parent-${widget.layer.id}',
                  ),
                  width: widths.parent,
                  child: Padding(
                    padding: const EdgeInsets.only(left: 6, right: 6),
                    child: Align(
                      alignment: Alignment.centerLeft,
                      child: const Text(
                        'None',
                        overflow: TextOverflow.ellipsis,
                      ).xSmall.singleLine.ellipsis.muted,
                    ),
                  ),
                ),
                if (widths.trailingFill > 0)
                  SizedBox(
                    key: ValueKey(
                      'timeline-layer-trailing-fill-${widget.layer.id}',
                    ),
                    width: widths.trailingFill,
                  ),
                if (widths.scrollbarGutter > 0)
                  SizedBox(
                    key: ValueKey(
                      'timeline-layer-scrollbar-gutter-${widget.layer.id}',
                    ),
                    width: widths.scrollbarGutter,
                  ),
              ],
            ),
          ),
        ],
      ),
    );
  }

  Widget _buildTransformPanel(ColorScheme colors) {
    return SizedBox(
      width: widget.tableWidth,
      child: Container(
        key: ValueKey('timeline-layer-transform-panel-${widget.layer.id}'),
        padding: const EdgeInsets.fromLTRB(0, 5, 8, 6),
        color: colors.trackItem.withValues(alpha: 0.94),
        child: _TimelineLayerTransformTree(
          layer: widget.layer,
          leadingWidth: _timelineTransformTreeLeadingWidth(widget.widths),
          readOnly: widget.layer.locked,
          onCollapse: () {
            ref
                .read(timelinePanelControllerProvider.notifier)
                .toggleLayerExpanded(widget.layer.id);
          },
          onReset: (before) {
            unawaited(
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .resetLayerProperties(widget.layer, beforeProperties: before),
            );
          },
          onPreview: (next) {
            unawaited(
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .previewLayerProperties(widget.layer, properties: next),
            );
          },
          onCommit: (next) {
            unawaited(
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .setLayerProperties(widget.layer, properties: next),
            );
          },
        ),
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

  Widget _buildDisclosureAndLabel(
    bool expanded,
    ResolvedEditorLabel resolvedLabel,
  ) {
    return Row(
      children: [
        _TimelineIconButton(
          key: ValueKey('timeline-layer-expand-${widget.layer.id}'),
          width: 14,
          enabled: true,
          onTap: () {
            ref
                .read(timelinePanelControllerProvider.notifier)
                .toggleLayerExpanded(widget.layer.id);
          },
          child: Icon(
            expanded ? Icons.expand_more : Icons.chevron_right,
            size: 13,
          ),
        ),
        Expanded(
          child: _TimelineLayerLabelButton(
            layer: widget.layer,
            resolvedLabel: resolvedLabel,
          ),
        ),
      ],
    );
  }

  Widget _buildNameCell(bool expanded) {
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
                focusNode: _nameFocusNode,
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

  void _handleNameFocusChanged() {
    if (!_nameFocusNode.hasFocus) {
      unawaited(_commitInlineRename());
    }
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

double _timelineTransformTreeLeadingWidth(_TimelineLayerColumnWidths widths) =>
    widths.visibility + widths.sound + widths.lock + 4;

TimelineLayerProperties _timelinePropertiesFromLayer(
  EngineLayerSnapshot layer,
) {
  return TimelineLayerProperties(
    anchorX: layer.anchorX,
    anchorY: layer.anchorY,
    positionX: layer.positionX,
    positionY: layer.positionY,
    scaleX: layer.scaleX,
    scaleY: layer.scaleY,
    rotationDegrees: layer.rotationDegrees,
    opacity: layer.opacity,
  );
}

class _TimelineLayerTransformTree extends StatefulWidget {
  const _TimelineLayerTransformTree({
    required this.layer,
    required this.leadingWidth,
    required this.readOnly,
    required this.onCollapse,
    required this.onReset,
    required this.onPreview,
    required this.onCommit,
  });

  final EngineLayerSnapshot layer;
  final double leadingWidth;
  final bool readOnly;
  final VoidCallback onCollapse;
  final ValueChanged<TimelineLayerProperties> onReset;
  final ValueChanged<TimelineLayerProperties> onPreview;
  final ValueChanged<TimelineLayerProperties> onCommit;

  @override
  State<_TimelineLayerTransformTree> createState() =>
      _TimelineLayerTransformTreeState();
}

class _TimelineLayerTransformTreeState
    extends State<_TimelineLayerTransformTree> {
  late TimelineLayerProperties _draft;
  bool _scaleLinked = true;
  bool _hasLocalDraft = false;

  @override
  void initState() {
    super.initState();
    _draft = _timelinePropertiesFromLayer(widget.layer);
  }

  @override
  void didUpdateWidget(covariant _TimelineLayerTransformTree oldWidget) {
    super.didUpdateWidget(oldWidget);
    final incoming = _timelinePropertiesFromLayer(widget.layer);
    if (_hasLocalDraft) {
      if (incoming == _draft) {
        _hasLocalDraft = false;
      }
      return;
    }
    if (incoming != _draft) {
      _draft = incoming;
    }
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        _buildHeader(colors),
        _buildPairRow(
          colors,
          label: 'Anchor Point',
          leftKey: 'timeline-layer-${widget.layer.id}-anchor-x',
          rightKey: 'timeline-layer-${widget.layer.id}-anchor-y',
          leftValue: _draft.anchorX,
          rightValue: _draft.anchorY,
          decimals: 1,
          onLeftPreview: (value) =>
              _apply(_copyDraft(anchorX: value), commit: false),
          onRightPreview: (value) =>
              _apply(_copyDraft(anchorY: value), commit: false),
          onLeftCommit: (value) => _apply(_copyDraft(anchorX: value)),
          onRightCommit: (value) => _apply(_copyDraft(anchorY: value)),
        ),
        _buildPairRow(
          colors,
          label: 'Position',
          leftKey: 'timeline-layer-${widget.layer.id}-position-x',
          rightKey: 'timeline-layer-${widget.layer.id}-position-y',
          leftValue: _draft.positionX,
          rightValue: _draft.positionY,
          decimals: 1,
          onLeftPreview: (value) =>
              _apply(_copyDraft(positionX: value), commit: false),
          onRightPreview: (value) =>
              _apply(_copyDraft(positionY: value), commit: false),
          onLeftCommit: (value) => _apply(_copyDraft(positionX: value)),
          onRightCommit: (value) => _apply(_copyDraft(positionY: value)),
        ),
        _buildPairRow(
          colors,
          label: 'Scale',
          leftKey: 'timeline-layer-${widget.layer.id}-scale-x',
          rightKey: 'timeline-layer-${widget.layer.id}-scale-y',
          leftValue: _draft.scaleX * 100,
          rightValue: _draft.scaleY * 100,
          decimals: 0,
          unit: '%',
          leadingControl: _buildScaleLinkButton(colors),
          onLeftPreview: (value) => _applyScaleX(value / 100, commit: false),
          onRightPreview: (value) => _applyScaleY(value / 100, commit: false),
          onLeftCommit: (value) => _applyScaleX(value / 100),
          onRightCommit: (value) => _applyScaleY(value / 100),
        ),
        _buildSingleRow(
          colors,
          label: 'Rotation',
          fieldKey: 'timeline-layer-${widget.layer.id}-rotation',
          value: _draft.rotationDegrees,
          decimals: 1,
          onPreview: (value) =>
              _apply(_copyDraft(rotationDegrees: value), commit: false),
          onCommit: (value) => _apply(_copyDraft(rotationDegrees: value)),
        ),
        _buildSingleRow(
          colors,
          label: 'Opacity',
          fieldKey: 'timeline-layer-${widget.layer.id}-opacity',
          value: _draft.opacity * 100,
          decimals: 0,
          unit: '%',
          min: 0,
          max: 100,
          onPreview: (value) =>
              _apply(_copyDraft(opacity: value / 100), commit: false),
          onCommit: (value) => _apply(_copyDraft(opacity: value / 100)),
        ),
      ],
    );
  }

  Widget _buildHeader(ColorScheme colors) {
    return SizedBox(
      height: 19,
      child: Row(
        children: [
          SizedBox(width: widget.leadingWidth),
          _TimelineIconButton(
            width: 16,
            enabled: true,
            onTap: widget.onCollapse,
            child: const Icon(Icons.expand_more, size: 13),
          ),
          Text('Transform').xSmall.foreground,
          const SizedBox(width: 8),
          GestureDetector(
            behavior: HitTestBehavior.opaque,
            onTap: widget.readOnly ? null : () => widget.onReset(_draft),
            child: Text(
              'Reset',
              style: TextStyle(
                color: widget.readOnly
                    ? colors.mutedForeground.withValues(alpha: 0.45)
                    : colors.editorValueText,
                fontSize: 11,
                height: 1,
              ),
            ),
          ),
        ],
      ),
    );
  }

  Widget _buildPairRow(
    ColorScheme colors, {
    required String label,
    required String leftKey,
    required String rightKey,
    required double leftValue,
    required double rightValue,
    required int decimals,
    required ValueChanged<double> onLeftPreview,
    required ValueChanged<double> onRightPreview,
    required ValueChanged<double> onLeftCommit,
    required ValueChanged<double> onRightCommit,
    String? unit,
    Widget? leadingControl,
  }) {
    return _buildPropertyRow(
      colors,
      label: label,
      leadingControl: leadingControl,
      values: Row(
        mainAxisSize: MainAxisSize.min,
        children: [
          _TimelineTransformValueField(
            fieldKey: ValueKey(leftKey),
            value: leftValue,
            decimals: decimals,
            enabled: !widget.readOnly,
            onPreview: onLeftPreview,
            onCommit: onLeftCommit,
          ),
          const _TimelineTransformComma(),
          _TimelineTransformValueField(
            fieldKey: ValueKey(rightKey),
            value: rightValue,
            decimals: decimals,
            enabled: !widget.readOnly,
            onPreview: onRightPreview,
            onCommit: onRightCommit,
          ),
          if (unit != null) _TimelineTransformUnit(unit),
        ],
      ),
    );
  }

  Widget _buildSingleRow(
    ColorScheme colors, {
    required String label,
    required String fieldKey,
    required double value,
    required int decimals,
    required ValueChanged<double> onPreview,
    required ValueChanged<double> onCommit,
    String? unit,
    double? min,
    double? max,
  }) {
    return _buildPropertyRow(
      colors,
      label: label,
      values: Row(
        mainAxisSize: MainAxisSize.min,
        children: [
          _TimelineTransformValueField(
            fieldKey: ValueKey(fieldKey),
            value: value,
            decimals: decimals,
            enabled: !widget.readOnly,
            min: min,
            max: max,
            onPreview: onPreview,
            onCommit: onCommit,
          ),
          if (unit != null) _TimelineTransformUnit(unit),
        ],
      ),
    );
  }

  Widget _buildPropertyRow(
    ColorScheme colors, {
    required String label,
    required Widget values,
    Widget? leadingControl,
  }) {
    return SizedBox(
      height: 19,
      child: Row(
        children: [
          SizedBox(width: widget.leadingWidth + 16),
          SvgPicture.asset(
            CustomIcon.stopwatch,
            width: 12,
            height: 12,
            colorFilter: ColorFilter.mode(
              colors.mutedForeground.withValues(alpha: 0.62),
              BlendMode.srcIn,
            ),
          ),
          const SizedBox(width: 5),
          SizedBox(
            width: 76,
            child: Text(label).xSmall.singleLine.ellipsis.foreground,
          ),
          SizedBox(width: 14, child: leadingControl ?? const SizedBox.shrink()),
          values,
        ],
      ),
    );
  }

  Widget _buildScaleLinkButton(ColorScheme colors) {
    return GestureDetector(
      key: ValueKey('timeline-layer-${widget.layer.id}-scale-link'),
      behavior: HitTestBehavior.opaque,
      onTap: widget.readOnly
          ? null
          : () => setState(() => _scaleLinked = !_scaleLinked),
      child: Center(
        child: Icon(
          _scaleLinked ? LucideIcons.link : LucideIcons.unlink,
          size: 11,
          color: _scaleLinked
              ? colors.editorValueText
              : colors.mutedForeground.withValues(alpha: 0.7),
        ),
      ),
    );
  }

  void _applyScaleX(double nextScaleX, {bool commit = true}) {
    var next = _copyDraft(scaleX: nextScaleX);
    if (_scaleLinked) {
      final ratio = _scaleRatio();
      next = _copyProperties(next, scaleY: nextScaleX * ratio);
    }
    _apply(next, commit: commit);
  }

  void _applyScaleY(double nextScaleY, {bool commit = true}) {
    var next = _copyDraft(scaleY: nextScaleY);
    if (_scaleLinked) {
      final ratio = _scaleRatio();
      next = _copyProperties(
        next,
        scaleX: ratio.abs() <= 0.000001 ? nextScaleY : nextScaleY / ratio,
      );
    }
    _apply(next, commit: commit);
  }

  double _scaleRatio() {
    if (_draft.scaleX.abs() <= 0.000001) {
      return 1;
    }
    return _draft.scaleY / _draft.scaleX;
  }

  void _apply(TimelineLayerProperties next, {bool commit = true}) {
    if (next == _draft) {
      if (commit && _hasLocalDraft) {
        widget.onCommit(next);
      }
      return;
    }
    setState(() {
      _draft = next;
      _hasLocalDraft = true;
    });
    if (commit) {
      widget.onCommit(next);
    } else {
      widget.onPreview(next);
    }
  }

  TimelineLayerProperties _copyDraft({
    double? anchorX,
    double? anchorY,
    double? positionX,
    double? positionY,
    double? scaleX,
    double? scaleY,
    double? rotationDegrees,
    double? opacity,
  }) {
    return _copyProperties(
      _draft,
      anchorX: anchorX,
      anchorY: anchorY,
      positionX: positionX,
      positionY: positionY,
      scaleX: scaleX,
      scaleY: scaleY,
      rotationDegrees: rotationDegrees,
      opacity: opacity,
    );
  }

  TimelineLayerProperties _copyProperties(
    TimelineLayerProperties base, {
    double? anchorX,
    double? anchorY,
    double? positionX,
    double? positionY,
    double? scaleX,
    double? scaleY,
    double? rotationDegrees,
    double? opacity,
  }) {
    return TimelineLayerProperties(
      anchorX: anchorX ?? base.anchorX,
      anchorY: anchorY ?? base.anchorY,
      positionX: positionX ?? base.positionX,
      positionY: positionY ?? base.positionY,
      scaleX: scaleX ?? base.scaleX,
      scaleY: scaleY ?? base.scaleY,
      rotationDegrees: rotationDegrees ?? base.rotationDegrees,
      opacity: opacity ?? base.opacity,
    );
  }
}

class _TimelineTransformValueField extends StatefulWidget {
  const _TimelineTransformValueField({
    required this.fieldKey,
    required this.value,
    required this.decimals,
    required this.enabled,
    required this.onPreview,
    required this.onCommit,
    this.min,
    this.max,
  });

  final Key fieldKey;
  final double value;
  final int decimals;
  final bool enabled;
  final double? min;
  final double? max;
  final ValueChanged<double> onPreview;
  final ValueChanged<double> onCommit;

  @override
  State<_TimelineTransformValueField> createState() =>
      _TimelineTransformValueFieldState();
}

class _TimelineTransformValueFieldState
    extends State<_TimelineTransformValueField> {
  late final TextEditingController _controller;

  @override
  void initState() {
    super.initState();
    _controller = TextEditingController(text: _format(widget.value));
  }

  @override
  void didUpdateWidget(covariant _TimelineTransformValueField oldWidget) {
    super.didUpdateWidget(oldWidget);
    if ((oldWidget.value - widget.value).abs() > 0.000001 &&
        _controller.text != _format(widget.value)) {
      _controller.text = _format(widget.value);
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
    return SizedBox(
      width: 38,
      child: DragInputField(
        fieldKey: widget.fieldKey,
        controller: _controller,
        enabled: widget.enabled,
        min: widget.min,
        max: widget.max,
        step: 1,
        wholeNumbers: widget.decimals == 0,
        decimalPlaces: widget.decimals,
        trimTrailingZeros: false,
        filled: true,
        border: Border.all(color: colors.primary),
        borderRadius: BorderRadius.circular(AppDims.radiusSm),
        padding: const EdgeInsets.fromLTRB(1, 1, 1, 2),
        style: TextStyle(color: colors.foreground, fontSize: 11),
        textAlign: TextAlign.left,
        onChanged: (text) => _apply(text, commit: false),
        onSubmitted: (text) => _apply(text, commit: true),
        inlineEditing: true,
      ),
    );
  }

  void _apply(String text, {required bool commit}) {
    final parsed = double.tryParse(text.trim());
    if (parsed == null) {
      if (commit) {
        _controller.text = _format(widget.value);
      }
      return;
    }
    final min = widget.min;
    final max = widget.max;
    final clamped = parsed
        .clamp(min ?? double.negativeInfinity, max ?? double.infinity)
        .toDouble();
    if (commit) {
      _controller.text = _format(clamped);
      widget.onCommit(clamped);
    } else {
      widget.onPreview(clamped);
    }
  }

  String _format(double value) => value.toStringAsFixed(widget.decimals);
}

class _TimelineTransformComma extends StatelessWidget {
  const _TimelineTransformComma();

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return SizedBox(
      width: 6,
      child: Align(
        alignment: Alignment.centerLeft,
        child: Text(
          ',',
          style: TextStyle(
            color: colors.mutedForeground,
            fontSize: 11,
            height: 1,
          ),
        ),
      ),
    );
  }
}

class _TimelineTransformUnit extends StatelessWidget {
  const _TimelineTransformUnit(this.unit);

  final String unit;

  @override
  Widget build(BuildContext context) {
    return SizedBox(
      width: 11,
      child: Align(
        alignment: Alignment.centerLeft,
        child: Text(unit).xSmall.foreground,
      ),
    );
  }
}

bool _isSecondaryPointerDown(PointerDownEvent event) =>
    (event.buttons & kSecondaryMouseButton) != 0;

bool _isShiftPressed() {
  final keys = HardwareKeyboard.instance.logicalKeysPressed;
  return keys.contains(LogicalKeyboardKey.shiftLeft) ||
      keys.contains(LogicalKeyboardKey.shiftRight);
}

bool _isControlPressed() {
  final keys = HardwareKeyboard.instance.logicalKeysPressed;
  return keys.contains(LogicalKeyboardKey.controlLeft) ||
      keys.contains(LogicalKeyboardKey.controlRight);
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
          height: _timelineLayerDropSlotHeight,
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
    final slotWidth = width > _timelineLayerIconButtonGap
        ? width - _timelineLayerIconButtonGap
        : width;
    return GestureDetector(
      behavior: HitTestBehavior.opaque,
      onTap: enabled ? onTap : () {},
      child: Center(
        child: EditorIconSlot(
          width: slotWidth,
          child: enabled ? child : Opacity(opacity: 0.55, child: child),
        ),
      ),
    );
  }
}

class _TimelineHeaderSeparator extends StatelessWidget {
  const _TimelineHeaderSeparator();

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return SizedBox(
      width: 1,
      child: ColoredBox(color: colors.mutedForeground.withValues(alpha: 0.48)),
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
      child: widgets.Listener(
        behavior: HitTestBehavior.opaque,
        onPointerMove: (event) {
          if (event.buttons != 0) {
            onDragDelta(event.delta.dx);
          }
        },
        child: SizedBox(
          width: _timelineColumnResizeHandleWidth,
          child: Align(
            alignment: Alignment.centerRight,
            child: SizedBox(
              width: 1,
              height: _timelineLayerHeaderSeparatorHeight,
              child: ColoredBox(
                color: colors.mutedForeground.withValues(alpha: 0.48),
              ),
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

class _VisibleTimelineLayer {
  const _VisibleTimelineLayer({
    required this.layer,
    required this.visualIndex,
    required this.displayOrder,
  });

  final EngineLayerSnapshot layer;
  final int visualIndex;
  final int displayOrder;
}

List<_VisibleTimelineLayer> _visibleLayerRows({
  required List<EngineLayerSnapshot> visualLayers,
  required String searchQuery,
}) {
  final normalizedQuery = searchQuery.trim().toLowerCase();
  final rows = <_VisibleTimelineLayer>[];
  for (var visualIndex = 0; visualIndex < visualLayers.length; visualIndex++) {
    final layer = visualLayers[visualIndex];
    final displayOrder = visualIndex + 1;
    if (normalizedQuery.isNotEmpty &&
        !layer.name.toLowerCase().contains(normalizedQuery) &&
        !layer.id.toString().contains(normalizedQuery) &&
        !displayOrder.toString().contains(normalizedQuery)) {
      continue;
    }
    rows.add(
      _VisibleTimelineLayer(
        layer: layer,
        visualIndex: visualIndex,
        displayOrder: displayOrder,
      ),
    );
  }
  return rows;
}

int _nativeInsertionIndexForVisualDrop(int visualIndex, int layerCount) {
  return (layerCount - visualIndex).clamp(0, layerCount);
}

Color _colorFromArgb(int argb) {
  return Color(argb);
}

String _layerKindLabel(EngineLayerKind kind) {
  return switch (kind) {
    EngineLayerKind.raster => 'Normal',
    EngineLayerKind.image => 'Image',
    EngineLayerKind.video => 'Video',
    EngineLayerKind.text => 'Text',
    EngineLayerKind.shape => 'Shape',
    EngineLayerKind.adjustment => 'Adjust',
    EngineLayerKind.audio => 'Audio',
    EngineLayerKind.composition => 'Comp',
  };
}

double _timelineLayerOccupiedHeight(int layerCount, int expandedCount) {
  if (layerCount <= 0) {
    return 1;
  }
  return layerCount *
          (AppDims.timelineTrackRowHeight + _timelineLayerDropSlotHeight) +
      (expandedCount * _timelineLayerPropertiesExpandedHeight);
}

double _timelineLayerTailHeight({
  required int layerCount,
  required int expandedCount,
  required double viewportHeight,
}) {
  final remainingHeight =
      viewportHeight - _timelineLayerOccupiedHeight(layerCount, expandedCount);
  return remainingHeight > 0 ? remainingHeight : 0;
}

bool _needsTimelineLayerVerticalScroll({
  required int layerCount,
  required int expandedCount,
  required double viewportHeight,
}) {
  return _timelineLayerOccupiedHeight(layerCount, expandedCount) >
      viewportHeight;
}
