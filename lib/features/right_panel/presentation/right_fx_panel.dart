import 'dart:async';
import 'dart:typed_data';

import 'package:animation_app/features/editor_shell/application/editor_history_controller.dart';
import 'package:animation_app/features/editor_shell/application/native_undo_token_history.dart';
import 'package:animation_app/features/right_panel/presentation/effects_browser.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/color_picker/color_picker_panel.dart';
import 'package:animation_app/shared/ui/drag_input_field.dart';
import 'package:animation_app/shared/ui/editor_switch.dart';
import 'package:flutter/material.dart' as m;
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class _PendingEffectDraft {
  const _PendingEffectDraft({
    required this.compositionId,
    required this.layerId,
    required this.effectInstanceId,
    required this.beforeParameters,
    required this.currentParameters,
    required this.beforeToken,
  });

  final int compositionId;
  final int layerId;
  final int effectInstanceId;
  final Map<String, Object?> beforeParameters;
  final Map<String, Object?> currentParameters;
  final Uint8List beforeToken;

  _PendingEffectDraft copyWith({Map<String, Object?>? currentParameters}) {
    return _PendingEffectDraft(
      compositionId: compositionId,
      layerId: layerId,
      effectInstanceId: effectInstanceId,
      beforeParameters: beforeParameters,
      currentParameters: currentParameters ?? this.currentParameters,
      beforeToken: beforeToken,
    );
  }
}

class RightFxPanel extends ConsumerStatefulWidget {
  const RightFxPanel({super.key});

  @override
  ConsumerState<RightFxPanel> createState() => _RightFxPanelState();
}

class _RightFxPanelState extends ConsumerState<RightFxPanel> {
  List<EngineEffectPackageInfo> _packages = const [];
  EngineLayerEffectStackSnapshot? _stack;
  String? _error;
  bool _loading = false;
  bool _browserOpen = false;
  int _generation = 0;
  int? _draggedEffectInstanceId;
  int? _hoverInsertIndex;
  final List<String> _recentPackageIds = <String>[];
  Future<void> _effectMutationQueue = Future<void>.value();
  _PendingEffectDraft? _pendingEffectDraft;

  @override
  void initState() {
    super.initState();
    ref.listenManual(
      timelinePanelControllerProvider.select(
        (state) => (state.activeCompositionId, state.activeLayerId),
      ),
      (_, _) => unawaited(_handleActiveLayerChanged()),
      fireImmediately: true,
    );
    ref.listenManual(
      engineServiceProvider.select((state) => state.initialized),
      (_, initialized) {
        if (initialized) {
          unawaited(_reloadPackages());
        }
      },
      fireImmediately: true,
    );
    ref.listenManual(
      editorHistoryControllerProvider.select(
        (state) => (state.busy, state.replaying),
      ),
      (previous, next) {
        if (previous?.$2 == true && !next.$1 && !next.$2) {
          unawaited(_reload());
        }
      },
    );
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final timelineState = ref.watch(timelinePanelControllerProvider);
    final activeLayer = _activeLayer(timelineState);
    final readOnly =
        activeLayer != null &&
        timelineLayerIsEditLocked(timelineState, activeLayer);
    return ColoredBox(
      color: colors.panel,
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          _FxHeader(layer: activeLayer),
          Expanded(
            child: Stack(
              children: [
                Positioned.fill(child: _body(activeLayer, readOnly: readOnly)),
                if (_browserOpen && activeLayer != null)
                  Positioned.fill(
                    child: Padding(
                      padding: const EdgeInsets.all(AppDims.panelPadLg),
                      child: EffectsBrowser(
                        packages: _packages,
                        enabled: !_loading && !readOnly,
                        recentPackageIds: _recentPackageIds,
                        appliedEffectCounts: _effectCounts(_stack),
                        onAdd: (package) => unawaited(
                          _enqueueEffectTask(
                            () => _addEffect(activeLayer, package),
                          ),
                        ),
                        onClose: _closeBrowser,
                      ),
                    ),
                  ),
              ],
            ),
          ),
        ],
      ),
    );
  }

  @override
  void dispose() {
    releaseNativeUndoTokenBestEffort(
      ref.read(engineServiceProvider.notifier),
      _pendingEffectDraft?.beforeToken,
    );
    _pendingEffectDraft = null;
    super.dispose();
  }

  Widget _body(EngineLayerSnapshot? activeLayer, {required bool readOnly}) {
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        Expanded(child: _stackBody(activeLayer, readOnly: readOnly)),
        _panelFooter(activeLayer, readOnly: readOnly),
      ],
    );
  }

  Widget _stackBody(
    EngineLayerSnapshot? activeLayer, {
    required bool readOnly,
  }) {
    if (activeLayer == null) {
      return Center(child: const Text('No layer selected').small.muted);
    }
    if (_loading && _stack == null) {
      return Center(child: const Text('Loading effects...').small.muted);
    }
    final stack = _stack;
    if (_error != null && stack == null) {
      return Center(child: Text(_error!).small.muted);
    }
    final effects = stack?.effects ?? const <EngineLayerEffectSnapshot>[];
    if (effects.isEmpty) {
      return Center(
        child: Column(
          mainAxisSize: MainAxisSize.min,
          children: [
            Text('No effects on ${activeLayer.name}').small,
            const SizedBox(height: AppDims.gapSm),
            const Text('Add Effect to start building the stack.').xSmall.muted,
          ],
        ),
      );
    }
    final dragging = _draggedEffectInstanceId != null;
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        if (_error != null)
          Padding(
            padding: const EdgeInsets.fromLTRB(
              AppDims.panelPadLg,
              AppDims.panelPadLg,
              AppDims.panelPadLg,
              0,
            ),
            child: Text(_error!).xSmall.muted,
          ),
        Expanded(
          child: ListView.builder(
            key: const ValueKey('right-fx-stack-list'),
            padding: const EdgeInsets.all(AppDims.panelPadLg),
            itemCount: effects.length * 2 + 1,
            itemBuilder: (context, index) {
              if (index.isEven) {
                final insertIndex = index ~/ 2;
                return _EffectDropZone(
                  active: dragging && _hoverInsertIndex == insertIndex,
                  visible: dragging,
                  onHover: readOnly
                      ? null
                      : () => setState(() => _hoverInsertIndex = insertIndex),
                  onLeave: readOnly
                      ? null
                      : () {
                          if (_hoverInsertIndex == insertIndex) {
                            setState(() => _hoverInsertIndex = null);
                          }
                        },
                  onAccept: readOnly
                      ? null
                      : (effectInstanceId) => unawaited(
                          _reorderEffect(
                            layer: activeLayer,
                            effects: effects,
                            draggedEffectInstanceId: effectInstanceId,
                            insertIndex: insertIndex,
                          ),
                        ),
                );
              }
              final effect = effects[index ~/ 2];
              final package = _packageFor(effect.effectId);
              return Padding(
                padding: const EdgeInsets.only(bottom: AppDims.gapMd),
                child: _EffectCard(
                  effect: effect,
                  package: package,
                  readOnly: readOnly,
                  reorderEnabled: !readOnly,
                  dragging: _draggedEffectInstanceId == effect.effectInstanceId,
                  onDragStarted: () {
                    setState(() {
                      _draggedEffectInstanceId = effect.effectInstanceId;
                      _hoverInsertIndex = effect.orderIndex;
                    });
                  },
                  onDragEnded: () {
                    if (!mounted) {
                      return;
                    }
                    setState(() {
                      _draggedEffectInstanceId = null;
                      _hoverInsertIndex = null;
                    });
                  },
                  onChanged: (parameters) => unawaited(
                    _enqueueEffectTask(
                      () =>
                          _commitEffectChange(activeLayer, effect, parameters),
                    ),
                  ),
                  onPreviewChanged: (parameters) => unawaited(
                    _enqueueEffectTask(
                      () =>
                          _previewEffectChange(activeLayer, effect, parameters),
                    ),
                  ),
                  onEnabledChanged: (enabled) => unawaited(
                    _enqueueEffectTask(
                      () => _setEnabled(activeLayer, effect, enabled),
                    ),
                  ),
                  onRemove: () => unawaited(
                    _enqueueEffectTask(
                      () => _removeEffect(activeLayer, effect),
                    ),
                  ),
                ),
              );
            },
          ),
        ),
      ],
    );
  }

  Widget _panelFooter(
    EngineLayerSnapshot? activeLayer, {
    required bool readOnly,
  }) {
    final colors = ColorScheme.of(context);
    final enabled = activeLayer != null && !readOnly;
    return Container(
      padding: const EdgeInsets.all(AppDims.panelPadLg),
      decoration: BoxDecoration(
        border: Border(top: BorderSide(color: colors.border)),
      ),
      child: Button(
        key: const ValueKey('right-fx-add-effect-button'),
        enabled: enabled,
        onPressed: _openBrowser,
        style: ButtonStyle(
          variance: ButtonVariance.ghost.copyWith(
            decoration: (context, states, decoration) => BoxDecoration(
              color: colors.primary.withValues(alpha: 0.16),
              borderRadius: BorderRadius.circular(6),
              border: Border.all(color: colors.primary),
            ),
            padding: (context, states, padding) =>
                const EdgeInsets.symmetric(vertical: 8),
          ),
        ),
        child: Row(
          mainAxisAlignment: MainAxisAlignment.center,
          mainAxisSize: MainAxisSize.min,
          children: [
            const Icon(m.Icons.add, size: 14),
            const SizedBox(width: AppDims.gapSm),
            const Text('Add Effect').small,
          ],
        ),
      ),
    );
  }

  EngineLayerSnapshot? _activeLayer(TimelinePanelState state) {
    if (state.activeLayerId <= 0) {
      return null;
    }
    for (final layer in state.layers) {
      if (layer.id == state.activeLayerId) {
        return layer;
      }
    }
    return null;
  }

  EngineEffectPackageInfo? _packageFor(String effectId) {
    for (final package in _packages) {
      if (package.id == effectId) {
        return package;
      }
    }
    return null;
  }

  Map<String, int> _effectCounts(EngineLayerEffectStackSnapshot? stack) {
    final counts = <String, int>{};
    for (final effect
        in stack?.effects ?? const <EngineLayerEffectSnapshot>[]) {
      counts.update(effect.effectId, (value) => value + 1, ifAbsent: () => 1);
    }
    return counts;
  }

  Future<void> _reloadPackages() async {
    try {
      final packages = await ref
          .read(engineServiceProvider.notifier)
          .getEffectPackageList();
      if (mounted) {
        setState(() => _packages = packages);
      }
    } catch (error) {
      if (mounted) {
        setState(() => _error = 'Effect package list failed: $error');
      }
    }
  }

  Future<void> _handleActiveLayerChanged() async {
    await _enqueueEffectTask(() => _flushPendingEffectDraft(commit: true));
    await _reload();
  }

  Future<void> _refreshAfterEffectMutation({
    required bool refreshLayers,
  }) async {
    if (refreshLayers) {
      await ref
          .read(timelinePanelControllerProvider.notifier)
          .refreshActiveCompositionLayers();
    }
    await _reload();
  }

  Future<void> _refreshEffectHistoryDependencies(
    Ref ref, {
    required bool refreshLayers,
  }) async {
    if (!refreshLayers) {
      return;
    }
    await ref
        .read(timelinePanelControllerProvider.notifier)
        .refreshActiveCompositionLayers();
  }

  Future<void> _performEffectMutationWithUndo({
    required String label,
    required EngineLayerSnapshot layer,
    required bool refreshLayers,
    required Future<void> Function(EngineService engine) mutate,
    VoidCallback? onCommitted,
  }) async {
    await _flushPendingEffectDraft(commit: true);
    final engine = ref.read(engineServiceProvider.notifier);
    final beforeToken = await engine.captureStructuralUndoToken();
    var mutationApplied = false;
    try {
      await mutate(engine);
      mutationApplied = true;
      final afterToken = await engine.captureStructuralUndoToken();
      await _refreshAfterEffectMutation(refreshLayers: refreshLayers);
      onCommitted?.call();
      recordNativeUndoTokenHistory(
        ref: ref,
        label: label,
        beforeToken: beforeToken,
        afterToken: afterToken,
        refresh: (ref) => _refreshEffectHistoryDependencies(
          ref,
          refreshLayers: refreshLayers,
        ),
      );
    } catch (error) {
      releaseNativeUndoTokenBestEffort(engine, beforeToken);
      if (mutationApplied) {
        await _refreshAfterEffectMutation(refreshLayers: refreshLayers);
      }
      rethrow;
    }
  }

  Future<void> _flushPendingEffectDraft({required bool commit}) async {
    final draft = _pendingEffectDraft;
    if (draft == null) {
      return;
    }
    _pendingEffectDraft = null;
    final engine = ref.read(engineServiceProvider.notifier);
    if (!commit ||
        _parameterMapsEqual(draft.beforeParameters, draft.currentParameters)) {
      releaseNativeUndoTokenBestEffort(engine, draft.beforeToken);
      return;
    }
    try {
      final afterToken = await engine.captureStructuralUndoToken();
      recordNativeUndoTokenHistory(
        ref: ref,
        label: 'Effect Parameter',
        beforeToken: draft.beforeToken,
        afterToken: afterToken,
        refresh: (_) async {},
      );
    } catch (error) {
      releaseNativeUndoTokenBestEffort(engine, draft.beforeToken);
      rethrow;
    }
  }

  bool _matchesPendingDraft(
    EngineLayerSnapshot layer,
    EngineLayerEffectSnapshot effect,
    _PendingEffectDraft draft,
  ) {
    return draft.compositionId == layer.compositionId &&
        draft.layerId == layer.id &&
        draft.effectInstanceId == effect.effectInstanceId;
  }

  Future<void> _previewEffectChange(
    EngineLayerSnapshot layer,
    EngineLayerEffectSnapshot effect,
    Map<String, Object?> parameters,
  ) async {
    final existingDraft = _pendingEffectDraft;
    if (existingDraft != null &&
        !_matchesPendingDraft(layer, effect, existingDraft)) {
      await _flushPendingEffectDraft(commit: true);
    }
    var draft = _pendingEffectDraft;
    if (draft == null) {
      final beforeToken = await ref
          .read(engineServiceProvider.notifier)
          .captureStructuralUndoToken();
      draft = _PendingEffectDraft(
        compositionId: layer.compositionId,
        layerId: layer.id,
        effectInstanceId: effect.effectInstanceId,
        beforeParameters: Map<String, Object?>.unmodifiable(effect.parameters),
        currentParameters: Map<String, Object?>.unmodifiable(parameters),
        beforeToken: beforeToken,
      );
    } else {
      draft = draft.copyWith(
        currentParameters: Map<String, Object?>.unmodifiable(parameters),
      );
    }
    _pendingEffectDraft = draft;
    await ref
        .read(engineServiceProvider.notifier)
        .updateLayerEffect(
          compositionId: layer.compositionId,
          layerId: layer.id,
          effectInstanceId: effect.effectInstanceId,
          parameters: parameters,
        );
    if (mounted) {
      setState(() {
        final stack = _stack;
        _stack = stack == null
            ? null
            : _copyStackWithEffectParameters(
                stack,
                effect.effectInstanceId,
                parameters,
              );
        _error = null;
      });
    }
  }

  Future<void> _commitEffectChange(
    EngineLayerSnapshot layer,
    EngineLayerEffectSnapshot effect,
    Map<String, Object?> parameters,
  ) async {
    final draft = _pendingEffectDraft;
    if (draft != null && _matchesPendingDraft(layer, effect, draft)) {
      _pendingEffectDraft = draft.copyWith(
        currentParameters: Map<String, Object?>.unmodifiable(parameters),
      );
      await _flushPendingEffectDraft(commit: true);
      await _reload();
      return;
    }
    if (_parameterMapsEqual(effect.parameters, parameters)) {
      return;
    }
    await _performEffectMutationWithUndo(
      label: 'Effect Parameter',
      layer: layer,
      refreshLayers: false,
      mutate: (engine) => engine.updateLayerEffect(
        compositionId: layer.compositionId,
        layerId: layer.id,
        effectInstanceId: effect.effectInstanceId,
        parameters: parameters,
      ),
    );
  }

  Future<void> _reload() async {
    final generation = ++_generation;
    final state = ref.read(timelinePanelControllerProvider);
    final layer = _activeLayer(state);
    if (layer == null || state.activeCompositionId == null) {
      setState(() {
        _stack = null;
        _error = null;
        _loading = false;
        _browserOpen = false;
      });
      return;
    }
    setState(() {
      _loading = true;
      _error = null;
    });
    try {
      final stack = await ref
          .read(engineServiceProvider.notifier)
          .getLayerEffectStack(
            compositionId: layer.compositionId,
            layerId: layer.id,
          );
      if (!mounted || generation != _generation) {
        return;
      }
      setState(() {
        _stack = stack;
        _loading = false;
      });
    } catch (error) {
      if (!mounted || generation != _generation) {
        return;
      }
      setState(() {
        _loading = false;
        _error = 'Effect stack failed: $error';
      });
    }
  }

  Future<void> _addEffect(
    EngineLayerSnapshot layer,
    EngineEffectPackageInfo package,
  ) async {
    try {
      await _performEffectMutationWithUndo(
        label: 'Add Effect',
        layer: layer,
        refreshLayers: true,
        mutate: (engine) => engine.addLayerEffect(
          compositionId: layer.compositionId,
          layerId: layer.id,
          packageId: package.id,
          version: package.version,
          parameters: package.defaultParameterMap(),
        ),
        onCommitted: () {
          _pushRecentPackage(package.id);
          if (mounted) {
            setState(() => _browserOpen = false);
          }
        },
      );
    } catch (error) {
      if (mounted) {
        setState(() => _error = 'Add effect failed: $error');
      }
    }
  }

  Future<void> _setEnabled(
    EngineLayerSnapshot layer,
    EngineLayerEffectSnapshot effect,
    bool enabled,
  ) async {
    if (effect.enabled == enabled) {
      return;
    }
    try {
      await _performEffectMutationWithUndo(
        label: 'Effect Enabled',
        layer: layer,
        refreshLayers: false,
        mutate: (engine) => engine.setLayerEffectEnabled(
          compositionId: layer.compositionId,
          layerId: layer.id,
          effectInstanceId: effect.effectInstanceId,
          enabled: enabled,
        ),
      );
    } catch (error) {
      if (mounted) {
        setState(() => _error = 'Set effect enabled failed: $error');
      }
    }
  }

  Future<void> _removeEffect(
    EngineLayerSnapshot layer,
    EngineLayerEffectSnapshot effect,
  ) async {
    try {
      await _performEffectMutationWithUndo(
        label: 'Remove Effect',
        layer: layer,
        refreshLayers: true,
        mutate: (engine) => engine.removeLayerEffect(
          compositionId: layer.compositionId,
          layerId: layer.id,
          effectInstanceId: effect.effectInstanceId,
        ),
      );
    } catch (error) {
      if (mounted) {
        setState(() => _error = 'Remove effect failed: $error');
      }
    }
  }

  Future<void> _reorderEffect({
    required EngineLayerSnapshot layer,
    required List<EngineLayerEffectSnapshot> effects,
    required int draggedEffectInstanceId,
    required int insertIndex,
  }) async {
    final fromIndex = effects.indexWhere(
      (effect) => effect.effectInstanceId == draggedEffectInstanceId,
    );
    setState(() {
      _draggedEffectInstanceId = null;
      _hoverInsertIndex = null;
    });
    if (fromIndex < 0) {
      return;
    }
    final toIndex = insertIndex > fromIndex ? insertIndex - 1 : insertIndex;
    if (toIndex < 0 || toIndex >= effects.length) {
      return;
    }
    if (fromIndex == toIndex) {
      return;
    }
    try {
      await _performEffectMutationWithUndo(
        label: 'Reorder Effect',
        layer: layer,
        refreshLayers: false,
        mutate: (engine) => engine.reorderLayerEffect(
          compositionId: layer.compositionId,
          layerId: layer.id,
          effectInstanceId: draggedEffectInstanceId,
          toEffectIndex: toIndex,
        ),
      );
    } catch (error) {
      if (mounted) {
        setState(() => _error = 'Reorder effect failed: $error');
      }
    }
  }

  void _openBrowser() {
    if (!_browserOpen) {
      setState(() => _browserOpen = true);
    }
  }

  void _closeBrowser() {
    if (_browserOpen) {
      setState(() => _browserOpen = false);
    }
  }

  void _pushRecentPackage(String packageId) {
    _recentPackageIds.remove(packageId);
    _recentPackageIds.insert(0, packageId);
    if (_recentPackageIds.length > 8) {
      _recentPackageIds.removeRange(8, _recentPackageIds.length);
    }
  }

  Future<void> _enqueueEffectTask(Future<void> Function() task) {
    final next = _effectMutationQueue.then(
      (_) => task(),
      onError: (_) => task(),
    );
    _effectMutationQueue = next.catchError((_) {});
    return next;
  }
}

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

class _EffectParameterGroup extends StatelessWidget {
  const _EffectParameterGroup({
    required this.group,
    required this.effectParameters,
    required this.readOnly,
    required this.onChanged,
    required this.onPreviewChanged,
  });

  final EngineEffectParameterGroup group;
  final Map<String, Object?> effectParameters;
  final bool readOnly;
  final ValueChanged<Map<String, Object?>> onChanged;
  final ValueChanged<Map<String, Object?>> onPreviewChanged;

  @override
  Widget build(BuildContext context) {
    final visibleParameters = [
      for (final parameter in group.parameters)
        if (_isParameterVisible(parameter, effectParameters)) parameter,
    ];
    if (visibleParameters.isEmpty) {
      return const SizedBox.shrink();
    }
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        if (group.label.isNotEmpty) ...[
          Text(group.label).xSmall.muted,
          const SizedBox(height: AppDims.gapSm),
        ],
        for (final parameter in visibleParameters)
          _ParameterRow(
            parameter: parameter,
            value: effectParameters[parameter.id],
            parameters: effectParameters,
            enabled:
                !readOnly && _isParameterEnabled(parameter, effectParameters),
            onChanged: onChanged,
            onPreviewChanged: onPreviewChanged,
          ),
      ],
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

class _ParameterRow extends StatefulWidget {
  const _ParameterRow({
    required this.parameter,
    required this.value,
    required this.parameters,
    required this.enabled,
    required this.onChanged,
    required this.onPreviewChanged,
  });

  final EngineEffectParameter parameter;
  final Object? value;
  final Map<String, Object?> parameters;
  final bool enabled;
  final ValueChanged<Map<String, Object?>> onChanged;
  final ValueChanged<Map<String, Object?>> onPreviewChanged;

  @override
  State<_ParameterRow> createState() => _ParameterRowState();
}

class _ParameterRowState extends State<_ParameterRow> {
  late final TextEditingController _controller;

  @override
  void initState() {
    super.initState();
    _controller = TextEditingController(text: _stringValue(widget.value));
  }

  @override
  void didUpdateWidget(covariant _ParameterRow oldWidget) {
    super.didUpdateWidget(oldWidget);
    final text = _stringValue(widget.value);
    if (_controller.text != text) {
      _controller.text = text;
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
    return Padding(
      padding: const EdgeInsets.only(top: AppDims.gapSm),
      child: Row(
        crossAxisAlignment: CrossAxisAlignment.center,
        children: [
          Expanded(
            child: Text(
              widget.parameter.label,
              style: TextStyle(
                color: widget.enabled
                    ? colors.foreground
                    : colors.mutedForeground.withValues(alpha: 0.7),
              ),
            ).small,
          ),
          SizedBox(width: _controlWidth, child: _control(context)),
          const SizedBox(width: AppDims.gapSm),
          Button.ghost(
            enabled: widget.enabled && !_valueEqualsDefault(),
            onPressed: () => _commit(widget.parameter.defaultValue),
            child: const Text('Reset').xSmall,
          ),
        ],
      ),
    );
  }

  double get _controlWidth => widget.parameter.type == 'vec2' ? 168 : 132;

  Widget _control(BuildContext context) {
    if (widget.parameter.type == 'bool') {
      return Align(
        alignment: Alignment.centerRight,
        child: EditorSwitch(
          value: widget.value == true,
          enabled: widget.enabled,
          onChanged: (value) => _commit(value),
        ),
      );
    }
    if (widget.parameter.type == 'enum' &&
        widget.parameter.choices.isNotEmpty) {
      return Select<Object?>(
        value: widget.value,
        enabled: widget.enabled,
        itemBuilder: (context, value) {
          final index = value is int ? value : -1;
          final label = index >= 0 && index < widget.parameter.choices.length
              ? widget.parameter.choices[index].label
              : '$value';
          return Text(label).small;
        },
        onChanged: _commit,
        popup: SelectPopup(
          items: SelectItemList(
            children: [
              for (
                var index = 0;
                index < widget.parameter.choices.length;
                index++
              )
                SelectItemButton<Object?>(
                  value: index,
                  child: Text(widget.parameter.choices[index].label).small,
                ),
            ],
          ),
        ).call,
      );
    }
    if (widget.parameter.type == 'color') {
      return _EffectColorControl(
        value: _colorValue(widget.value),
        enabled: widget.enabled,
        onChanged: _commit,
        onChanging: _preview,
      );
    }
    if (widget.parameter.type == 'vec2') {
      final values = _doubleList(widget.value, 2);
      return Row(
        children: [
          Expanded(child: _numericField(values[0], index: 0)),
          const SizedBox(width: AppDims.gapSm),
          Expanded(child: _numericField(values[1], index: 1)),
        ],
      );
    }
    final type = widget.parameter.type;
    if (type == 'float' ||
        type == 'int' ||
        type == 'angle' ||
        type == 'percent') {
      return _numericField(
        _displayNumber(_numberValue(widget.value)),
        suffix: switch (type) {
          'angle' => 'deg',
          'percent' => '%',
          _ => null,
        },
      );
    }
    return TextField(
      controller: _controller,
      enabled: widget.enabled,
      onSubmitted: (value) => _commit(_parse(value)),
    );
  }

  Widget _numericField(double value, {String? suffix, int? index}) {
    final parameter = widget.parameter;
    final type = parameter.type;
    final isInt = type == 'int';
    final isPercent = type == 'percent';
    void commit(double parsed) {
      final storageValue = _storageNumber(parsed);
      if (index == null) {
        _commit(isInt ? storageValue.round() : storageValue);
        return;
      }
      final values = _doubleList(widget.value, 2);
      values[index] = storageValue;
      _commit(List<double>.unmodifiable(values));
    }

    final field = Row(
      children: [
        Expanded(
          child: _EffectNumericField(
            value: value,
            enabled: widget.enabled,
            wholeNumbers: isInt,
            decimalPlaces: isPercent ? 1 : 2,
            step: _displayStep(parameter.step, isInt: isInt),
            min: _displayLimit(parameter.min),
            max: _displayLimit(parameter.max),
            onChanged: commit,
          ),
        ),
        if (suffix != null) ...[
          const SizedBox(width: 4),
          Text(suffix).xSmall.muted,
        ],
      ],
    );
    final min = parameter.min;
    final max = parameter.max;
    if (index != null || isInt || min == null || max == null || min >= max) {
      return field;
    }
    return Column(
      mainAxisSize: MainAxisSize.min,
      children: [
        field,
        const SizedBox(height: 4),
        SizedBox(
          height: 14,
          child: _EffectMiniSlider(
            value: value,
            min: _displayLimit(min) ?? min,
            max: _displayLimit(max) ?? max,
            step: _displayStep(parameter.step, isInt: isInt),
            enabled: widget.enabled,
            onChanged: (next) => _previewNumber(next, index: index),
            onChangeEnd: commit,
          ),
        ),
      ],
    );
  }

  Object? _parse(String text) {
    final type = widget.parameter.type;
    if (type == 'int') {
      return int.tryParse(text) ?? widget.value;
    }
    if (type == 'float' || type == 'angle') {
      return double.tryParse(text) ?? widget.value;
    }
    if (type == 'percent') {
      final parsed = double.tryParse(text);
      return parsed == null ? widget.value : parsed / 100.0;
    }
    return text;
  }

  void _commit(Object? value) {
    final next = Map<String, Object?>.from(widget.parameters);
    next[widget.parameter.id] = value;
    widget.onChanged(Map.unmodifiable(next));
  }

  void _preview(Object? value) {
    final next = Map<String, Object?>.from(widget.parameters);
    next[widget.parameter.id] = value;
    widget.onPreviewChanged(Map.unmodifiable(next));
  }

  void _previewNumber(double parsed, {int? index}) {
    final storageValue = _storageNumber(parsed);
    if (index == null) {
      _preview(
        widget.parameter.type == 'int' ? storageValue.round() : storageValue,
      );
      return;
    }
    final values = _doubleList(widget.value, 2);
    values[index] = storageValue;
    _preview(List<double>.unmodifiable(values));
  }

  String _stringValue(Object? value) {
    if (value is double) {
      return _formatNumber(_displayNumber(value));
    }
    if (value is int) {
      return _formatNumber(_displayNumber(value.toDouble()));
    }
    return value?.toString() ?? '';
  }

  String _formatNumber(double value) {
    return value
        .toStringAsFixed(widget.parameter.type == 'percent' ? 1 : 2)
        .replaceFirst(RegExp(r'\.?0+$'), '');
  }

  bool _valueEqualsDefault() {
    return _parameterValueEquals(widget.value, widget.parameter.defaultValue);
  }

  double _displayNumber(double value) {
    return widget.parameter.type == 'percent' ? value * 100.0 : value;
  }

  double _storageNumber(double value) {
    return widget.parameter.type == 'percent' ? value / 100.0 : value;
  }

  double? _displayLimit(double? value) {
    if (value == null) {
      return null;
    }
    return widget.parameter.type == 'percent' ? value * 100.0 : value;
  }

  double _displayStep(double? value, {required bool isInt}) {
    final baseStep = value ?? (isInt ? 1.0 : 0.01);
    return widget.parameter.type == 'percent' ? baseStep * 100.0 : baseStep;
  }
}

class _EffectNumericField extends StatefulWidget {
  const _EffectNumericField({
    required this.value,
    required this.enabled,
    required this.wholeNumbers,
    required this.decimalPlaces,
    required this.step,
    required this.min,
    required this.max,
    required this.onChanged,
  });

  final double value;
  final bool enabled;
  final bool wholeNumbers;
  final int decimalPlaces;
  final double step;
  final double? min;
  final double? max;
  final ValueChanged<double> onChanged;

  @override
  State<_EffectNumericField> createState() => _EffectNumericFieldState();
}

class _EffectNumericFieldState extends State<_EffectNumericField> {
  late final TextEditingController _controller;

  @override
  void initState() {
    super.initState();
    _controller = TextEditingController(text: _format(widget.value));
  }

  @override
  void didUpdateWidget(covariant _EffectNumericField oldWidget) {
    super.didUpdateWidget(oldWidget);
    final text = _format(widget.value);
    if (_controller.text != text) {
      _controller.text = text;
    }
  }

  @override
  void dispose() {
    _controller.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    return DragInputField(
      controller: _controller,
      enabled: widget.enabled,
      wholeNumbers: widget.wholeNumbers,
      decimalPlaces: widget.decimalPlaces,
      step: widget.step,
      min: widget.min,
      max: widget.max,
      textAlign: TextAlign.right,
      inlineEditing: true,
      onChanged: (_) {},
      onSubmitted: (text) {
        final parsed = double.tryParse(text.trim());
        if (parsed != null) {
          widget.onChanged(parsed);
        }
      },
    );
  }

  String _format(double value) {
    return value
        .toStringAsFixed(widget.decimalPlaces)
        .replaceFirst(RegExp(r'\.?0+$'), '');
  }
}

class _EffectMiniSlider extends StatefulWidget {
  const _EffectMiniSlider({
    required this.value,
    required this.min,
    required this.max,
    required this.enabled,
    required this.onChanged,
    required this.onChangeEnd,
    this.step,
  });

  final double value;
  final double min;
  final double max;
  final bool enabled;
  final double? step;
  final ValueChanged<double> onChanged;
  final ValueChanged<double> onChangeEnd;

  @override
  State<_EffectMiniSlider> createState() => _EffectMiniSliderState();
}

class _EffectMiniSliderState extends State<_EffectMiniSlider> {
  double? _activeValue;

  double get _effectiveValue => _activeValue ?? widget.value;

  @override
  void didUpdateWidget(covariant _EffectMiniSlider oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (_activeValue != null &&
        (_activeValue! - widget.value).abs() < 0.000001) {
      _activeValue = null;
    }
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final normalized =
        ((_effectiveValue - widget.min) / (widget.max - widget.min)).clamp(
          0.0,
          1.0,
        );
    final active = widget.enabled ? colors.primary : colors.mutedForeground;
    return LayoutBuilder(
      builder: (context, constraints) {
        final width = constraints.maxWidth;
        final thumbLeft = width <= 8
            ? 0.0
            : (normalized * width - 4).clamp(0.0, width - 8);
        return GestureDetector(
          behavior: HitTestBehavior.opaque,
          onTapDown: widget.enabled
              ? (details) {
                  final nextValue = _resolve(details.localPosition.dx, width);
                  _emit(nextValue);
                  widget.onChangeEnd(nextValue);
                }
              : null,
          onHorizontalDragStart: widget.enabled
              ? (details) => _emit(_resolve(details.localPosition.dx, width))
              : null,
          onHorizontalDragUpdate: widget.enabled
              ? (details) => _emit(_resolve(details.localPosition.dx, width))
              : null,
          onHorizontalDragEnd: widget.enabled
              ? (_) => widget.onChangeEnd(_effectiveValue)
              : null,
          onHorizontalDragCancel: widget.enabled
              ? () => widget.onChangeEnd(_effectiveValue)
              : null,
          child: MouseRegion(
            cursor: widget.enabled
                ? SystemMouseCursors.click
                : SystemMouseCursors.basic,
            child: Stack(
              alignment: Alignment.centerLeft,
              children: [
                Container(
                  height: 3,
                  decoration: BoxDecoration(
                    color: colors.muted.withValues(alpha: 0.7),
                    borderRadius: BorderRadius.circular(999),
                  ),
                ),
                FractionallySizedBox(
                  widthFactor: normalized,
                  child: Container(
                    height: 3,
                    decoration: BoxDecoration(
                      color: active,
                      borderRadius: BorderRadius.circular(999),
                    ),
                  ),
                ),
                Positioned(
                  left: thumbLeft,
                  child: Container(
                    width: 8,
                    height: 8,
                    decoration: BoxDecoration(
                      color: active,
                      shape: BoxShape.circle,
                    ),
                  ),
                ),
              ],
            ),
          ),
        );
      },
    );
  }

  void _emit(double nextValue) {
    if ((_effectiveValue - nextValue).abs() < 0.000001) {
      return;
    }
    setState(() => _activeValue = nextValue);
    widget.onChanged(nextValue);
  }

  double _resolve(double dx, double width) {
    if (width <= 0) {
      return widget.value;
    }
    final normalized = (dx / width).clamp(0.0, 1.0);
    final raw = widget.min + normalized * (widget.max - widget.min);
    final snap = widget.step;
    if (snap == null || snap <= 0) {
      return raw;
    }
    return (raw / snap).round() * snap;
  }
}

class _EffectColorControl extends StatefulWidget {
  const _EffectColorControl({
    required this.value,
    required this.enabled,
    required this.onChanged,
    required this.onChanging,
  });

  final List<double> value;
  final bool enabled;
  final ValueChanged<Object?> onChanged;
  final ValueChanged<Object?> onChanging;

  @override
  State<_EffectColorControl> createState() => _EffectColorControlState();
}

class _EffectColorControlState extends State<_EffectColorControl> {
  final Object _pickerRegionGroupId = Object();
  final GlobalKey<OverlayHandlerStateMixin> _pickerOverlayKey =
      GlobalKey<OverlayHandlerStateMixin>(debugLabel: 'effect-color-picker');
  OverlayCompleter<void>? _pickerCompleter;

  @override
  void dispose() {
    final completer = _pickerCompleter;
    if (completer != null && !completer.isCompleted) {
      unawaited(_pickerOverlayKey.currentState?.close(true) ?? Future.value());
    }
    _pickerCompleter = null;
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final color = _colorDerivativeFromLinear(widget.value);
    return TapRegion(
      groupId: _pickerRegionGroupId,
      child: GestureDetector(
        onTap: widget.enabled ? () => _openColorPicker(context) : null,
        child: MouseRegion(
          cursor: widget.enabled
              ? SystemMouseCursors.click
              : SystemMouseCursors.basic,
          child: Container(
            height: 22,
            decoration: BoxDecoration(
              color: color.toColor(),
              border: Border.all(color: ColorScheme.of(context).border),
              borderRadius: BorderRadius.circular(5),
            ),
          ),
        ),
      ),
    );
  }

  void _openColorPicker(BuildContext context) {
    if (_pickerCompleter != null && !_pickerCompleter!.isCompleted) {
      _pickerOverlayKey.currentState?.anchorContext = context;
      return;
    }
    _pickerCompleter = showPopover(
      context: context,
      alignment: Alignment.topLeft,
      anchorAlignment: Alignment.bottomLeft,
      key: _pickerOverlayKey,
      widthConstraint: PopoverConstraint.intrinsic,
      heightConstraint: PopoverConstraint.flexible,
      modal: false,
      regionGroupId: _pickerRegionGroupId,
      handler: OverlayHandler.popover,
      builder: (context) => TapRegion(
        groupId: _pickerRegionGroupId,
        child: ColorPickerPanel(
          value: _colorDerivativeFromLinear(widget.value),
          onChanging: (color) => widget.onChanging(_linearFromColor(color)),
          onChanged: (color) => widget.onChanged(_linearFromColor(color)),
        ),
      ),
    );
    final completer = _pickerCompleter!;
    unawaited(
      completer.animationFuture.then((_) {
        if (identical(_pickerCompleter, completer)) {
          _pickerCompleter = null;
        }
      }),
    );
  }
}

EngineLayerEffectStackSnapshot _copyStackWithEffectParameters(
  EngineLayerEffectStackSnapshot stack,
  int effectInstanceId,
  Map<String, Object?> parameters,
) {
  return EngineLayerEffectStackSnapshot(
    compositionId: stack.compositionId,
    layerId: stack.layerId,
    effects: List<EngineLayerEffectSnapshot>.unmodifiable([
      for (final effect in stack.effects)
        if (effect.effectInstanceId == effectInstanceId)
          EngineLayerEffectSnapshot(
            compositionId: effect.compositionId,
            layerId: effect.layerId,
            effectInstanceId: effect.effectInstanceId,
            orderIndex: effect.orderIndex,
            effectId: effect.effectId,
            effectVersion: effect.effectVersion,
            enabled: effect.enabled,
            parameters: Map<String, Object?>.unmodifiable(parameters),
          )
        else
          effect,
    ]),
  );
}

bool _isParameterVisible(
  EngineEffectParameter parameter,
  Map<String, Object?> parameters,
) {
  return _evaluateEnabledWhen(parameter.enabledWhen, parameters);
}

bool _isParameterEnabled(
  EngineEffectParameter parameter,
  Map<String, Object?> parameters,
) {
  return _evaluateEnabledWhen(parameter.enabledWhen, parameters);
}

bool _evaluateEnabledWhen(Object? condition, Map<String, Object?> parameters) {
  if (condition == null || condition is! Map) {
    return true;
  }
  final all = condition['all'];
  if (all is List) {
    return all.every((entry) => _evaluateEnabledWhen(entry, parameters));
  }
  final any = condition['any'];
  if (any is List) {
    return any.any((entry) => _evaluateEnabledWhen(entry, parameters));
  }
  final paramId = condition['param'];
  if (paramId is! String) {
    return true;
  }
  final value = parameters[paramId];
  if (condition.containsKey('eq')) {
    return _parameterValueEquals(value, condition['eq']);
  }
  if (condition.containsKey('neq')) {
    return !_parameterValueEquals(value, condition['neq']);
  }
  if (condition.containsKey('in')) {
    final values = condition['in'];
    return values is List &&
        values.any((entry) => _parameterValueEquals(value, entry));
  }
  if (condition.containsKey('notIn')) {
    final values = condition['notIn'];
    return values is List &&
        !values.any((entry) => _parameterValueEquals(value, entry));
  }
  final numericValue = _numberValue(value);
  if (condition.containsKey('gt')) {
    return numericValue > _numberValue(condition['gt']);
  }
  if (condition.containsKey('gte')) {
    return numericValue >= _numberValue(condition['gte']);
  }
  if (condition.containsKey('lt')) {
    return numericValue < _numberValue(condition['lt']);
  }
  if (condition.containsKey('lte')) {
    return numericValue <= _numberValue(condition['lte']);
  }
  return true;
}

bool _parameterValueEquals(Object? left, Object? right) {
  if (left is num && right is num) {
    return (left.toDouble() - right.toDouble()).abs() < 0.000001;
  }
  if (left is List && right is List && left.length == right.length) {
    for (var index = 0; index < left.length; index += 1) {
      if (!_parameterValueEquals(left[index], right[index])) {
        return false;
      }
    }
    return true;
  }
  return left == right;
}

bool _parameterMapsEqual(
  Map<String, Object?> left,
  Map<String, Object?> right,
) {
  if (identical(left, right)) {
    return true;
  }
  if (left.length != right.length) {
    return false;
  }
  for (final entry in left.entries) {
    if (!right.containsKey(entry.key) ||
        !_parameterValueEquals(entry.value, right[entry.key])) {
      return false;
    }
  }
  return true;
}

double _numberValue(Object? value) {
  return value is num ? value.toDouble() : 0.0;
}

List<double> _doubleList(Object? value, int count) {
  if (value is List && value.length == count) {
    return [for (final entry in value) entry is num ? entry.toDouble() : 0.0];
  }
  return List<double>.filled(count, 0.0);
}

List<double> _colorValue(Object? value) => _doubleList(value, 4);

ColorDerivative _colorDerivativeFromLinear(List<double> value) {
  int channel(double component) => (component.clamp(0.0, 1.0) * 255).round();
  return ColorDerivative.fromColor(
    Color.fromRGBO(
      channel(value[0]),
      channel(value[1]),
      channel(value[2]),
      value[3].clamp(0.0, 1.0),
    ),
  );
}

List<double> _linearFromColor(ColorDerivative color) {
  final rgba = color.toColor();
  return <double>[rgba.r, rgba.g, rgba.b, rgba.a];
}
