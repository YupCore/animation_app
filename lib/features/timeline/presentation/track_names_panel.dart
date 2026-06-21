import 'dart:async';

import 'package:flutter/foundation.dart' show ValueListenable, ValueNotifier;
import 'package:flutter/rendering.dart' show ScrollCacheExtent;
import 'package:animation_app/features/editor_shell/application/editor_preferences_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_preferences_models.dart';
import 'package:animation_app/features/right_panel/application/media_panel_controller.dart';
import 'package:animation_app/features/right_panel/presentation/right_media_panel.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/application/timeline_selection_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_selection_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/shared/engine/engine_effect_animation.dart';
import 'package:animation_app/shared/engine/engine_effect_parameter_utils.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/theme/icons.dart';
import 'package:animation_app/shared/ui/animated_property_editor.dart';
import 'package:animation_app/shared/ui/effect_parameter_value_editor.dart';
import 'package:animation_app/shared/ui/audio_layer_editor.dart';
import 'package:animation_app/shared/ui/app_tooltip.dart';
import 'package:animation_app/shared/ui/editor_icon_slot.dart';
import 'package:animation_app/shared/ui/layer_transform_editor.dart';
import 'package:flutter/gestures.dart';
import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart' as widgets;
import 'package:flutter_svg/flutter_svg.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

// MASK SYSTEM SEAM — Flutter timeline row owner.
// Phase 7 surfaces single-mask state under each target layer row and any
// "acting as mask source" indicator on the source layer. Phase 10 lifts
// the row UI to a real ordered mask-stack editor. Read state comes from
// `EngineLayerSnapshot` summary fields populated at the snapshot seam in
// `EngineCore/src/project/renderer_project_session_snapshot.cpp` — do not
// add ad hoc platform-channel calls from this file.
// See docs/mask_system_phase1_seams.md.

const double _timelineLayerNameInputMinWidth = 72;
const double _timelineLayerNameInputHeight = AppDims.timelineTrackRowHeight - 2;
const double _timelineColumnMaxWidth = 220;
const double _timelineIconColumnMinWidth = 24;
const double _timelineLabelColumnMinWidth = 44;
const double _timelineLabelCellGap = 4;
const double _timelineOrderColumnMinWidth = 24;
const double _timelineNameColumnMinWidth = 124;
const double _timelineFxColumnMinWidth = 28;
const double _timelineModeColumnMinWidth = AppDims.timelineBlendModeWidth;
const double _timelineParentColumnMinWidth = 72;
const double _timelineVerticalScrollbarGutterWidth = 14;
const double _timelineLayerIconSlotSize = 18;
const double _timelineLayerLabelSwatchInset = 1;
const double _timelineLayerHeaderSeparatorInset = 3;
const double _timelineColumnResizeHandleWidth = 10;
const double _timelineLayerSearchHeight = 20;
const Color _timelineReorderAccent = Color(0xFF2F8CFF);
EngineLayerSnapshot? _timelineLayerById(
  Iterable<EngineLayerSnapshot> layers,
  int layerId,
) {
  for (final layer in layers) {
    if (layer.id == layerId) {
      return layer;
    }
  }
  return null;
}

EngineLayerMaskStackSnapshot? _timelineMaskStackOrNull(
  EngineLayerSnapshot targetLayer,
  Map<int, EngineLayerMaskStackSnapshot> maskStacksByTargetLayerId,
) {
  return maskStacksByTargetLayerId[targetLayer.id];
}

class _TimelineMaskAssignCandidate {
  const _TimelineMaskAssignCandidate({
    required this.sourceLayer,
    required this.canAssign,
    required this.message,
  });

  final EngineLayerSnapshot? sourceLayer;
  final bool canAssign;
  final String message;
}

_TimelineMaskAssignCandidate _resolveTimelineMaskAssignCandidate({
  required EngineLayerSnapshot targetLayer,
  required TimelinePanelState state,
}) {
  final selectedCandidates = [
    for (final selectedLayerId in state.selectedLayerIds)
      if (selectedLayerId != targetLayer.id)
        _timelineLayerById(state.layers, selectedLayerId),
  ].whereType<EngineLayerSnapshot>().toList(growable: false);
  if (selectedCandidates.isEmpty) {
    return const _TimelineMaskAssignCandidate(
      sourceLayer: null,
      canAssign: false,
      message: 'Select one raster layer, then open Mask on the target layer.',
    );
  }
  if (selectedCandidates.length > 1) {
    return const _TimelineMaskAssignCandidate(
      sourceLayer: null,
      canAssign: false,
      message: 'Select exactly one source layer besides the target layer.',
    );
  }
  final sourceLayer = selectedCandidates.single;
  if (sourceLayer.compositionId != targetLayer.compositionId) {
    return _TimelineMaskAssignCandidate(
      sourceLayer: sourceLayer,
      canAssign: false,
      message: 'Source and target must live in the same composition.',
    );
  }
  if (sourceLayer.kind != EngineLayerKind.raster) {
    return _TimelineMaskAssignCandidate(
      sourceLayer: sourceLayer,
      canAssign: false,
      message: '${sourceLayer.name} is not a raster layer.',
    );
  }
  if (_timelineMaskSourceWouldCycle(
    targetLayer: targetLayer,
    sourceLayer: sourceLayer,
    maskStacksByTargetLayerId: state.maskStacksByTargetLayerId,
  )) {
    return _TimelineMaskAssignCandidate(
      sourceLayer: sourceLayer,
      canAssign: false,
      message: '${sourceLayer.name} would create a cyclic mask reference.',
    );
  }
  if (sourceLayer.isMaskSource &&
      sourceLayer.maskTargetLayerId != targetLayer.id) {
    final currentTarget = _timelineLayerById(
      state.layers,
      sourceLayer.maskTargetLayerId,
    );
    return _TimelineMaskAssignCandidate(
      sourceLayer: sourceLayer,
      canAssign: false,
      message:
          '${sourceLayer.name} already masks '
          '${currentTarget?.name ?? 'another layer'}.',
    );
  }
  if (timelineLayerIsEditLocked(state, sourceLayer)) {
    return _TimelineMaskAssignCandidate(
      sourceLayer: sourceLayer,
      canAssign: false,
      message: '${sourceLayer.name} is locked.',
    );
  }
  return _TimelineMaskAssignCandidate(
    sourceLayer: sourceLayer,
    canAssign: true,
    message: 'Use ${sourceLayer.name} as the source layer.',
  );
}

bool _timelineMaskSourceWouldCycle({
  required EngineLayerSnapshot targetLayer,
  required EngineLayerSnapshot sourceLayer,
  required Map<int, EngineLayerMaskStackSnapshot> maskStacksByTargetLayerId,
}) {
  final pending = <int>[sourceLayer.id];
  final visited = <int>{};
  while (pending.isNotEmpty) {
    final layerId = pending.removeLast();
    if (layerId == targetLayer.id) {
      return true;
    }
    if (!visited.add(layerId)) {
      continue;
    }
    final stack = maskStacksByTargetLayerId[layerId];
    if (stack == null) {
      continue;
    }
    for (final slot in stack.slots) {
      pending.add(slot.sourceLayerId);
    }
  }
  return false;
}

bool _timelinePropertySelectedInPanel({
  required TimelineViewMode viewMode,
  required TimelineSelectionState selectionState,
  required int layerId,
  required TimelineAnimatedPropertyId propertyId,
}) {
  if (viewMode == TimelineViewMode.graphEditor) {
    return selectionState.selectedProperties.contains(
      TimelineAnimatedPropertySelection(
        layerId: layerId,
        propertyId: propertyId,
      ),
    );
  }
  return selectionState.primaryProperty?.layerId == layerId &&
      selectionState.primaryProperty?.propertyId == propertyId;
}

bool _timelinePropertyMultiSelectModifierPressed(TimelineViewMode viewMode) {
  if (viewMode != TimelineViewMode.graphEditor) {
    return false;
  }
  final keys = HardwareKeyboard.instance.logicalKeysPressed;
  return keys.contains(LogicalKeyboardKey.controlLeft) ||
      keys.contains(LogicalKeyboardKey.controlRight) ||
      keys.contains(LogicalKeyboardKey.metaLeft) ||
      keys.contains(LogicalKeyboardKey.metaRight);
}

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
    this.searchController,
    this.searchQueryListenable,
    this.onSearchChanged,
    this.onClearSearch,
    this.onPointerSignal,
    super.key,
  });

  final ScrollController? verticalScrollController;
  final widgets.TextEditingController? searchController;
  final ValueListenable<String>? searchQueryListenable;
  final ValueChanged<String>? onSearchChanged;
  final VoidCallback? onClearSearch;
  final void Function(PointerSignalEvent event)? onPointerSignal;

  @override
  widgets.State<TrackNamesPanel> createState() => _TrackNamesPanelState();
}

class _TrackNamesPanelState extends widgets.State<TrackNamesPanel> {
  widgets.TextEditingController? _fallbackSearchController;
  ValueNotifier<String>? _fallbackSearchQuery;

  widgets.TextEditingController get _searchController =>
      widget.searchController ??
      (_fallbackSearchController ??= widgets.TextEditingController());

  ValueListenable<String> get _searchQueryListenable =>
      widget.searchQueryListenable ??
      (_fallbackSearchQuery ??= ValueNotifier<String>(''));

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
          ValueListenableBuilder<String>(
            valueListenable: _searchQueryListenable,
            builder: (context, searchQuery, _) => _TimelineLayerTopBar(
              searchController: _searchController,
              searchQuery: searchQuery,
              onSearchChanged: widget.onSearchChanged ?? _handleSearchChanged,
              onClearSearch: widget.onClearSearch ?? _clearSearch,
            ),
          ),
          const SizedBox(
            key: ValueKey('timeline-layer-ruler-spacer'),
            height: AppDims.timelineTimecodeHeight,
          ),
          Expanded(
            child: ValueListenableBuilder<String>(
              valueListenable: _searchQueryListenable,
              builder: (context, searchQuery, _) => _TimelineLayerTable(
                verticalScrollController: widget.verticalScrollController,
                searchQuery: searchQuery,
                onPointerSignal: widget.onPointerSignal,
              ),
            ),
          ),
        ],
      ),
    );
  }

  @override
  void dispose() {
    _fallbackSearchController?.dispose();
    _fallbackSearchQuery?.dispose();
    super.dispose();
  }

  void _handleSearchChanged(String value) {
    final query = _fallbackSearchQuery;
    if (query == null || query.value == value) {
      return;
    }
    query.value = value;
  }

  void _clearSearch() {
    _searchController.clear();
    final query = _fallbackSearchQuery;
    if (query == null || query.value.isEmpty) {
      return;
    }
    query.value = '';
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
  final double _lockWidth = 24;
  double _labelWidth = 44;
  double _orderWidth = 28;
  double _nameWidth = 176;
  double _fxWidth = 28;
  double _modeWidth = AppDims.timelineBlendModeWidth;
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
    final expandedTransformLayerIds = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.expandedTransformLayerIds,
      ),
    );
    final expandedEffectLayerIds = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.expandedEffectLayerIds,
      ),
    );
    final expandedMaskLayerIds = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.expandedMaskLayerIds,
      ),
    );
    final expandedEffectInstanceKeys = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.expandedEffectInstanceKeys,
      ),
    );
    final collapsedMaskSlotKeys = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.collapsedMaskSlotKeys,
      ),
    );
    final maskStacksByTargetLayerId = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.maskStacksByTargetLayerId,
      ),
    );
    final animatedPropertyGroupsByLayerId = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.animatedPropertyGroupsByLayerId,
      ),
    );
    final effectStacksByLayerId = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.effectStacksByLayerId,
      ),
    );
    final effectPackagesById = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => state.effectPackagesById,
      ),
    );
    final visibleRows = timelineVisibleRows(
      layers: layers,
      expandedLayerIds: expandedLayerIds,
      expandedTransformLayerIds: expandedTransformLayerIds,
      expandedEffectLayerIds: expandedEffectLayerIds,
      expandedMaskLayerIds: expandedMaskLayerIds,
      expandedEffectInstanceKeys: expandedEffectInstanceKeys,
      collapsedMaskSlotKeys: collapsedMaskSlotKeys,
      searchQuery: widget.searchQuery,
      groupsByLayerId: animatedPropertyGroupsByLayerId,
      maskStacksByTargetLayerId: maskStacksByTargetLayerId,
      effectStacksByLayerId: effectStacksByLayerId,
      effectPackagesById: effectPackagesById,
    );
    final layerRows = [
      for (final row in visibleRows)
        if (row.isLayerRow) row,
    ];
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
        return LayoutBuilder(
          builder: (context, outerConstraints) {
            final minimumTableWidth = baseWidths.total;
            final trailingFill = outerConstraints.maxWidth > minimumTableWidth
                ? outerConstraints.maxWidth - minimumTableWidth
                : 0.0;
            return LayoutBuilder(
              builder: (context, innerConstraints) {
                final viewportHeight =
                    innerConstraints.maxHeight -
                    AppDims.timelineTrackHeaderHeight;
                final needsVerticalScroll =
                    timelineProjectedListHeight(visibleRows) > viewportHeight;
                final scrollbarGutter = needsVerticalScroll
                    ? _timelineVerticalScrollbarGutterWidth
                    : 0.0;
                final tableWidth =
                    minimumTableWidth + trailingFill + scrollbarGutter;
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
                final layerScrollView = widgets.ScrollConfiguration(
                  behavior: widgets.ScrollConfiguration.of(
                    context,
                  ).copyWith(scrollbars: false),
                  child: widgets.CustomScrollView(
                    key: const ValueKey('timeline-layer-name-v-scroll'),
                    controller: _verticalScrollController,
                    scrollCacheExtent: ScrollCacheExtent.pixels(
                      timelineExpandedLayerSectionExtent *
                          timelineVerticalOverscanRows,
                    ),
                    slivers: [
                      if (layers.isEmpty)
                        const widgets.SliverFillRemaining(
                          hasScrollBody: false,
                          child: _TimelineEmptyLayerArea(),
                        )
                      else if (layerRows.isEmpty)
                        widgets.SliverFillRemaining(
                          hasScrollBody: false,
                          child: _TimelineNoLayerSearchResults(
                            query: widget.searchQuery,
                          ),
                        )
                      else ...[
                        widgets.SliverList(
                          delegate: widgets.SliverChildBuilderDelegate(
                            (context, index) {
                              final row = layerRows[index];
                              final rowWidget = _TimelineLayerTableRow(
                                key: ValueKey(
                                  'timeline-layer-table-row-${row.layer.compositionId}-${row.layer.id}',
                                ),
                                layer: row.layer,
                                displayOrder: row.displayOrder,
                                widths: widths,
                                tableWidth: tableWidth,
                                transformExpanded: expandedTransformLayerIds
                                    .contains(row.layer.id),
                                effectsExpanded: expandedEffectLayerIds
                                    .contains(row.layer.id),
                                masksExpanded: expandedMaskLayerIds.contains(
                                  row.layer.id,
                                ),
                              );
                              return Column(
                                key: ValueKey<int>(row.layer.id),
                                crossAxisAlignment: CrossAxisAlignment.stretch,
                                children: [
                                  if (searchActive)
                                    rowWidget
                                  else
                                    _TimelineLayerDropTarget(
                                      key: ValueKey(
                                        'timeline-layer-drop-target-${row.layer.compositionId}-${row.layer.id}',
                                      ),
                                      visualIndex: row.visualIndex,
                                      targetIndexBefore: row.targetIndexBefore,
                                      targetIndexAfter: row.targetIndexAfter,
                                      child: rowWidget,
                                    ),
                                  if (!searchActive &&
                                      index != layerRows.length - 1)
                                    _TimelineLayerDropSlot(
                                      targetIndex:
                                          timelineNativeInsertionIndexForVisualDrop(
                                            row.visualIndex + 1,
                                            layers.length,
                                          ),
                                    ),
                                ],
                              );
                            },
                            childCount: layerRows.length,
                            findChildIndexCallback: (key) {
                              if (key is! ValueKey<int>) {
                                return null;
                              }
                              for (
                                var index = 0;
                                index < layerRows.length;
                                index += 1
                              ) {
                                if (layerRows[index].layer.id == key.value) {
                                  return index;
                                }
                              }
                              return null;
                            },
                          ),
                        ),
                        widgets.SliverFillRemaining(
                          hasScrollBody: false,
                          child: searchActive
                              ? const _TimelineEmptyLayerArea()
                              : _TimelineLayerTailDropTarget(
                                  targetIndex:
                                      timelineNativeInsertionIndexForVisualDrop(
                                        layerRows.length,
                                        layers.length,
                                      ),
                                  child: const _TimelineEmptyLayerArea(),
                                ),
                        ),
                      ],
                    ],
                  ),
                );
                final layerBody = needsVerticalScroll
                    ? widgets.RawScrollbar(
                        key: const ValueKey('timeline-layer-name-v-scrollbar'),
                        controller: _verticalScrollController,
                        thumbVisibility: true,
                        thickness: 6,
                        radius: const Radius.circular(3),
                        child: layerScrollView,
                      )
                    : layerScrollView;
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
                                _visibilityWidth = (_visibilityWidth + delta)
                                    .clamp(
                                      _timelineIconColumnMinWidth,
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
                            child: Listener(
                              behavior: HitTestBehavior.translucent,
                              onPointerSignal: widget.onPointerSignal,
                              child: _TimelineMediaDropTarget(child: layerBody),
                            ),
                          ),
                        ],
                      ),
                    ),
                  ),
                );
              },
            );
          },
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
            child: const SizedBox.shrink(),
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
            alignment: Alignment.centerLeft,
            child: Padding(
              padding: const EdgeInsets.only(left: 8, right: 8),
              child: const Text('Mode').xSmall.singleLine.ellipsis.foreground,
            ),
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
    subMenu: [
      MenuButton(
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
        child: const Text('Paint Layer'),
      ),
      MenuButton(
        enabled: enabled,
        onPressed: enabled
            ? (context) {
                unawaited(
                  ref
                      .read(timelinePanelControllerProvider.notifier)
                      .createAdjustmentLayerAndEditName(),
                );
              }
            : null,
        child: const Text('Adjustment Layer'),
      ),
      MenuButton(
        enabled: enabled,
        onPressed: enabled
            ? (context) {
                unawaited(
                  ref
                      .read(timelinePanelControllerProvider.notifier)
                      .createSolidLayerAndOpenSettings(),
                );
              }
            : null,
        child: const Text('Solid Layer'),
      ),
    ],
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

class _TimelineLayerLabelButton extends ConsumerStatefulWidget {
  const _TimelineLayerLabelButton({
    required this.layer,
    required this.resolvedLabel,
  });

  final EngineLayerSnapshot layer;
  final ResolvedEditorLabel resolvedLabel;

  @override
  ConsumerState<_TimelineLayerLabelButton> createState() =>
      _TimelineLayerLabelButtonState();
}

class _TimelineLayerLabelButtonState
    extends ConsumerState<_TimelineLayerLabelButton> {
  bool _hovered = false;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final resolvedLabel = widget.resolvedLabel;
    final swatchColor = resolvedLabel.hasLabel
        ? _colorFromArgb(resolvedLabel.colorArgb)
        : colors.muted.withValues(alpha: 0.36);
    final slotInset = _timelineLayerLabelSwatchInset;
    final slotSize = _timelineLayerIconSlotSize;
    return MouseRegion(
      onEnter: (_) {
        if (!_hovered) {
          setState(() => _hovered = true);
        }
      },
      onExit: (_) {
        if (_hovered) {
          setState(() => _hovered = false);
        }
      },
      child: GestureDetector(
        key: ValueKey('timeline-layer-label-button-${widget.layer.id}'),
        behavior: HitTestBehavior.opaque,
        onTap: () => _openLabelPicker(context),
        child: Center(
          child: AppTooltip(
            message: resolvedLabel.hasLabel
                ? resolvedLabel.missing
                      ? '${resolvedLabel.name} (missing)'
                      : resolvedLabel.name
                : EditorPreferences.noneLabelName,
            child: EditorIconSlot(
              width: slotSize,
              height: slotSize,
              borderRadius: BorderRadius.circular(AppDims.radiusSm),
              child: Padding(
                padding: EdgeInsets.all(slotInset),
                child: Container(
                  width: slotSize - slotInset * 2,
                  height: slotSize - slotInset * 2,
                  decoration: BoxDecoration(
                    color: swatchColor,
                    border: Border.all(
                      width: resolvedLabel.missing ? 1 : 0.5,
                      color: resolvedLabel.missing
                          ? colors.destructive
                          : colors.foreground.withValues(
                              alpha: _hovered ? 0.35 : 0.18,
                            ),
                    ),
                    borderRadius: BorderRadius.circular(1.5),
                  ),
                  child: resolvedLabel.hasLabel
                      ? const SizedBox.shrink()
                      : Center(
                          child: SizedBox(
                            width: 4,
                            height: 4,
                            child: DecoratedBox(
                              decoration: BoxDecoration(
                                color: colors.mutedForeground.withValues(
                                  alpha: 0.6,
                                ),
                                shape: BoxShape.circle,
                              ),
                            ),
                          ),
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
        builder: (_) => _TimelineLabelPicker(layer: widget.layer),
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

class _TimelineMediaDropTarget extends ConsumerStatefulWidget {
  const _TimelineMediaDropTarget({required this.child});

  final Widget child;

  @override
  ConsumerState<_TimelineMediaDropTarget> createState() =>
      _TimelineMediaDropTargetState();
}

class _TimelineMediaDropTargetState
    extends ConsumerState<_TimelineMediaDropTarget> {
  bool _hovered = false;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return DragTarget<Object>(
      onWillAcceptWithDetails: (details) {
        final data = details.data;
        if (data is EngineCompositionSnapshot) {
          final canDrop = ref
              .read(timelinePanelControllerProvider.notifier)
              .canCreateCompositionLayerFromMedia(data.id);
          if (canDrop && !_hovered) {
            setState(() => _hovered = true);
          }
          return canDrop;
        }
        if (data is MediaDragPayload) {
          final canDrop = ref
              .read(mediaImportControllerProvider.notifier)
              .canCreateMediaLayerFromImport();
          if (canDrop && !_hovered) {
            setState(() => _hovered = true);
          }
          return canDrop;
        }
        return false;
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
        final data = details.data;
        if (data is EngineCompositionSnapshot) {
          unawaited(
            ref
                .read(timelinePanelControllerProvider.notifier)
                .createCompositionLayerFromMedia(data.id),
          );
        } else if (data is MediaDragPayload) {
          unawaited(
            ref
                .read(mediaImportControllerProvider.notifier)
                .placeImportedMediaAtActiveFrame(imported: data.imported),
          );
        }
      },
      builder: (context, candidates, rejects) {
        return DecoratedBox(
          decoration: BoxDecoration(
            border: Border.all(
              color: _hovered
                  ? colors.primary.withValues(alpha: 0.78)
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
    required this.transformExpanded,
    required this.effectsExpanded,
    required this.masksExpanded,
    super.key,
  });

  final EngineLayerSnapshot layer;
  final int displayOrder;
  final _TimelineLayerColumnWidths widths;
  final double tableWidth;
  final bool transformExpanded;
  final bool effectsExpanded;
  final bool masksExpanded;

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
            if (expanded) ...[
              if (widget.layer.kind == EngineLayerKind.audio) ...[
                if (widget.layer.fxCount > 0)
                  _buildEffectsPanel(
                    colors,
                    effectsExpanded: widget.effectsExpanded,
                  ),
                _buildAudioPanel(
                  colors,
                  audioExpanded: widget.transformExpanded,
                ),
              ] else ...[
                _buildMasksPanel(colors, masksExpanded: widget.masksExpanded),
                if (widget.layer.fxCount > 0)
                  _buildEffectsPanel(
                    colors,
                    effectsExpanded: widget.effectsExpanded,
                  ),
                _buildTransformPanel(
                  colors,
                  transformExpanded: widget.transformExpanded,
                ),
              ],
            ],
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
        if (widget.layer.kind == EngineLayerKind.solid)
          MenuButton(
            onPressed: (context) {
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .openSolidLayerSettingsForExisting(widget.layer.id);
            },
            child: const Text('Solid Color…'),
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
    final editLocked = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => timelineLayerIsEditLocked(state, widget.layer),
      ),
    );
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
                      width: AppDims.timelineIconInner,
                    ),
                  ),
                ),
                SizedBox(
                  key: ValueKey('timeline-layer-cell-sound-${widget.layer.id}'),
                  width: widths.sound,
                  child: _TimelineLayerAudioButton(
                    layerId: widget.layer.id,
                    audioEnabled: widget.layer.audioEnabled,
                    onTap: () {
                      unawaited(
                        ref
                            .read(timelinePanelControllerProvider.notifier)
                            .toggleLayerAudioEnabled(widget.layer),
                      );
                    },
                  ),
                ),
                SizedBox(
                  key: ValueKey('timeline-layer-cell-lock-${widget.layer.id}'),
                  width: widths.lock,
                  child: _TimelineLayerLockButton(
                    layerId: widget.layer.id,
                    editLocked: editLocked,
                    onTap: () {
                      ref
                          .read(timelinePanelControllerProvider.notifier)
                          .toggleLayerSoftLock(widget.layer);
                    },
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
                  child: widget.layer.kind == EngineLayerKind.audio
                      ? const SizedBox.shrink()
                      : _TimelineIconButton(
                          key: ValueKey('timeline-layer-fx-${widget.layer.id}'),
                          enabled: true,
                          onTap: () {},
                          child: SvgPicture.asset(
                            CustomIcon.fx,
                            width: AppDims.timelineIconInner,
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
                  child: widget.layer.kind == EngineLayerKind.audio
                      ? const SizedBox.shrink()
                      : _TimelineLayerBlendModeCell(layer: widget.layer),
                ),
                SizedBox(
                  key: ValueKey(
                    'timeline-layer-cell-parent-${widget.layer.id}',
                  ),
                  width: widths.parent,
                  child: const SizedBox.shrink(),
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

  Widget _buildMasksPanel(ColorScheme colors, {required bool masksExpanded}) {
    final selectionState = ref.watch(timelineSelectionControllerProvider);
    final viewMode = ref.watch(
      timelinePanelControllerProvider.select((state) => state.viewMode),
    );
    final maskUi = ref.watch(
      timelinePanelControllerProvider.select((state) {
        final stack = _timelineMaskStackOrNull(
          widget.layer,
          state.maskStacksByTargetLayerId,
        );
        final slots = stack?.slots ?? const <EngineLayerMaskSlotSnapshot>[];
        final propertyStates =
            <TimelineAnimatedPropertyId, TimelineDerivedPropertyState>{};
        final groups =
            state.animatedPropertyGroupsByLayerId[widget.layer.id] ?? const [];
        for (var slotIndex = 0; slotIndex < slots.length; slotIndex += 1) {
          for (final componentIndex in const [0, 1]) {
            final propertyId = TimelineAnimatedPropertyId.fromLayerMask(
              slotIndex: slotIndex,
              componentIndex: componentIndex,
            );
            propertyStates[propertyId] = timelineDerivedPropertyState(
              groups: groups,
              propertyId: propertyId,
              activeFrame: state.activeFrame,
              selected: _timelinePropertySelectedInPanel(
                viewMode: viewMode,
                selectionState: selectionState,
                layerId: widget.layer.id,
                propertyId: propertyId,
              ),
            );
          }
        }
        return (
          slots,
          {
            for (final slot in slots)
              slot.sourceLayerId: _timelineLayerById(
                state.layers,
                slot.sourceLayerId,
              ),
          },
          _resolveTimelineMaskAssignCandidate(
            targetLayer: widget.layer,
            state: state,
          ),
          timelineLayerIsEditLocked(state, widget.layer),
          propertyStates,
          state.collapsedMaskSlotKeys,
        );
      }),
    );
    final slots = maskUi.$1;
    final sourceLayersById = maskUi.$2;
    final assignCandidate = maskUi.$3;
    final editLocked = maskUi.$4;
    final propertyStates = maskUi.$5;
    final collapsedMaskSlotKeys = maskUi.$6;
    return SizedBox(
      width: widget.tableWidth,
      child: ColoredBox(
        key: ValueKey('timeline-layer-mask-panel-${widget.layer.id}'),
        color: colors.trackItem.withValues(alpha: 0.94),
        child: AnimatedPropertyGroupSection(
          layout: AnimatedPropertyGroupLayout.timelineTree,
          title: 'Masks',
          expanded: masksExpanded,
          headerToggleKey: ValueKey(
            'timeline-layer-mask-expand-${widget.layer.id}',
          ),
          timelineLeadingWidth: _timelineTransformTreeLeadingWidth(
            widget.widths,
          ),
          onToggleExpanded: () {
            ref
                .read(timelinePanelControllerProvider.notifier)
                .toggleLayerMaskExpanded(widget.layer.id);
          },
          children: [
            _TimelineMaskAssignTreeRow(
              key: ValueKey('timeline-layer-mask-assign-${widget.layer.id}'),
              buttonKey: ValueKey(
                'timeline-layer-mask-assign-button-${widget.layer.id}',
              ),
              leadingWidth: _timelineTransformTreeLeadingWidth(widget.widths),
              label: slots.isEmpty
                  ? 'Add Selected Raster'
                  : 'Add Another Selected Raster',
              helperText:
                  assignCandidate.sourceLayer != null &&
                      slots.any(
                        (slot) =>
                            slot.sourceLayerId ==
                            assignCandidate.sourceLayer!.id,
                      )
                  ? 'Already in stack'
                  : assignCandidate.message,
              enabled:
                  !editLocked &&
                  assignCandidate.canAssign &&
                  (assignCandidate.sourceLayer == null ||
                      !slots.any(
                        (slot) =>
                            slot.sourceLayerId ==
                            assignCandidate.sourceLayer!.id,
                      )),
              onPressed: assignCandidate.sourceLayer == null
                  ? null
                  : () {
                      unawaited(
                        ref
                            .read(timelinePanelControllerProvider.notifier)
                            .assignLayerMask(
                              targetLayer: widget.layer,
                              sourceLayer: assignCandidate.sourceLayer!,
                            ),
                      );
                    },
            ),
            for (var slotIndex = 0; slotIndex < slots.length; slotIndex += 1)
              ..._buildMaskSlotRows(
                slot: slots[slotIndex],
                slotIndex: slotIndex,
                slots: slots,
                sourceLayer: sourceLayersById[slots[slotIndex].sourceLayerId],
                editLocked: editLocked,
                viewMode: viewMode,
                propertyStates: propertyStates,
                slotExpanded: !collapsedMaskSlotKeys.contains(
                  '${widget.layer.id}:${slots[slotIndex].slotId}',
                ),
              ),
          ],
        ),
      ),
    );
  }

  List<Widget> _buildMaskSlotRows({
    required EngineLayerMaskSlotSnapshot slot,
    required int slotIndex,
    required List<EngineLayerMaskSlotSnapshot> slots,
    required EngineLayerSnapshot? sourceLayer,
    required bool editLocked,
    required TimelineViewMode viewMode,
    required Map<TimelineAnimatedPropertyId, TimelineDerivedPropertyState>
    propertyStates,
    required bool slotExpanded,
  }) {
    final opacityProperty = TimelineAnimatedPropertyId.fromLayerMask(
      slotIndex: slotIndex,
      componentIndex: 0,
    );
    final featherProperty = TimelineAnimatedPropertyId.fromLayerMask(
      slotIndex: slotIndex,
      componentIndex: 1,
    );
    return [
      _TimelineMaskSlotHeaderRow(
        key: ValueKey(
          'timeline-layer-mask-slot-${widget.layer.id}-${slot.slotId}',
        ),
        leadingWidth: _timelineTransformTreeLeadingWidth(widget.widths),
        label: 'Mask ${slotIndex + 1}',
        sourceName: sourceLayer?.name ?? 'Layer ${slot.sourceLayerId}',
        expanded: slotExpanded,
        mode: slot.effectiveMode,
        inverted: slot.inverted,
        canMutate: !editLocked,
        canMoveUp: slotIndex > 0,
        canMoveDown: slotIndex + 1 < slots.length,
        toggleKey: ValueKey(
          'timeline-layer-mask-slot-expand-${widget.layer.id}-${slot.slotId}',
        ),
        enabledKey: ValueKey(
          'timeline-layer-mask-enabled-${widget.layer.id}-${slot.slotId}',
        ),
        invertedKey: ValueKey(
          'timeline-layer-mask-inverted-${widget.layer.id}-${slot.slotId}',
        ),
        moveUpKey: ValueKey(
          'timeline-layer-mask-move-up-${widget.layer.id}-${slot.slotId}',
        ),
        moveDownKey: ValueKey(
          'timeline-layer-mask-move-down-${widget.layer.id}-${slot.slotId}',
        ),
        removeKey: ValueKey(
          'timeline-layer-mask-remove-${widget.layer.id}-${slot.slotId}',
        ),
        onModeChanged: (mode) {
          unawaited(
            ref
                .read(timelinePanelControllerProvider.notifier)
                .setLayerMaskMode(
                  targetLayer: widget.layer,
                  slotId: slot.slotId,
                  mode: mode,
                ),
          );
        },
        onToggleExpanded: () {
          ref
              .read(timelinePanelControllerProvider.notifier)
              .toggleLayerMaskSlotExpanded(
                layerId: widget.layer.id,
                slotId: slot.slotId,
              );
        },
        onToggleInverted: () {
          unawaited(
            ref
                .read(timelinePanelControllerProvider.notifier)
                .toggleLayerMaskInverted(widget.layer, slotId: slot.slotId),
          );
        },
        onMoveUp: slotIndex > 0
            ? () {
                unawaited(
                  ref
                      .read(timelinePanelControllerProvider.notifier)
                      .reorderLayerMask(
                        targetLayer: widget.layer,
                        slotId: slot.slotId,
                        beforeSlotId: slots[slotIndex - 1].slotId,
                      ),
                );
              }
            : null,
        onMoveDown: slotIndex + 1 < slots.length
            ? () {
                final beforeSlotId = slotIndex + 2 < slots.length
                    ? slots[slotIndex + 2].slotId
                    : 0;
                unawaited(
                  ref
                      .read(timelinePanelControllerProvider.notifier)
                      .reorderLayerMask(
                        targetLayer: widget.layer,
                        slotId: slot.slotId,
                        beforeSlotId: beforeSlotId,
                      ),
                );
              }
            : null,
        onRemove: () {
          unawaited(
            ref
                .read(timelinePanelControllerProvider.notifier)
                .removeLayerMask(widget.layer, slotId: slot.slotId),
          );
        },
      ),
      if (slotExpanded)
        _buildMaskPropertyRow(
          propertyId: opacityProperty,
          slot: slot,
          label: 'Mask Opacity',
          value: slot.opacity,
          decimals: 0,
          percentMode: true,
          minValue: 0,
          maxValue: 1,
          editLocked: editLocked,
          viewMode: viewMode,
          propertyState:
              propertyStates[opacityProperty] ??
              TimelineDerivedPropertyState.empty,
          onCommit: (value) {
            unawaited(
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .setLayerMaskOpacity(
                    targetLayer: widget.layer,
                    slotId: slot.slotId,
                    opacity: value,
                  ),
            );
          },
        ),
      if (slotExpanded)
        _buildMaskPropertyRow(
          propertyId: featherProperty,
          slot: slot,
          label: 'Mask Feather',
          value: slot.featherRadius,
          decimals: 1,
          percentMode: false,
          minValue: 0,
          maxValue: null,
          editLocked: editLocked,
          viewMode: viewMode,
          propertyState:
              propertyStates[featherProperty] ??
              TimelineDerivedPropertyState.empty,
          onCommit: (value) {
            unawaited(
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .setLayerMaskFeather(
                    targetLayer: widget.layer,
                    slotId: slot.slotId,
                    featherRadius: value,
                  ),
            );
          },
        ),
    ];
  }

  Widget _buildMaskPropertyRow({
    required TimelineAnimatedPropertyId propertyId,
    required EngineLayerMaskSlotSnapshot slot,
    required String label,
    required double value,
    required int decimals,
    required bool percentMode,
    required double? minValue,
    required double? maxValue,
    required bool editLocked,
    required TimelineViewMode viewMode,
    required TimelineDerivedPropertyState propertyState,
    required ValueChanged<double> onCommit,
  }) {
    return AnimatedPropertyEditorRow(
      rowKey: ValueKey(
        'timeline-layer-mask-property-${widget.layer.id}-${slot.slotId}-${propertyId.keyName}',
      ),
      layout: AnimatedPropertyGroupLayout.timelineTree,
      timelineLeadingWidth:
          _timelineTransformTreeLeadingWidth(widget.widths) + 32,
      label: label,
      showStopwatch: true,
      propertyState: _animatedPropertyStateFromDerived(propertyState),
      animationActionEnabled: !editLocked,
      keyframeActionEnabled: !editLocked,
      animationButtonKey: ValueKey(
        'timeline-layer-mask-animation-${widget.layer.id}-${slot.slotId}-${propertyId.keyName}',
      ),
      keyframeButtonKey: ValueKey(
        'timeline-layer-mask-keyframe-${widget.layer.id}-${slot.slotId}-${propertyId.keyName}',
      ),
      previousButtonKey: ValueKey(
        'timeline-layer-mask-previous-key-${widget.layer.id}-${slot.slotId}-${propertyId.keyName}',
      ),
      nextButtonKey: ValueKey(
        'timeline-layer-mask-next-key-${widget.layer.id}-${slot.slotId}-${propertyId.keyName}',
      ),
      showKeyframeButton: true,
      onPropertyTap: () => ref
          .read(timelineSelectionControllerProvider.notifier)
          .selectProperty(
            layerId: widget.layer.id,
            propertyId: propertyId,
            toggle: _timelinePropertyMultiSelectModifierPressed(viewMode),
          ),
      onToggleAnimation: editLocked
          ? null
          : () {
              unawaited(
                ref
                    .read(timelinePanelControllerProvider.notifier)
                    .toggleAnimatedPropertyForLayer(
                      layer: widget.layer,
                      propertyId: propertyId,
                    ),
              );
            },
      onToggleKeyframe: editLocked
          ? null
          : () {
              unawaited(
                ref
                    .read(timelinePanelControllerProvider.notifier)
                    .togglePropertyKeyAtCurrentFrame(
                      layer: widget.layer,
                      propertyId: propertyId,
                    ),
              );
            },
      onPreviousKey: () {
        unawaited(
          ref
              .read(timelinePanelControllerProvider.notifier)
              .jumpToPropertyKeyframe(
                layerId: widget.layer.id,
                propertyId: propertyId,
                direction: -1,
              ),
        );
      },
      onNextKey: () {
        unawaited(
          ref
              .read(timelinePanelControllerProvider.notifier)
              .jumpToPropertyKeyframe(
                layerId: widget.layer.id,
                propertyId: propertyId,
                direction: 1,
              ),
        );
      },
      values: SizedBox(
        width: 58,
        child: AnimatedPropertyNumericField(
          model: AnimatedPropertyNumericFieldModel(
            id: 'timeline-layer-mask-field-${widget.layer.id}-${slot.slotId}-${propertyId.keyName}',
            value: value,
            readOnly: editLocked,
            decimals: decimals,
            percentMode: percentMode,
            minValue: minValue,
            maxValue: maxValue,
            onCommit: onCommit,
          ),
        ),
      ),
      leadingControlWidth: 0,
    );
  }

  Widget _buildEffectsPanel(
    ColorScheme colors, {
    required bool effectsExpanded,
  }) {
    final selectionState = ref.watch(timelineSelectionControllerProvider);
    final viewMode = ref.watch(
      timelinePanelControllerProvider.select((state) => state.viewMode),
    );
    final effectUi = ref.watch(
      timelinePanelControllerProvider.select((state) {
        final groups =
            state.animatedPropertyGroupsByLayerId[widget.layer.id] ?? const [];
        final stack = state.effectStacksByLayerId[widget.layer.id];
        final descriptorsByEffectInstanceId =
            <int, List<EngineEffectAnimatedPropertyDescriptor>>{
              for (final effect
                  in stack?.effects ?? const <EngineLayerEffectSnapshot>[])
                effect.effectInstanceId:
                    buildEffectAnimatedPropertyDescriptorsForEffect(
                      effect: effect,
                      package: state.effectPackagesById[effect.effectId],
                    ),
            };
        final descriptors = [
          for (final effectDescriptors in descriptorsByEffectInstanceId.values)
            ...effectDescriptors,
        ];
        return (
          timelineLayerIsEditLocked(state, widget.layer),
          stack,
          state.effectPackagesById,
          descriptorsByEffectInstanceId,
          {
            for (final descriptor in descriptors)
              descriptor.propertyId: timelineDerivedPropertyState(
                groups: groups,
                propertyId: descriptor.propertyId,
                activeFrame: state.activeFrame,
                selected: _timelinePropertySelectedInPanel(
                  viewMode: viewMode,
                  selectionState: selectionState,
                  layerId: widget.layer.id,
                  propertyId: descriptor.propertyId,
                ),
              ),
          },
          state.expandedEffectInstanceKeys,
        );
      }),
    );
    final editLocked = effectUi.$1;
    final stack = effectUi.$2;
    final effectPackagesById = effectUi.$3;
    final descriptorsByEffectInstanceId = effectUi.$4;
    final propertyStates = effectUi.$5;
    final expandedEffectInstanceKeys = effectUi.$6;
    return SizedBox(
      width: widget.tableWidth,
      child: ColoredBox(
        key: ValueKey('timeline-layer-effects-panel-${widget.layer.id}'),
        color: colors.trackItem.withValues(alpha: 0.94),
        child: AnimatedPropertyGroupSection(
          layout: AnimatedPropertyGroupLayout.timelineTree,
          title: 'Effects',
          expanded: effectsExpanded,
          headerToggleKey: ValueKey(
            'timeline-layer-effects-expand-${widget.layer.id}',
          ),
          timelineLeadingWidth: _timelineTransformTreeLeadingWidth(
            widget.widths,
          ),
          onToggleExpanded: () {
            ref
                .read(timelinePanelControllerProvider.notifier)
                .toggleLayerEffectExpanded(widget.layer.id);
          },
          children: [
            for (final effect
                in stack?.effects ?? const <EngineLayerEffectSnapshot>[])
              ..._buildEffectRows(
                effect: effect,
                package: effectPackagesById[effect.effectId],
                descriptors:
                    descriptorsByEffectInstanceId[effect.effectInstanceId] ??
                    const <EngineEffectAnimatedPropertyDescriptor>[],
                effectExpanded: expandedEffectInstanceKeys.contains(
                  _timelineEffectInstanceTreeKey(
                    widget.layer.id,
                    effect.effectInstanceId,
                  ),
                ),
                editLocked: editLocked,
                viewMode: viewMode,
                propertyStates: propertyStates,
              ),
          ],
        ),
      ),
    );
  }

  List<Widget> _buildEffectRows({
    required EngineLayerEffectSnapshot effect,
    required EngineEffectPackageInfo? package,
    required List<EngineEffectAnimatedPropertyDescriptor> descriptors,
    required bool effectExpanded,
    required bool editLocked,
    required TimelineViewMode viewMode,
    required Map<TimelineAnimatedPropertyId, TimelineDerivedPropertyState>
    propertyStates,
  }) {
    final defaultParameters = package?.defaultParameterMap();
    final canReset =
        defaultParameters != null &&
        !effectParameterMapsEqual(effect.parameters, defaultParameters);
    return [
      _TimelineEffectHeaderRow(
        key: ValueKey(
          'timeline-layer-effect-header-${widget.layer.id}-${effect.effectInstanceId}',
        ),
        leadingWidth: _timelineTransformTreeLeadingWidth(widget.widths),
        label: package?.name ?? effect.effectId,
        expanded: effectExpanded,
        canReset: canReset,
        canMutate: !editLocked,
        toggleKey: ValueKey(
          'timeline-layer-effect-instance-expand-${widget.layer.id}-${effect.effectInstanceId}',
        ),
        resetKey: ValueKey(
          'timeline-layer-effect-reset-${widget.layer.id}-${effect.effectInstanceId}',
        ),
        onToggleExpanded: () {
          ref
              .read(timelinePanelControllerProvider.notifier)
              .toggleLayerEffectInstanceExpanded(
                layerId: widget.layer.id,
                effectInstanceId: effect.effectInstanceId,
              );
        },
        onReset: defaultParameters == null
            ? null
            : () {
                unawaited(
                  ref
                      .read(timelinePanelControllerProvider.notifier)
                      .setLayerEffectParameters(
                        layer: widget.layer,
                        effectInstanceId: effect.effectInstanceId,
                        parameters:
                            Map<String, Object?>.unmodifiable(defaultParameters),
                      ),
                );
              },
      ),
      if (effectExpanded)
        for (final descriptor in descriptors)
          _buildEffectPropertyRow(
            descriptor: descriptor,
            effect: effect,
            parameter: _effectParameterForDescriptor(
              package,
              descriptor.parameterId,
            ),
            editLocked: editLocked,
            viewMode: viewMode,
            propertyState:
                propertyStates[descriptor.propertyId] ??
                TimelineDerivedPropertyState.empty,
          ),
    ];
  }

  Widget _buildEffectPropertyRow({
    required EngineEffectAnimatedPropertyDescriptor descriptor,
    required EngineLayerEffectSnapshot? effect,
    required EngineEffectParameter? parameter,
    required bool editLocked,
    required TimelineViewMode viewMode,
    required TimelineDerivedPropertyState propertyState,
  }) {
    final propertyId = descriptor.propertyId;
    if (effect == null || parameter == null) {
      return const SizedBox.shrink();
    }
    return AnimatedPropertyEditorRow(
      rowKey: ValueKey(
        'timeline-layer-effect-property-${widget.layer.id}-${descriptor.effectInstanceId}-${descriptor.parameterId}',
      ),
      layout: AnimatedPropertyGroupLayout.timelineTree,
      timelineLeadingWidth:
          _timelineTransformTreeLeadingWidth(widget.widths) + 32,
      label: descriptor.parameterLabel,
      showStopwatch: true,
      propertyState: _animatedPropertyStateFromDerived(propertyState),
      animationActionEnabled: !editLocked,
      keyframeActionEnabled: !editLocked,
      animationButtonKey: ValueKey(
        'timeline-layer-effect-animation-${widget.layer.id}-${descriptor.effectInstanceId}-${descriptor.parameterId}',
      ),
      keyframeButtonKey: ValueKey(
        'timeline-layer-effect-keyframe-${widget.layer.id}-${descriptor.effectInstanceId}-${descriptor.parameterId}',
      ),
      previousButtonKey: ValueKey(
        'timeline-layer-effect-previous-key-${widget.layer.id}-${descriptor.effectInstanceId}-${descriptor.parameterId}',
      ),
      nextButtonKey: ValueKey(
        'timeline-layer-effect-next-key-${widget.layer.id}-${descriptor.effectInstanceId}-${descriptor.parameterId}',
      ),
      showKeyframeButton: true,
      onPropertyTap: () => ref
          .read(timelineSelectionControllerProvider.notifier)
          .selectProperty(
            layerId: widget.layer.id,
            propertyId: propertyId,
            toggle: _timelinePropertyMultiSelectModifierPressed(viewMode),
          ),
      onToggleAnimation: editLocked
          ? null
          : () {
              unawaited(
                ref
                    .read(timelinePanelControllerProvider.notifier)
                    .toggleAnimatedPropertyForLayer(
                      layer: widget.layer,
                      propertyId: propertyId,
                    ),
              );
            },
      onToggleKeyframe: editLocked
          ? null
          : () {
              unawaited(
                ref
                    .read(timelinePanelControllerProvider.notifier)
                    .togglePropertyKeyAtCurrentFrame(
                      layer: widget.layer,
                      propertyId: propertyId,
                    ),
              );
            },
      onPreviousKey: () {
        unawaited(
          ref
              .read(timelinePanelControllerProvider.notifier)
              .jumpToPropertyKeyframe(
                layerId: widget.layer.id,
                propertyId: propertyId,
                direction: -1,
              ),
        );
      },
      onNextKey: () {
        unawaited(
          ref
              .read(timelinePanelControllerProvider.notifier)
              .jumpToPropertyKeyframe(
                layerId: widget.layer.id,
                propertyId: propertyId,
                direction: 1,
          ),
        );
      },
      values: SizedBox(
        width: effectParameterControlWidth(parameter),
        child: EffectParameterValueEditor(
          parameter: parameter,
          value: effect.parameters[parameter.id],
          parameters: effect.parameters,
          enabled: !editLocked && effectParameterEnabled(parameter, effect.parameters),
          onChanged: (value) {
            final next = Map<String, Object?>.from(effect.parameters);
            next[parameter.id] = value;
            unawaited(
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .setLayerEffectParameters(
                    layer: widget.layer,
                    effectInstanceId: descriptor.effectInstanceId,
                    parameters: Map<String, Object?>.unmodifiable(next),
                  ),
            );
          },
        ),
      ),
      leadingControlWidth: 0,
    );
  }

  Widget _buildTransformPanel(
    ColorScheme colors, {
    required bool transformExpanded,
  }) {
    final editLocked = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => timelineLayerIsEditLocked(state, widget.layer),
      ),
    );
    final selectionState = ref.watch(timelineSelectionControllerProvider);
    final viewMode = ref.watch(
      timelinePanelControllerProvider.select((state) => state.viewMode),
    );
    final propertyUiState = ref.watch(
      timelinePanelControllerProvider.select((state) {
        final groups =
            state.animatedPropertyGroupsByLayerId[widget.layer.id] ?? const [];
        return {
          for (final propertyId in TimelineTransformPropertyId.values)
            propertyId: _animatedPropertyStateFromDerived(
              timelineDerivedPropertyState(
                groups: groups,
                propertyId: propertyId.animatedProperty,
                activeFrame: state.activeFrame,
                selected: _timelinePropertySelectedInPanel(
                  viewMode: viewMode,
                  selectionState: selectionState,
                  layerId: widget.layer.id,
                  propertyId: propertyId.animatedProperty,
                ),
              ),
            ),
        };
      }),
    );
    final transformValue = ref.watch(
      timelinePanelControllerProvider.select((state) {
        final groups =
            state.animatedPropertyGroupsByLayerId[widget.layer.id] ?? const [];
        return LayerTransformEditorValue.fromTimelineProperties(
          timelineSampleLayerProperties(
            layer: widget.layer,
            groups: groups,
            frameIndex: state.activeFrame,
          ),
        );
      }),
    );
    return SizedBox(
      width: widget.tableWidth,
      child: ColoredBox(
        key: ValueKey('timeline-layer-transform-panel-${widget.layer.id}'),
        color: colors.trackItem.withValues(alpha: 0.94),
        child: LayerTransformEditor(
          layout: AnimatedPropertyGroupLayout.timelineTree,
          expanded: transformExpanded,
          headerToggleKey: ValueKey(
            'timeline-layer-transform-expand-${widget.layer.id}',
          ),
          keyPrefix: 'timeline-layer-${widget.layer.id}',
          timelineLeadingWidth: _timelineTransformTreeLeadingWidth(
            widget.widths,
          ),
          readOnly: editLocked,
          showStopwatch: true,
          propertyStates: propertyUiState,
          value: transformValue,
          onToggleExpanded: () {
            ref
                .read(timelinePanelControllerProvider.notifier)
                .toggleLayerTransformExpanded(widget.layer.id);
          },
          onSelectProperty: (propertyId) => ref
              .read(timelineSelectionControllerProvider.notifier)
              .selectProperty(
                layerId: widget.layer.id,
                propertyId: propertyId.animatedProperty,
                toggle: _timelinePropertyMultiSelectModifierPressed(viewMode),
              ),
          onTogglePropertyAnimation: (propertyId) {
            unawaited(
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .togglePropertyAnimationForLayer(
                    layer: widget.layer,
                    propertyId: propertyId,
                  ),
            );
          },
          onTogglePropertyKeyframe: (propertyId) {
            unawaited(
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .togglePropertyKeyAtCurrentFrame(
                    layer: widget.layer,
                    propertyId: propertyId.animatedProperty,
                  ),
            );
          },
          onPreviousPropertyKeyframe: (propertyId) {
            unawaited(
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .jumpToPropertyKeyframe(
                    layerId: widget.layer.id,
                    propertyId: propertyId.animatedProperty,
                    direction: -1,
                  ),
            );
          },
          onNextPropertyKeyframe: (propertyId) {
            unawaited(
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .jumpToPropertyKeyframe(
                    layerId: widget.layer.id,
                    propertyId: propertyId.animatedProperty,
                    direction: 1,
                  ),
            );
          },
          onResetValue: (before) {
            unawaited(
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .resetLayerProperties(
                    widget.layer,
                    beforeProperties: before.toTimelineProperties(),
                  ),
            );
          },
          onPreview: (next) {
            unawaited(
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .applyLayerTransform(
                    layer: widget.layer,
                    properties: next.toTimelineProperties(),
                    recordHistory: false,
                    refreshTimeline: false,
                  ),
            );
          },
          onCommit: (next) {
            return ref
                .read(timelinePanelControllerProvider.notifier)
                .setLayerProperties(
                  widget.layer,
                  properties: next.toTimelineProperties(),
                );
          },
        ),
      ),
    );
  }

  Widget _buildAudioPanel(ColorScheme colors, {required bool audioExpanded}) {
    final editLocked = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => timelineLayerIsEditLocked(state, widget.layer),
      ),
    );
    final selectionState = ref.watch(timelineSelectionControllerProvider);
    final viewMode = ref.watch(
      timelinePanelControllerProvider.select((state) => state.viewMode),
    );
    final propertyUiState = ref.watch(
      timelinePanelControllerProvider.select((state) {
        final groups =
            state.animatedPropertyGroupsByLayerId[widget.layer.id] ?? const [];
        return {
          for (final property in AudioLayerEditorPropertyId.values)
            property: _animatedPropertyStateFromDerived(
              timelineDerivedPropertyState(
                groups: groups,
                propertyId: _timelineAudioPropertyId(property),
                activeFrame: state.activeFrame,
                selected: _timelinePropertySelectedInPanel(
                  viewMode: viewMode,
                  selectionState: selectionState,
                  layerId: widget.layer.id,
                  propertyId: _timelineAudioPropertyId(property),
                ),
              ),
            ),
        };
      }),
    );
    final audioValue = ref.watch(
      timelinePanelControllerProvider.select((state) {
        final groups =
            state.animatedPropertyGroupsByLayerId[widget.layer.id] ?? const [];
        return _audioEditorValueFromTimeline(
          timelineSampleAudioLayerProperties(
            layer: widget.layer,
            groups: groups,
            frameIndex: state.activeFrame,
          ),
        );
      }),
    );
    return SizedBox(
      width: widget.tableWidth,
      child: ColoredBox(
        key: ValueKey('timeline-layer-audio-panel-${widget.layer.id}'),
        color: colors.trackItem.withValues(alpha: 0.94),
        child: AudioLayerEditor(
          layout: AnimatedPropertyGroupLayout.timelineTree,
          expanded: audioExpanded,
          headerToggleKey: ValueKey(
            'timeline-layer-transform-expand-${widget.layer.id}',
          ),
          keyPrefix: 'timeline-layer-${widget.layer.id}-audio',
          timelineLeadingWidth: _timelineTransformTreeLeadingWidth(
            widget.widths,
          ),
          readOnly: editLocked,
          showStopwatch: true,
          showReset: true,
          propertyStates: propertyUiState,
          value: audioValue,
          onToggleExpanded: () {
            ref
                .read(timelinePanelControllerProvider.notifier)
                .toggleLayerTransformExpanded(widget.layer.id);
          },
          onSelectProperty: (property) => ref
              .read(timelineSelectionControllerProvider.notifier)
              .selectProperty(
                layerId: widget.layer.id,
                propertyId: _timelineAudioPropertyId(property),
                toggle: _timelinePropertyMultiSelectModifierPressed(viewMode),
              ),
          onTogglePropertyAnimation: (property) {
            unawaited(
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .toggleAnimatedPropertyForLayer(
                    layer: widget.layer,
                    propertyId: _timelineAudioPropertyId(property),
                  ),
            );
          },
          onTogglePropertyKeyframe: (property) {
            unawaited(
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .togglePropertyKeyAtCurrentFrame(
                    layer: widget.layer,
                    propertyId: _timelineAudioPropertyId(property),
                  ),
            );
          },
          onPreviousPropertyKeyframe: (property) {
            unawaited(
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .jumpToPropertyKeyframe(
                    layerId: widget.layer.id,
                    propertyId: _timelineAudioPropertyId(property),
                    direction: -1,
                  ),
            );
          },
          onNextPropertyKeyframe: (property) {
            unawaited(
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .jumpToPropertyKeyframe(
                    layerId: widget.layer.id,
                    propertyId: _timelineAudioPropertyId(property),
                    direction: 1,
                  ),
            );
          },
          onResetValue: (_) {
            unawaited(
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .setAudioLayerProperties(
                    widget.layer,
                    properties: _timelineAudioPropertiesFromEditor(
                      AudioLayerEditorValue.defaults,
                    ),
                  ),
            );
          },
          onCommit: (value) {
            return ref
                .read(timelinePanelControllerProvider.notifier)
                .setAudioLayerProperties(
                  widget.layer,
                  properties: _timelineAudioPropertiesFromEditor(value),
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
    return Align(
      alignment: Alignment.centerLeft,
      child: Row(
        mainAxisSize: MainAxisSize.min,
        children: [
          Padding(
            padding: const EdgeInsets.only(left: 2),
            child: TextButton(
              key: ValueKey('timeline-layer-expand-${widget.layer.id}'),
              enabled: true,
              size: ButtonSize.xSmall,
              density: ButtonDensity.iconDense,
              shape: ButtonShape.circle,
              onPressed: () {
                ref
                    .read(timelinePanelControllerProvider.notifier)
                    .toggleLayerExpanded(widget.layer.id);
              },
              child: Icon(
                expanded ? Icons.expand_more : Icons.chevron_right,
                size: 13,
              ),
            ),
          ),
          const SizedBox(width: _timelineLabelCellGap),
          _TimelineLayerLabelButton(
            layer: widget.layer,
            resolvedLabel: resolvedLabel,
          ),
        ],
      ),
    );
  }

  Widget _buildNameCell(bool expanded) {
    if (!_editingName) {
      final maskTargetName = ref.watch(
        timelinePanelControllerProvider.select((state) {
          if (!widget.layer.isMaskSource ||
              widget.layer.maskTargetLayerId <= 0) {
            return null;
          }
          return _timelineLayerById(
            state.layers,
            widget.layer.maskTargetLayerId,
          )?.name;
        }),
      );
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
          child: Row(
            children: [
              Expanded(
                child: Text(
                  widget.layer.name,
                  overflow: TextOverflow.ellipsis,
                ).xSmall.singleLine.ellipsis.foreground,
              ),
              if (widget.layer.isMaskSource) ...[
                const SizedBox(width: 4),
                _TimelineLayerMaskSourceMarker(
                  key: ValueKey(
                    'timeline-layer-mask-source-marker-${widget.layer.id}',
                  ),
                  targetName: maskTargetName,
                  targetLayerId: widget.layer.maskTargetLayerId,
                ),
              ],
              if (widget.layer.maskCount > 0) ...[
                const SizedBox(width: 4),
                _TimelineLayerMaskTargetMarker(
                  key: ValueKey(
                    'timeline-layer-mask-target-marker-${widget.layer.id}',
                  ),
                  maskCount: widget.layer.maskCount,
                ),
              ],
            ],
          ),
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

class _TimelineLayerMaskSourceMarker extends StatelessWidget {
  const _TimelineLayerMaskSourceMarker({
    required this.targetName,
    required this.targetLayerId,
    super.key,
  });

  final String? targetName;
  final int targetLayerId;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final destination = targetName != null && targetName!.isNotEmpty
        ? targetName!
        : targetLayerId > 0
        ? 'Layer $targetLayerId'
        : null;
    final message = destination == null
        ? 'Used as a mask source'
        : 'Mask source for $destination';
    return AppTooltip(
      message: message,
      child: Container(
        width: 16,
        height: 16,
        decoration: BoxDecoration(
          color: colors.primary.withValues(alpha: 0.16),
          borderRadius: BorderRadius.circular(AppDims.radiusSm),
          border: Border.all(color: colors.primary.withValues(alpha: 0.44)),
        ),
        child: Icon(LucideIcons.venetianMask, size: 11, color: colors.primary),
      ),
    );
  }
}

class _TimelineLayerMaskTargetMarker extends StatelessWidget {
  const _TimelineLayerMaskTargetMarker({required this.maskCount, super.key});

  final int maskCount;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final label = maskCount == 1
        ? 'Uses 1 mask source'
        : 'Uses $maskCount mask sources';
    return Align(
      alignment: Alignment.centerLeft,
      child: AppTooltip(
        message: label,
        child: Container(
          height: 16,
          padding: const EdgeInsets.symmetric(horizontal: 4),
          decoration: BoxDecoration(
            color: colors.muted.withValues(alpha: 0.5),
            borderRadius: BorderRadius.circular(AppDims.radiusSm),
            border: Border.all(
              color: colors.mutedForeground.withValues(alpha: 0.22),
            ),
          ),
          child: Row(
            mainAxisSize: MainAxisSize.min,
            children: [
              Icon(LucideIcons.layers, size: 10, color: colors.mutedForeground),
              const SizedBox(width: 2),
              Text(label).xSmall.medium.muted,
            ],
          ),
        ),
      ),
    );
  }
}

class _TimelineMaskAssignTreeRow extends StatelessWidget {
  const _TimelineMaskAssignTreeRow({
    required this.buttonKey,
    required this.leadingWidth,
    required this.label,
    required this.helperText,
    required this.enabled,
    required this.onPressed,
    super.key,
  });

  final Key buttonKey;
  final double leadingWidth;
  final String label;
  final String helperText;
  final bool enabled;
  final VoidCallback? onPressed;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return SizedBox(
      height: AppDims.timelineTransformTreeRowHeight,
      child: Row(
        children: [
          SizedBox(width: leadingWidth + 32),
          SizedBox(
            width: 126,
            child: Text(helperText).xSmall.singleLine.ellipsis.muted,
          ),
          SizedBox(
            height: 18,
            child: Button(
              key: buttonKey,
              onPressed: enabled ? onPressed : null,
              style: ButtonStyle(
                variance: ButtonVariance.ghost.copyWith(
                  decoration: (context, states, decoration) => BoxDecoration(
                    color: states.hovered
                        ? colors.muted.withValues(alpha: 0.72)
                        : colors.muted.withValues(alpha: 0.42),
                    borderRadius: BorderRadius.circular(AppDims.radiusSm),
                    border: Border.all(color: colors.editorControlBorder),
                  ),
                  padding: (context, states, padding) =>
                      const EdgeInsets.symmetric(horizontal: 7),
                ),
              ),
              child: Text(label).xSmall.singleLine.ellipsis,
            ),
          ),
        ],
      ),
    );
  }
}

class _TimelineEffectHeaderRow extends StatelessWidget {
  const _TimelineEffectHeaderRow({
    required this.leadingWidth,
    required this.label,
    required this.expanded,
    required this.canReset,
    required this.canMutate,
    required this.toggleKey,
    required this.resetKey,
    required this.onToggleExpanded,
    required this.onReset,
    super.key,
  });

  final double leadingWidth;
  final String label;
  final bool expanded;
  final bool canReset;
  final bool canMutate;
  final Key toggleKey;
  final Key resetKey;
  final VoidCallback onToggleExpanded;
  final VoidCallback? onReset;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return SizedBox(
      height: AppDims.timelineTransformTreeRowHeight,
      child: Row(
        children: [
          SizedBox(width: leadingWidth + 16),
          KeyedSubtree(
            key: toggleKey,
            child: AnimatedPropertyIconAction(
              width: 16,
              enabled: true,
              onPressed: onToggleExpanded,
              child: Icon(
                expanded ? LucideIcons.chevronDown : LucideIcons.chevronRight,
                size: 13,
              ),
            ),
          ),
          Expanded(
            child: GestureDetector(
              behavior: HitTestBehavior.opaque,
              onTap: onToggleExpanded,
              child: Text(label).xSmall.singleLine.ellipsis.foreground,
            ),
          ),
          const SizedBox(width: 6),
          AnimatedPropertyTextAction(
            key: resetKey,
            label: 'Reset',
            enabled: canMutate && canReset,
            onPressed: onReset ?? () {},
          ),
          const SizedBox(width: 2),
          SizedBox(
            width: 1,
            height: 12,
            child: ColoredBox(
              color: colors.border.withValues(alpha: 0.6),
            ),
          ),
          const SizedBox(width: 2),
        ],
      ),
    );
  }
}

class _TimelineMaskSlotHeaderRow extends StatelessWidget {
  const _TimelineMaskSlotHeaderRow({
    required this.leadingWidth,
    required this.label,
    required this.sourceName,
    required this.expanded,
    required this.mode,
    required this.inverted,
    required this.canMutate,
    required this.canMoveUp,
    required this.canMoveDown,
    required this.toggleKey,
    required this.enabledKey,
    required this.invertedKey,
    required this.moveUpKey,
    required this.moveDownKey,
    required this.removeKey,
    required this.onModeChanged,
    required this.onToggleExpanded,
    required this.onToggleInverted,
    required this.onMoveUp,
    required this.onMoveDown,
    required this.onRemove,
    super.key,
  });

  final double leadingWidth;
  final String label;
  final String sourceName;
  final bool expanded;
  final EngineLayerMaskMode mode;
  final bool inverted;
  final bool canMutate;
  final bool canMoveUp;
  final bool canMoveDown;
  final Key toggleKey;
  final Key enabledKey;
  final Key invertedKey;
  final Key moveUpKey;
  final Key moveDownKey;
  final Key removeKey;
  final ValueChanged<EngineLayerMaskMode> onModeChanged;
  final VoidCallback onToggleExpanded;
  final VoidCallback onToggleInverted;
  final VoidCallback? onMoveUp;
  final VoidCallback? onMoveDown;
  final VoidCallback onRemove;

  @override
  Widget build(BuildContext context) {
    return SizedBox(
      height: AppDims.timelineTransformTreeRowHeight,
      child: Row(
        children: [
          SizedBox(width: leadingWidth + 16),
          KeyedSubtree(
            key: toggleKey,
            child: AnimatedPropertyIconAction(
              width: 16,
              enabled: true,
              onPressed: onToggleExpanded,
              child: Icon(
                expanded ? LucideIcons.chevronDown : LucideIcons.chevronRight,
                size: 13,
              ),
            ),
          ),
          SizedBox(
            width: 60,
            child: Text(label).xSmall.singleLine.ellipsis.foreground,
          ),
          SizedBox(
            width: 58,
            child: Text(sourceName).xSmall.singleLine.ellipsis.muted,
          ),
          const SizedBox(width: 4),
          AppTooltip(
            message: 'Mask mode: ${_layerMaskModeLabel(mode)}',
            child: _TimelineMaskModeSelect(
              key: enabledKey,
              mode: mode,
              canMutate: canMutate,
              onChanged: onModeChanged,
            ),
          ),
          const SizedBox(width: 5),
          AppTooltip(
            message: inverted ? 'Disable inverted mask' : 'Invert mask',
            child: _TimelineMaskInvertedCheckbox(
              key: invertedKey,
              value: inverted,
              enabled: canMutate,
              onChanged: (_) => onToggleInverted(),
            ),
          ),
          const SizedBox(width: 5),
          _TimelineMaskMiniButton(
            key: moveUpKey,
            icon: LucideIcons.chevronUp,
            enabled: canMutate && canMoveUp,
            onPressed: onMoveUp,
          ),
          const SizedBox(width: 3),
          _TimelineMaskMiniButton(
            key: moveDownKey,
            icon: LucideIcons.chevronDown,
            enabled: canMutate && canMoveDown,
            onPressed: onMoveDown,
          ),
          const SizedBox(width: 3),
          _TimelineMaskMiniButton(
            key: removeKey,
            icon: LucideIcons.x,
            enabled: canMutate,
            onPressed: onRemove,
          ),
        ],
      ),
    );
  }
}

class _TimelineMaskModeSelect extends StatelessWidget {
  const _TimelineMaskModeSelect({
    required this.mode,
    required this.canMutate,
    required this.onChanged,
    super.key,
  });

  final EngineLayerMaskMode mode;
  final bool canMutate;
  final ValueChanged<EngineLayerMaskMode> onChanged;

  @override
  Widget build(BuildContext context) {
    return IgnorePointer(
      ignoring: !canMutate,
      child: Opacity(
        opacity: canMutate ? 1.0 : 0.62,
        child: ComponentTheme<SelectTheme>(
          data: SelectTheme(
            borderRadius: BorderRadius.circular(AppDims.radiusSm),
            padding: const EdgeInsets.symmetric(horizontal: 5, vertical: 0),
          ),
          child: Select<EngineLayerMaskMode>(
            filled: true,
            value: mode,
            itemBuilder: (context, item) =>
                Text(_layerMaskModeLabel(item)).xSmall.singleLine.ellipsis,
            padding: const EdgeInsets.symmetric(horizontal: 5, vertical: 0),
            constraints: const BoxConstraints(
              minWidth: 74,
              minHeight: 18,
              maxHeight: 18,
            ),
            popupWidthConstraint: PopoverConstraint.intrinsic,
            popupConstraints: const BoxConstraints(
              minWidth: 126,
              maxWidth: 126,
              maxHeight: 172,
            ),
            onChanged: (next) {
              if (next != null) {
                onChanged(next);
              }
            },
            popup: SelectPopup(
              shrinkWrap: true,
              items: SelectItemList(
                children: [
                  for (final item in EngineLayerMaskMode.values)
                    SelectItemButton(
                      value: item,
                      child: Text(
                        _layerMaskModeLabel(item),
                        softWrap: false,
                        overflow: TextOverflow.ellipsis,
                      ),
                    ),
                ],
              ),
            ).call,
          ),
        ),
      ),
    );
  }
}

class _TimelineMaskInvertedCheckbox extends StatelessWidget {
  const _TimelineMaskInvertedCheckbox({
    required this.value,
    required this.enabled,
    required this.onChanged,
    super.key,
  });

  final bool value;
  final bool enabled;
  final ValueChanged<bool> onChanged;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return GestureDetector(
      onTap: enabled ? () => onChanged(!value) : null,
      child: MouseRegion(
        cursor: enabled ? SystemMouseCursors.click : SystemMouseCursors.basic,
        child: Row(
          mainAxisSize: MainAxisSize.min,
          children: [
            DecoratedBox(
              decoration: BoxDecoration(
                color: value
                    ? colors.editorCheckboxActive
                    : colors.editorCheckboxBackground,
                borderRadius: BorderRadius.circular(3),
                border: Border.all(color: colors.editorCheckboxBorder),
              ),
              child: SizedBox(
                width: 14,
                height: 14,
                child: value
                    ? const Icon(LucideIcons.check, size: 10)
                    : const SizedBox.shrink(),
              ),
            ),
            const SizedBox(width: 4),
            SizedBox(
              width: 42,
              child: Text('Inverted').xSmall.singleLine.ellipsis.muted,
            ),
          ],
        ),
      ),
    );
  }
}

class _TimelineMaskMiniButton extends StatelessWidget {
  const _TimelineMaskMiniButton({
    required this.icon,
    required this.enabled,
    required this.onPressed,
    super.key,
  });

  final IconData icon;
  final bool enabled;
  final VoidCallback? onPressed;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return SizedBox(
      width: 18,
      height: 18,
      child: Button(
        onPressed: enabled ? onPressed : null,
        style: ButtonStyle(
          variance: ButtonVariance.ghost.copyWith(
            decoration: (context, states, decoration) => BoxDecoration(
              color: states.hovered
                  ? colors.muted.withValues(alpha: 0.7)
                  : colors.muted.withValues(alpha: 0.42),
              borderRadius: BorderRadius.circular(AppDims.radiusSm),
              border: Border.all(color: colors.editorControlBorder),
            ),
            padding: (context, states, padding) => EdgeInsets.zero,
          ),
        ),
        child: Icon(icon, size: 11, color: colors.foreground),
      ),
    );
  }
}

class _TimelineLayerBlendModeCell extends ConsumerWidget {
  const _TimelineLayerBlendModeCell({required this.layer});

  final EngineLayerSnapshot layer;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    const popupWidth = 192.0;
    final editLocked = ref.watch(
      timelinePanelControllerProvider.select(
        (state) => timelineLayerIsEditLocked(state, layer),
      ),
    );
    return Padding(
      padding: const EdgeInsets.only(left: 6, right: 6),
      child: IgnorePointer(
        ignoring: editLocked,
        child: Opacity(
          opacity: editLocked ? 0.62 : 1.0,
          child: ComponentTheme<SelectTheme>(
            data: SelectTheme(
              borderRadius: BorderRadius.circular(AppDims.radiusSm),
              padding: const EdgeInsets.symmetric(horizontal: 8, vertical: 3),
            ),
            child: Select<EngineLayerBlendMode>(
              key: ValueKey('timeline-layer-blend-mode-select-${layer.id}'),
              filled: true,
              value: layer.blendMode,
              itemBuilder: (context, item) =>
                  Text(_layerBlendModeLabel(item)).xSmall.singleLine.ellipsis,
              padding: const EdgeInsets.symmetric(horizontal: 7, vertical: 0),
              constraints: const BoxConstraints(
                minWidth: 96,
                minHeight: 16,
                maxHeight: 16,
              ),
              popupWidthConstraint: PopoverConstraint.intrinsic,
              popupConstraints: const BoxConstraints(
                minWidth: popupWidth,
                maxWidth: popupWidth,
                maxHeight: 192,
              ),
              onChanged: (next) {
                if (next != null) {
                  unawaited(
                    ref
                        .read(timelinePanelControllerProvider.notifier)
                        .setLayerBlendMode(layer, blendMode: next),
                  );
                }
              },
              popup: SelectPopup(
                shrinkWrap: true,
                items: SelectItemList(
                  children: [
                    for (final mode in EngineLayerBlendMode.values)
                      SelectItemButton(
                        value: mode,
                        child: Text(
                          _layerBlendModeLabel(mode),
                          softWrap: false,
                          overflow: TextOverflow.ellipsis,
                        ),
                      ),
                  ],
                ),
              ).call,
            ),
          ),
        ),
      ),
    );
  }
}

double _timelineTransformTreeLeadingWidth(_TimelineLayerColumnWidths widths) =>
    widths.visibility + widths.sound + widths.lock + 4;

TimelineAnimatedPropertyId _timelineAudioPropertyId(
  AudioLayerEditorPropertyId property,
) {
  return TimelineAnimatedPropertyId.fromAudio(
    slotIndex: switch (property) {
      AudioLayerEditorPropertyId.gain => 0,
      AudioLayerEditorPropertyId.pan => 1,
      AudioLayerEditorPropertyId.muted => 2,
      AudioLayerEditorPropertyId.solo => 3,
    },
  );
}

AudioLayerEditorValue _audioEditorValueFromTimeline(
  TimelineAudioLayerProperties properties,
) {
  return AudioLayerEditorValue(
    gain: properties.gain,
    pan: properties.pan,
    muted: properties.muted,
    solo: properties.solo,
  );
}

TimelineAudioLayerProperties _timelineAudioPropertiesFromEditor(
  AudioLayerEditorValue value,
) {
  return TimelineAudioLayerProperties(
    gain: value.gain,
    pan: value.pan,
    muted: value.muted,
    solo: value.solo,
  );
}

EngineEffectParameter? _effectParameterForDescriptor(
  EngineEffectPackageInfo? package,
  String parameterId,
) {
  if (package == null) {
    return null;
  }
  for (final group in package.parameterGroups) {
    for (final parameter in group.parameters) {
      if (parameter.id == parameterId) {
        return parameter;
      }
    }
  }
  return null;
}

String _timelineEffectInstanceTreeKey(int layerId, int effectInstanceId) =>
    '$layerId:$effectInstanceId';

AnimatedPropertyState _animatedPropertyStateFromDerived(
  TimelineDerivedPropertyState value,
) {
  return AnimatedPropertyState(
    animated: value.animated,
    selected: value.selected,
    keyAtCurrentFrame: value.keyAtCurrentFrame,
    canJumpToPreviousKey: value.canJumpToPreviousKey,
    canJumpToNextKey: value.canJumpToNextKey,
  );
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
          height: timelineLayerDropSlotHeight,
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
    required this.child,
    this.enabled = false,
    this.onTap,
    super.key,
  });

  final Widget child;
  final bool enabled;
  final VoidCallback? onTap;

  @override
  Widget build(BuildContext context) {
    return GestureDetector(
      behavior: HitTestBehavior.opaque,
      onTap: enabled ? onTap : null,
      child: Center(
        child: EditorIconSlot(
          width: _timelineLayerIconSlotSize,
          height: _timelineLayerIconSlotSize,
          borderRadius: BorderRadius.circular(AppDims.radiusSm),
          child: enabled ? child : Opacity(opacity: 0.55, child: child),
        ),
      ),
    );
  }
}

class _TimelineLayerLockButton extends StatefulWidget {
  const _TimelineLayerLockButton({
    required this.layerId,
    required this.editLocked,
    required this.onTap,
  });

  final int layerId;
  final bool editLocked;
  final VoidCallback onTap;

  @override
  State<_TimelineLayerLockButton> createState() =>
      _TimelineLayerLockButtonState();
}

class _TimelineLayerLockButtonState extends State<_TimelineLayerLockButton> {
  bool _hovered = false;

  @override
  Widget build(BuildContext context) {
    final visible = widget.editLocked || _hovered;
    return MouseRegion(
      onEnter: (_) {
        if (!_hovered) {
          setState(() => _hovered = true);
        }
      },
      onExit: (_) {
        if (_hovered) {
          setState(() => _hovered = false);
        }
      },
      child: _TimelineIconButton(
        key: ValueKey('timeline-layer-lock-${widget.layerId}'),
        enabled: true,
        onTap: widget.onTap,
        child: Opacity(
          key: ValueKey('timeline-layer-lock-icon-opacity-${widget.layerId}'),
          opacity: widget.editLocked
              ? 1.0
              : visible
              ? 0.62
              : 0.0,
          child: SvgPicture.asset(CustomIcon.lock, width: 13),
        ),
      ),
    );
  }
}

class _TimelineLayerAudioButton extends StatefulWidget {
  const _TimelineLayerAudioButton({
    required this.layerId,
    required this.audioEnabled,
    required this.onTap,
  });

  final int layerId;
  final bool audioEnabled;
  final VoidCallback onTap;

  @override
  State<_TimelineLayerAudioButton> createState() =>
      _TimelineLayerAudioButtonState();
}

class _TimelineLayerAudioButtonState extends State<_TimelineLayerAudioButton> {
  bool _hovered = false;

  @override
  Widget build(BuildContext context) {
    return MouseRegion(
      onEnter: (_) {
        if (!_hovered) {
          setState(() => _hovered = true);
        }
      },
      onExit: (_) {
        if (_hovered) {
          setState(() => _hovered = false);
        }
      },
      child: _TimelineIconButton(
        key: ValueKey('timeline-layer-sound-${widget.layerId}'),
        enabled: true,
        onTap: widget.onTap,
        child: Opacity(
          key: ValueKey('timeline-layer-sound-icon-opacity-${widget.layerId}'),
          opacity: widget.audioEnabled
              ? 1.0
              : _hovered
              ? 0.45
              : 0.0,
          child: SvgPicture.asset(
            CustomIcon.soundSpeaker,
            width: AppDims.timelineIconInner,
          ),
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

Color _colorFromArgb(int argb) {
  return Color(argb);
}

String _layerMaskModeLabel(EngineLayerMaskMode mode) {
  return switch (mode) {
    EngineLayerMaskMode.none => 'None',
    EngineLayerMaskMode.add => 'Add',
    EngineLayerMaskMode.subtract => 'Subtract',
    EngineLayerMaskMode.intersect => 'Intersect',
    EngineLayerMaskMode.lighten => 'Lighten',
    EngineLayerMaskMode.darken => 'Darken',
    EngineLayerMaskMode.difference => 'Difference',
  };
}

String _layerBlendModeLabel(EngineLayerBlendMode mode) {
  return switch (mode) {
    EngineLayerBlendMode.normal => 'Normal',
    EngineLayerBlendMode.dissolve => 'Dissolve',
    EngineLayerBlendMode.darken => 'Darken',
    EngineLayerBlendMode.multiply => 'Multiply',
    EngineLayerBlendMode.colorBurn => 'Color Burn',
    EngineLayerBlendMode.linearBurn => 'Linear Burn',
    EngineLayerBlendMode.darkerColor => 'Darker Color',
    EngineLayerBlendMode.lighten => 'Lighten',
    EngineLayerBlendMode.screen => 'Screen',
    EngineLayerBlendMode.colorDodge => 'Color Dodge',
    EngineLayerBlendMode.linearDodge => 'Linear Dodge',
    EngineLayerBlendMode.lighterColor => 'Lighter Color',
    EngineLayerBlendMode.overlay => 'Overlay',
    EngineLayerBlendMode.softLight => 'Soft Light',
    EngineLayerBlendMode.hardLight => 'Hard Light',
    EngineLayerBlendMode.vividLight => 'Vivid Light',
    EngineLayerBlendMode.linearLight => 'Linear Light',
    EngineLayerBlendMode.pinLight => 'Pin Light',
    EngineLayerBlendMode.hardMix => 'Hard Mix',
    EngineLayerBlendMode.difference => 'Difference',
    EngineLayerBlendMode.exclusion => 'Exclusion',
    EngineLayerBlendMode.subtract => 'Subtract',
    EngineLayerBlendMode.divide => 'Divide',
    EngineLayerBlendMode.hue => 'Hue',
    EngineLayerBlendMode.saturation => 'Saturation',
    EngineLayerBlendMode.color => 'Color',
    EngineLayerBlendMode.luminosity => 'Luminosity',
  };
}
