import 'dart:async';
import 'dart:typed_data';

import 'package:animation_app/features/editor_shell/application/editor_history_controller.dart';
import 'package:animation_app/features/editor_shell/application/native_undo_token_history.dart';
import 'package:animation_app/features/right_panel/presentation/effects_browser.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';
import 'package:animation_app/shared/engine/engine_effect_animation.dart';
import 'package:animation_app/shared/engine/engine_effect_parameter_utils.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/animated_property_editor.dart';
import 'package:animation_app/shared/ui/effect_parameter_value_editor.dart';
import 'package:animation_app/shared/ui/editor_switch.dart';
import 'package:flutter/material.dart' as m;
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

part 'right_fx_panel_stack_widgets.dart';
part 'right_fx_panel_parameter_widgets.dart';
part 'right_fx_panel_parameter_utils.dart';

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
  late final EngineService _engine;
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
    _engine = ref.read(engineServiceProvider.notifier);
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
    final beforeToken = _pendingEffectDraft?.beforeToken;
    if (beforeToken != null) {
      releaseNativeUndoTokenBestEffort(_engine, beforeToken);
    }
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
                  layer: activeLayer,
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
