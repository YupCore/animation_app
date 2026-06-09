import 'dart:async';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/application/timeline_selection_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';
import 'package:animation_app/shared/engine/engine_layer_effect_snapshot.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/theme/icons.dart';
import 'package:animation_app/shared/ui/app_tooltip.dart';
import 'package:animation_app/shared/ui/drag_input_field.dart';
import 'package:animation_app/shared/ui/editor_switch.dart';
import 'package:animation_app/shared/ui/layer_transform_editor.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_riverpod/misc.dart' show ProviderListenable;
import 'package:flutter_svg/flutter_svg.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart'
    hide Column, Expanded, Positioned, Row, Stack;

const _kFastBlurDefaults = (
  radiusX: 1.0,
  radiusY: 1.0,
  repeatEdge: 1.0,
  blendOpacity: 1.0,
);

const _kFastBlurParameters = <_FxParameterDefinition>[
  _FxParameterDefinition.numeric(
    parameterIndex: 0,
    label: 'Radius X',
    minStored: 0.0,
    maxStored: 24.0,
    defaultStoredValue: 1.0,
    stepStored: 0.1,
    decimalPlaces: 2,
  ),
  _FxParameterDefinition.numeric(
    parameterIndex: 1,
    label: 'Radius Y',
    minStored: 0.0,
    maxStored: 24.0,
    defaultStoredValue: 1.0,
    stepStored: 0.1,
    decimalPlaces: 2,
  ),
  _FxParameterDefinition.toggle(
    parameterIndex: 2,
    label: 'Repeat Edge Pixels',
    defaultStoredValue: 1.0,
  ),
  _FxParameterDefinition.numeric(
    parameterIndex: 3,
    label: 'Blend Opacity',
    minStored: 0.0,
    maxStored: 1.0,
    defaultStoredValue: 1.0,
    stepStored: 0.01,
    decimalPlaces: 0,
    displayScale: 100.0,
    suffix: '%',
  ),
];

class RightFxPanel extends ConsumerStatefulWidget {
  const RightFxPanel({super.key});

  @override
  ConsumerState<RightFxPanel> createState() => _RightFxPanelState();
}

class _RightFxPanelState extends ConsumerState<RightFxPanel> {
  ProviderSubscription<_ActiveFxLayerContext?>? _layerSubscription;
  EngineLayerEffectStackSnapshot? _effectStack;
  String? _errorMessage;
  bool _loading = false;
  int _loadGeneration = 0;
  Set<int> _expandedEffectIndices = <int>{};

  @override
  void initState() {
    super.initState();
    _layerSubscription = ref.listenManual<_ActiveFxLayerContext?>(
      _activeFxLayerSelection(),
      (_, next) => _handleActiveLayerChanged(next),
      fireImmediately: true,
    );
  }

  @override
  void dispose() {
    _layerSubscription?.close();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final activeLayer = ref.watch(_activeFxLayerSelection());
    if (activeLayer == null) {
      return ColoredBox(
        color: colors.panel,
        child: const Center(child: Text('No layer selected.')),
      );
    }

    return ColoredBox(
      color: colors.panel,
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          _FxPanelToolbar(
            layerName: activeLayer.name,
            canAddEffect: !activeLayer.locked,
            loading: _loading,
            onAddFastBlur: _loading
                ? null
                : () {
                    unawaited(_addFastBlur(activeLayer));
                  },
          ),
          Expanded(
            child: _buildBody(
              context,
              colors: colors,
              activeLayer: activeLayer,
            ),
          ),
        ],
      ),
    );
  }

  Widget _buildBody(
    BuildContext context, {
    required ColorScheme colors,
    required _ActiveFxLayerContext activeLayer,
  }) {
    if (_loading && _effectStack == null) {
      return const Center(child: Text('Loading effects...'));
    }
    if (_errorMessage != null && _effectStack == null) {
      return Center(
        child: Padding(
          padding: const EdgeInsets.all(AppDims.panelPadLg),
          child: Column(
            mainAxisSize: MainAxisSize.min,
            children: [
              Text(_errorMessage!).small.foreground,
              const SizedBox(height: AppDims.gapLg),
              Button.primary(
                onPressed: () {
                  unawaited(
                    _reloadEffectStack(activeLayer, preserveExpanded: true),
                  );
                },
                child: const Text('Retry'),
              ),
            ],
          ),
        ),
      );
    }

    final stack = _effectStack;
    final effects = stack?.effects ?? const <EngineLayerEffectSnapshot>[];
    if (effects.isEmpty) {
      return Center(
        child: Padding(
          padding: const EdgeInsets.all(AppDims.panelPadLg),
          child: Column(
            mainAxisSize: MainAxisSize.min,
            children: [
              const Text('No effects on the selected layer.'),
              if (_errorMessage != null) ...[
                const SizedBox(height: AppDims.gapMd),
                Text(_errorMessage!).xSmall.muted,
              ],
            ],
          ),
        ),
      );
    }

    return SingleChildScrollView(
      key: const ValueKey('fx-panel-scroll-view'),
      padding: const EdgeInsets.fromLTRB(
        AppDims.gapLg,
        AppDims.gapLg,
        AppDims.gapLg,
        AppDims.panelPadLg,
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          if (_errorMessage != null) ...[
            _FxInlineError(message: _errorMessage!),
            const SizedBox(height: AppDims.gapLg),
          ],
          for (final effect in effects) ...[
            _FxEffectCard(
              key: ValueKey('fx-effect-${effect.effectIndex}-card'),
              effect: effect,
              expanded: _expandedEffectIndices.contains(effect.effectIndex),
              readOnly: activeLayer.locked,
              onToggleExpanded: () => _toggleExpanded(effect.effectIndex),
              onToggleEnabled: (enabled) {
                unawaited(_setEffectEnabled(activeLayer, effect, enabled));
              },
              onReset: () {
                unawaited(_resetEffect(activeLayer, effect));
              },
              onRemove: () {
                unawaited(_removeEffect(activeLayer, effect));
              },
              children: _buildEffectParameterRows(activeLayer, effect),
            ),
            const SizedBox(height: AppDims.gapLg),
          ],
        ],
      ),
    );
  }

  List<Widget> _buildEffectParameterRows(
    _ActiveFxLayerContext activeLayer,
    EngineLayerEffectSnapshot effect,
  ) {
    if (effect.effectType != EngineEffectType.fastBlur.value) {
      return const [
        Padding(
          padding: EdgeInsets.all(AppDims.panelPad),
          child: Text('Unsupported effect type.'),
        ),
      ];
    }
    return [
      for (final definition in _kFastBlurParameters)
        definition.isToggle
            ? _FxToggleParameterRow(
                key: ValueKey(
                  'fx-effect-${effect.effectIndex}-parameter-${definition.parameterIndex}',
                ),
                layer: activeLayer,
                effect: effect,
                definition: definition,
                readOnly: activeLayer.locked,
                onCommit: (value) => _commitStaticOrAnimatedParameterValue(
                  activeLayer,
                  effect,
                  definition,
                  value,
                ),
                onToggleAnimation: (currentValue) => _toggleParameterAnimation(
                  activeLayer,
                  effect,
                  definition,
                  currentValue,
                ),
                onToggleKeyframe: (currentValue) => _toggleParameterKeyframe(
                  activeLayer,
                  effect,
                  definition,
                  currentValue,
                ),
              )
            : _FxNumericParameterRow(
                key: ValueKey(
                  'fx-effect-${effect.effectIndex}-parameter-${definition.parameterIndex}',
                ),
                layer: activeLayer,
                effect: effect,
                definition: definition,
                readOnly: activeLayer.locked,
                onCommit: (value) => _commitStaticOrAnimatedParameterValue(
                  activeLayer,
                  effect,
                  definition,
                  value,
                ),
                onReset: () => _resetParameter(activeLayer, effect, definition),
                onToggleAnimation: (currentValue) => _toggleParameterAnimation(
                  activeLayer,
                  effect,
                  definition,
                  currentValue,
                ),
                onToggleKeyframe: (currentValue) => _toggleParameterKeyframe(
                  activeLayer,
                  effect,
                  definition,
                  currentValue,
                ),
              ),
    ];
  }

  void _handleActiveLayerChanged(_ActiveFxLayerContext? next) {
    if (next == null) {
      setState(() {
        _effectStack = null;
        _errorMessage = null;
        _loading = false;
        _expandedEffectIndices = <int>{};
      });
      return;
    }
    _reloadEffectStack(next, preserveExpanded: false);
  }

  void _toggleExpanded(int effectIndex) {
    setState(() {
      if (_expandedEffectIndices.contains(effectIndex)) {
        _expandedEffectIndices.remove(effectIndex);
      } else {
        _expandedEffectIndices.add(effectIndex);
      }
    });
  }

  Future<void> _reloadEffectStack(
    _ActiveFxLayerContext layer, {
    required bool preserveExpanded,
  }) async {
    final generation = ++_loadGeneration;
    setState(() {
      _loading = true;
      if (!preserveExpanded) {
        _errorMessage = null;
      }
    });
    try {
      final stack = await ref
          .read(engineServiceProvider.notifier)
          .getLayerEffectStack(layer.compositionId, layer.layerId);
      if (!mounted || generation != _loadGeneration) {
        return;
      }
      final previousIndices = {
        for (final effect in _effectStack?.effects ?? const [])
          effect.effectIndex,
      };
      final nextIndices = {
        for (final effect in stack.effects) effect.effectIndex,
      };
      setState(() {
        _effectStack = stack;
        _loading = false;
        _errorMessage = null;
        _expandedEffectIndices = preserveExpanded
            ? {
                for (final effectIndex in nextIndices)
                  if (_expandedEffectIndices.contains(effectIndex) ||
                      !previousIndices.contains(effectIndex))
                    effectIndex,
              }
            : nextIndices;
      });
    } catch (error) {
      if (!mounted || generation != _loadGeneration) {
        return;
      }
      setState(() {
        _loading = false;
        _errorMessage = 'Effect stack refresh failed: $error';
        if (!preserveExpanded) {
          _effectStack = null;
          _expandedEffectIndices = <int>{};
        }
      });
    }
  }

  Future<void> _refreshTimelineAndEffects(_ActiveFxLayerContext layer) async {
    await ref
        .read(timelinePanelControllerProvider.notifier)
        .refreshActiveCompositionLayers();
    await _reloadEffectStack(layer, preserveExpanded: true);
  }

  Future<void> _addFastBlur(_ActiveFxLayerContext layer) async {
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .addLayerEffect(
            compositionId: layer.compositionId,
            layerId: layer.layerId,
            effectType: EngineEffectType.fastBlur,
            param0: _kFastBlurDefaults.radiusX,
            param1: _kFastBlurDefaults.radiusY,
            param2: _kFastBlurDefaults.repeatEdge,
            param3: _kFastBlurDefaults.blendOpacity,
          );
      await _refreshTimelineAndEffects(layer);
    } catch (error) {
      setState(() {
        _errorMessage = 'Add effect failed: $error';
      });
    }
  }

  Future<void> _removeEffect(
    _ActiveFxLayerContext layer,
    EngineLayerEffectSnapshot effect,
  ) async {
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .removeLayerEffect(
            compositionId: layer.compositionId,
            layerId: layer.layerId,
            effectIndex: effect.effectIndex,
          );
      await _refreshTimelineAndEffects(layer);
    } catch (error) {
      setState(() {
        _errorMessage = 'Remove effect failed: $error';
      });
    }
  }

  Future<void> _setEffectEnabled(
    _ActiveFxLayerContext layer,
    EngineLayerEffectSnapshot effect,
    bool enabled,
  ) async {
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .setLayerEffectEnabled(
            compositionId: layer.compositionId,
            layerId: layer.layerId,
            effectIndex: effect.effectIndex,
            enabled: enabled,
          );
      await _refreshTimelineAndEffects(layer);
    } catch (error) {
      setState(() {
        _errorMessage = 'Toggle effect failed: $error';
      });
    }
  }

  Future<void> _resetEffect(
    _ActiveFxLayerContext layer,
    EngineLayerEffectSnapshot effect,
  ) async {
    try {
      if (!effect.enabled) {
        await ref
            .read(engineServiceProvider.notifier)
            .setLayerEffectEnabled(
              compositionId: layer.compositionId,
              layerId: layer.layerId,
              effectIndex: effect.effectIndex,
              enabled: true,
            );
      }
      for (final definition in _kFastBlurParameters) {
        await _commitParameterValue(
          layer,
          effect,
          definition,
          definition.defaultStoredValue,
          reloadAfter: false,
        );
      }
      await _refreshTimelineAndEffects(layer);
    } catch (error) {
      setState(() {
        _errorMessage = 'Reset effect failed: $error';
      });
    }
  }

  Future<void> _resetParameter(
    _ActiveFxLayerContext layer,
    EngineLayerEffectSnapshot effect,
    _FxParameterDefinition definition,
  ) {
    return _commitStaticOrAnimatedParameterValue(
      layer,
      effect,
      definition,
      definition.defaultStoredValue,
    );
  }

  Future<void> _commitStaticOrAnimatedParameterValue(
    _ActiveFxLayerContext layer,
    EngineLayerEffectSnapshot effect,
    _FxParameterDefinition definition,
    double storedValue,
  ) {
    return _commitParameterValue(
      layer,
      effect,
      definition,
      storedValue,
      reloadAfter: true,
    );
  }

  Future<void> _commitParameterValue(
    _ActiveFxLayerContext layer,
    EngineLayerEffectSnapshot effect,
    _FxParameterDefinition definition,
    double storedValue, {
    required bool reloadAfter,
  }) async {
    final propertyId = TimelineAnimatedPropertyId.fromEffectParameter(
      slotIndex: effect.effectIndex,
      componentIndex: definition.parameterIndex,
    );
    final groups =
        ref
            .read(timelinePanelControllerProvider)
            .animatedPropertyGroupsByLayerId[layer.layerId] ??
        const [];
    final clampedValue = definition.clampStored(storedValue);
    try {
      if (timelinePropertyIsAnimated(groups: groups, propertyId: propertyId)) {
        final activeFrame = ref
            .read(timelinePanelControllerProvider)
            .activeFrame;
        await ref
            .read(engineServiceProvider.notifier)
            .setLayerEffectKeyframe(
              compositionId: layer.compositionId,
              layerId: layer.layerId,
              effectIndex: effect.effectIndex,
              parameterIndex: definition.parameterIndex,
              frameIndex: activeFrame,
              value: clampedValue,
            );
      } else {
        final nextParams = _effectParamsForUpdate(
          effect,
          definition.parameterIndex,
          clampedValue,
        );
        await ref
            .read(engineServiceProvider.notifier)
            .updateLayerEffect(
              compositionId: layer.compositionId,
              layerId: layer.layerId,
              effectIndex: effect.effectIndex,
              effectType: _effectTypeForSnapshot(effect),
              enabled: effect.enabled,
              param0: nextParams.$1,
              param1: nextParams.$2,
              param2: nextParams.$3,
              param3: nextParams.$4,
            );
      }
      if (reloadAfter) {
        await _refreshTimelineAndEffects(layer);
      }
    } catch (error) {
      setState(() {
        _errorMessage = 'Update effect parameter failed: $error';
      });
    }
  }

  Future<void> _toggleParameterAnimation(
    _ActiveFxLayerContext layer,
    EngineLayerEffectSnapshot effect,
    _FxParameterDefinition definition,
    double currentValue,
  ) async {
    final propertyId = TimelineAnimatedPropertyId.fromEffectParameter(
      slotIndex: effect.effectIndex,
      componentIndex: definition.parameterIndex,
    );
    final groups =
        ref
            .read(timelinePanelControllerProvider)
            .animatedPropertyGroupsByLayerId[layer.layerId] ??
        const [];
    final controller = ref.read(timelinePanelControllerProvider.notifier);
    final activeLayer = _activeLayerSnapshot();
    if (activeLayer == null) {
      return;
    }
    try {
      if (timelinePropertyIsAnimated(groups: groups, propertyId: propertyId)) {
        await controller.toggleAnimatedPropertyForLayer(
          layer: activeLayer,
          propertyId: propertyId,
        );
      } else {
        await ref
            .read(engineServiceProvider.notifier)
            .setLayerEffectKeyframe(
              compositionId: layer.compositionId,
              layerId: layer.layerId,
              effectIndex: effect.effectIndex,
              parameterIndex: definition.parameterIndex,
              frameIndex: ref.read(timelinePanelControllerProvider).activeFrame,
              value: definition.clampStored(currentValue),
            );
        await controller.refreshActiveCompositionLayers();
        ref.read(timelineSelectionControllerProvider.notifier).selectProperty(
          layerId: layer.layerId,
          propertyId: propertyId,
        );
      }
      await _reloadEffectStack(layer, preserveExpanded: true);
    } catch (error) {
      setState(() {
        _errorMessage = 'Toggle animation failed: $error';
      });
    }
  }

  Future<void> _toggleParameterKeyframe(
    _ActiveFxLayerContext layer,
    EngineLayerEffectSnapshot effect,
    _FxParameterDefinition definition,
    double currentValue,
  ) async {
    final propertyId = TimelineAnimatedPropertyId.fromEffectParameter(
      slotIndex: effect.effectIndex,
      componentIndex: definition.parameterIndex,
    );
    final groups =
        ref
            .read(timelinePanelControllerProvider)
            .animatedPropertyGroupsByLayerId[layer.layerId] ??
        const [];
    final controller = ref.read(timelinePanelControllerProvider.notifier);
    final activeLayer = _activeLayerSnapshot();
    if (activeLayer == null) {
      return;
    }
    try {
      if (timelinePropertyIsAnimated(groups: groups, propertyId: propertyId)) {
        await controller.togglePropertyKeyAtCurrentFrame(
          layer: activeLayer,
          propertyId: propertyId,
        );
      } else {
        await ref
            .read(engineServiceProvider.notifier)
            .setLayerEffectKeyframe(
              compositionId: layer.compositionId,
              layerId: layer.layerId,
              effectIndex: effect.effectIndex,
              parameterIndex: definition.parameterIndex,
              frameIndex: ref.read(timelinePanelControllerProvider).activeFrame,
              value: definition.clampStored(currentValue),
            );
        await controller.refreshActiveCompositionLayers();
        ref.read(timelineSelectionControllerProvider.notifier).selectProperty(
          layerId: layer.layerId,
          propertyId: propertyId,
        );
      }
      await _reloadEffectStack(layer, preserveExpanded: true);
    } catch (error) {
      setState(() {
        _errorMessage = 'Toggle keyframe failed: $error';
      });
    }
  }

  EngineLayerSnapshot? _activeLayerSnapshot() {
    final state = ref.read(timelinePanelControllerProvider);
    final activeLayerId = state.activeLayerId;
    for (final layer in state.layers) {
      if (layer.id == activeLayerId) {
        return layer;
      }
    }
    return null;
  }
}

class _FxPanelToolbar extends StatelessWidget {
  const _FxPanelToolbar({
    required this.layerName,
    required this.canAddEffect,
    required this.loading,
    required this.onAddFastBlur,
  });

  final String layerName;
  final bool canAddEffect;
  final bool loading;
  final VoidCallback? onAddFastBlur;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return DecoratedBox(
      decoration: BoxDecoration(
        color: colors.rightPanelHeader,
        border: Border(bottom: BorderSide(color: colors.editorControlBorder)),
      ),
      child: Padding(
        padding: const EdgeInsets.fromLTRB(
          AppDims.panelPadLg,
          AppDims.panelPad,
          AppDims.panelPadLg,
          AppDims.panelPad,
        ),
        child: Row(
          children: [
            Expanded(
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  const Text('Effects').small.medium.foreground,
                  Text(layerName).xSmall.muted.singleLine.ellipsis,
                ],
              ),
            ),
            Button.primary(
              key: const ValueKey('fx-add-fast-blur'),
              onPressed: canAddEffect && !loading ? onAddFastBlur : null,
              child: const Text('Add Fast Blur'),
            ),
          ],
        ),
      ),
    );
  }
}

class _FxEffectCard extends StatelessWidget {
  const _FxEffectCard({
    required this.effect,
    required this.expanded,
    required this.readOnly,
    required this.onToggleExpanded,
    required this.onToggleEnabled,
    required this.onReset,
    required this.onRemove,
    required this.children,
    super.key,
  });

  final EngineLayerEffectSnapshot effect;
  final bool expanded;
  final bool readOnly;
  final VoidCallback onToggleExpanded;
  final ValueChanged<bool> onToggleEnabled;
  final VoidCallback onReset;
  final VoidCallback onRemove;
  final List<Widget> children;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return DecoratedBox(
      decoration: BoxDecoration(
        color: colors.editorSectionSurface,
        borderRadius: BorderRadius.circular(AppDims.radius),
        border: Border.all(color: colors.editorControlBorder),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          _FxEffectHeader(
            key: ValueKey('fx-effect-${effect.effectIndex}-header'),
            effect: effect,
            expanded: expanded,
            readOnly: readOnly,
            onToggleExpanded: onToggleExpanded,
            onToggleEnabled: onToggleEnabled,
            onReset: onReset,
            onRemove: onRemove,
          ),
          if (expanded)
            Padding(
              padding: const EdgeInsets.fromLTRB(
                AppDims.panelPad,
                0,
                AppDims.panelPad,
                AppDims.panelPad,
              ),
              child: Column(children: children),
            ),
        ],
      ),
    );
  }
}

class _FxEffectHeader extends StatefulWidget {
  const _FxEffectHeader({
    required this.effect,
    required this.expanded,
    required this.readOnly,
    required this.onToggleExpanded,
    required this.onToggleEnabled,
    required this.onReset,
    required this.onRemove,
    super.key,
  });

  final EngineLayerEffectSnapshot effect;
  final bool expanded;
  final bool readOnly;
  final VoidCallback onToggleExpanded;
  final ValueChanged<bool> onToggleEnabled;
  final VoidCallback onReset;
  final VoidCallback onRemove;

  @override
  State<_FxEffectHeader> createState() => _FxEffectHeaderState();
}

class _FxEffectHeaderState extends State<_FxEffectHeader> {
  bool _hovered = false;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return MouseRegion(
      onEnter: (_) => setState(() => _hovered = true),
      onExit: (_) => setState(() => _hovered = false),
      child: DecoratedBox(
        decoration: BoxDecoration(
          color: _hovered ? colors.editorSubsectionSurface : Colors.transparent,
          borderRadius: const BorderRadius.vertical(
            top: Radius.circular(AppDims.radius),
          ),
        ),
        child: Padding(
          padding: const EdgeInsets.symmetric(
            horizontal: AppDims.panelPad,
            vertical: AppDims.panelPad,
          ),
          child: Row(
            children: [
              _FxIconButton(
                key: ValueKey(
                  'fx-effect-${widget.effect.effectIndex}-disclosure',
                ),
                tooltip: widget.expanded ? 'Collapse effect' : 'Expand effect',
                onPressed: widget.onToggleExpanded,
                child: Icon(
                  widget.expanded
                      ? LucideIcons.chevronDown
                      : LucideIcons.chevronRight,
                  size: 12,
                ),
              ),
              const SizedBox(width: AppDims.gapSm),
              _FxCheckbox(
                key: ValueKey('fx-effect-${widget.effect.effectIndex}-enabled'),
                value: widget.effect.enabled,
                enabled: !widget.readOnly,
                onChanged: widget.onToggleEnabled,
              ),
              const SizedBox(width: AppDims.gapMd),
              Expanded(
                child: Text(
                  _effectLabel(widget.effect),
                  style: TextStyle(
                    fontSize: 12,
                    fontWeight: FontWeight.w600,
                    color: colors.foreground,
                  ),
                ),
              ),
              _FxIconButton(
                key: ValueKey('fx-effect-${widget.effect.effectIndex}-reset'),
                tooltip: 'Reset effect',
                enabled: !widget.readOnly,
                onPressed: widget.onReset,
                child: const Icon(LucideIcons.rotateCcw, size: 12),
              ),
              const SizedBox(width: 2),
              _FxIconButton(
                key: ValueKey('fx-effect-${widget.effect.effectIndex}-remove'),
                tooltip: 'Remove effect',
                enabled: !widget.readOnly,
                onPressed: widget.onRemove,
                child: const Icon(LucideIcons.trash2, size: 12),
              ),
            ],
          ),
        ),
      ),
    );
  }
}

class _FxToggleParameterRow extends ConsumerWidget {
  const _FxToggleParameterRow({
    required this.layer,
    required this.effect,
    required this.definition,
    required this.readOnly,
    required this.onCommit,
    required this.onToggleAnimation,
    required this.onToggleKeyframe,
    super.key,
  });

  final _ActiveFxLayerContext layer;
  final EngineLayerEffectSnapshot effect;
  final _FxParameterDefinition definition;
  final bool readOnly;
  final Future<void> Function(double value) onCommit;
  final Future<void> Function(double currentValue) onToggleAnimation;
  final Future<void> Function(double currentValue) onToggleKeyframe;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final uiState = ref.watch(
      _effectParameterUiStateSelection(
        layerId: layer.layerId,
        effect: effect,
        definition: definition,
      ),
    );
    final colors = ColorScheme.of(context);
    return _FxParameterShell(
      selected: uiState.propertyState.selected,
      label: definition.label,
      propertyState: uiState.propertyState,
      readOnly: readOnly,
      onToggleAnimation: () => onToggleAnimation(uiState.currentStoredValue),
      onToggleKeyframe: () => onToggleKeyframe(uiState.currentStoredValue),
      child: Align(
        alignment: Alignment.centerRight,
        child: DecoratedBox(
          decoration: BoxDecoration(
            color: colors.editorControlSurface,
            borderRadius: BorderRadius.circular(AppDims.radiusSm),
            border: Border.all(color: colors.editorControlBorder),
          ),
          child: Padding(
            padding: const EdgeInsets.symmetric(
              horizontal: AppDims.gapSm,
              vertical: 3,
            ),
            child: EditorSwitch(
              key: ValueKey(
                'fx-effect-${effect.effectIndex}-parameter-${definition.parameterIndex}-toggle',
              ),
              value: uiState.currentStoredValue >= 0.5,
              enabled: !readOnly,
              onChanged: (enabled) {
                unawaited(onCommit(enabled ? 1.0 : 0.0));
              },
            ),
          ),
        ),
      ),
    );
  }
}

class _FxNumericParameterRow extends ConsumerStatefulWidget {
  const _FxNumericParameterRow({
    required this.layer,
    required this.effect,
    required this.definition,
    required this.readOnly,
    required this.onCommit,
    required this.onReset,
    required this.onToggleAnimation,
    required this.onToggleKeyframe,
    super.key,
  });

  final _ActiveFxLayerContext layer;
  final EngineLayerEffectSnapshot effect;
  final _FxParameterDefinition definition;
  final bool readOnly;
  final Future<void> Function(double value) onCommit;
  final Future<void> Function() onReset;
  final Future<void> Function(double currentValue) onToggleAnimation;
  final Future<void> Function(double currentValue) onToggleKeyframe;

  @override
  ConsumerState<_FxNumericParameterRow> createState() =>
      _FxNumericParameterRowState();
}

class _FxNumericParameterRowState
    extends ConsumerState<_FxNumericParameterRow> {
  late final TextEditingController _controller;
  double? _draftDisplayValue;
  bool _fieldFocused = false;

  @override
  void initState() {
    super.initState();
    _controller = TextEditingController();
  }

  @override
  void dispose() {
    _controller.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final uiState = ref.watch(
      _effectParameterUiStateSelection(
        layerId: widget.layer.layerId,
        effect: widget.effect,
        definition: widget.definition,
      ),
    );
    final colors = ColorScheme.of(context);
    final externalDisplayValue = widget.definition.storedToDisplay(
      uiState.currentStoredValue,
    );
    final displayValue = _draftDisplayValue ?? externalDisplayValue;
    _syncControllerText(displayValue);

    return _FxParameterShell(
      selected: uiState.propertyState.selected,
      label: widget.definition.label,
      propertyState: uiState.propertyState,
      readOnly: widget.readOnly,
      onToggleAnimation: () =>
          widget.onToggleAnimation(uiState.currentStoredValue),
      onToggleKeyframe: () =>
          widget.onToggleKeyframe(uiState.currentStoredValue),
      trailingActions: [
        _FxIconButton(
          key: ValueKey(
            'fx-effect-${widget.effect.effectIndex}-parameter-${widget.definition.parameterIndex}-reset',
          ),
          tooltip: 'Reset parameter',
          enabled: !widget.readOnly,
          onPressed: () {
            unawaited(widget.onReset());
          },
          child: const Icon(LucideIcons.rotateCcw, size: 11),
        ),
      ],
      child: Row(
        children: [
          Expanded(
            child: _FxImmediateSlider(
              key: ValueKey(
                'fx-effect-${widget.effect.effectIndex}-parameter-${widget.definition.parameterIndex}-slider',
              ),
              value: displayValue,
              min: widget.definition.minDisplay,
              max: widget.definition.maxDisplay,
              enabled: !widget.readOnly,
              onChanged: _handleDraftChanged,
              onChangeEnd: _commitDraftValue,
            ),
          ),
          const SizedBox(width: AppDims.gapMd),
          Focus(
            onFocusChange: (focused) {
              _fieldFocused = focused;
              if (!focused) {
                _commitControllerDraft();
              }
            },
            child: SizedBox(
              width: 72,
              child: DecoratedBox(
                decoration: BoxDecoration(
                  color: colors.editorControlSurface,
                  borderRadius: BorderRadius.circular(AppDims.radiusSm),
                  border: Border.all(color: colors.editorControlBorder),
                ),
                child: DragInputField(
                  controller: _controller,
                  onChanged: (raw) {
                    final parsed = _parseDisplayDraft(raw);
                    if (parsed == null) {
                      return;
                    }
                    _handleDraftChanged(parsed);
                  },
                  onSubmitted: (_) => _commitControllerDraft(),
                  enabled: !widget.readOnly,
                  inlineEditing: true,
                  wholeNumbers: widget.definition.decimalPlaces == 0,
                  decimalPlaces: widget.definition.decimalPlaces,
                  step: widget.definition.displayStep,
                  min: widget.definition.minDisplay,
                  max: widget.definition.maxDisplay,
                  padding: const EdgeInsets.symmetric(
                    horizontal: AppDims.gapSm,
                    vertical: 4,
                  ),
                  textAlign: TextAlign.right,
                  style: TextStyle(
                    color: colors.editorValueText,
                    fontSize: 11,
                    fontFeatures: const [FontFeature.tabularFigures()],
                  ),
                ),
              ),
            ),
          ),
        ],
      ),
    );
  }

  void _handleDraftChanged(double displayValue) {
    final clamped = displayValue
        .clamp(widget.definition.minDisplay, widget.definition.maxDisplay)
        .toDouble();
    setState(() {
      _draftDisplayValue = clamped;
    });
    if (!_fieldFocused) {
      _controller.text = widget.definition.formatDisplay(clamped);
    }
  }

  void _commitDraftValue(double displayValue) {
    final clamped = displayValue
        .clamp(widget.definition.minDisplay, widget.definition.maxDisplay)
        .toDouble();
    setState(() {
      _draftDisplayValue = null;
    });
    _controller.text = widget.definition.formatDisplay(clamped);
    unawaited(widget.onCommit(widget.definition.displayToStored(clamped)));
  }

  void _commitControllerDraft() {
    final parsed = _parseDisplayDraft(_controller.text);
    final nextValue = parsed ?? _draftDisplayValue;
    if (nextValue == null) {
      setState(() {
        _draftDisplayValue = null;
      });
      return;
    }
    _commitDraftValue(nextValue);
  }

  double? _parseDisplayDraft(String raw) {
    final trimmed = raw.trim().replaceAll(widget.definition.suffix, '');
    if (trimmed.isEmpty ||
        trimmed == '-' ||
        trimmed == '.' ||
        trimmed == '-.') {
      return null;
    }
    return double.tryParse(trimmed);
  }

  void _syncControllerText(double displayValue) {
    if (_fieldFocused || _draftDisplayValue != null) {
      return;
    }
    final nextText = widget.definition.formatDisplay(displayValue);
    if (_controller.text != nextText) {
      _controller.text = nextText;
    }
  }
}

class _FxParameterShell extends StatelessWidget {
  const _FxParameterShell({
    required this.selected,
    required this.label,
    required this.propertyState,
    required this.readOnly,
    required this.onToggleAnimation,
    required this.onToggleKeyframe,
    required this.child,
    this.trailingActions = const <Widget>[],
  });

  final bool selected;
  final String label;
  final LayerTransformEditorPropertyState propertyState;
  final bool readOnly;
  final VoidCallback onToggleAnimation;
  final VoidCallback onToggleKeyframe;
  final Widget child;
  final List<Widget> trailingActions;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return DecoratedBox(
      decoration: BoxDecoration(
        color: selected
            ? colors.primary.withValues(alpha: 0.08)
            : Colors.transparent,
        borderRadius: BorderRadius.circular(AppDims.radiusSm),
      ),
      child: Padding(
        padding: const EdgeInsets.symmetric(
          horizontal: AppDims.panelPad,
          vertical: 4,
        ),
        child: Row(
          children: [
            _FxPropertyIconButton(
              tooltip: propertyState.animated
                  ? 'Disable animation'
                  : 'Enable animation',
              selected: propertyState.animated,
              enabled: !readOnly,
              onPressed: onToggleAnimation,
              child: SvgPicture.asset(
                CustomIcon.stopwatch,
                width: 11,
                height: 11,
                colorFilter: const ColorFilter.mode(
                  Color(0xFFFFFFFF),
                  BlendMode.srcIn,
                ),
              ),
            ),
            const SizedBox(width: 2),
            Visibility(
              visible: propertyState.animated,
              maintainState: true,
              maintainAnimation: true,
              maintainSize: true,
              child: _FxPropertyIconButton(
                tooltip: propertyState.keyAtCurrentFrame
                    ? 'Remove key at current frame'
                    : 'Add key at current frame',
                selected: propertyState.keyAtCurrentFrame,
                enabled: !readOnly,
                onPressed: onToggleKeyframe,
                child: const Icon(LucideIcons.diamond, size: 11),
              ),
            ),
            const SizedBox(width: AppDims.gapMd),
            SizedBox(
              width: 132,
              child: Text(label).xSmall.singleLine.ellipsis.foreground,
            ),
            const SizedBox(width: AppDims.gapMd),
            Expanded(child: child),
            for (final action in trailingActions) ...[
              const SizedBox(width: 2),
              action,
            ],
          ],
        ),
      ),
    );
  }
}

class _FxImmediateSlider extends StatefulWidget {
  const _FxImmediateSlider({
    required this.value,
    required this.min,
    required this.max,
    required this.onChanged,
    required this.onChangeEnd,
    this.enabled = true,
    super.key,
  });

  final double value;
  final double min;
  final double max;
  final bool enabled;
  final ValueChanged<double> onChanged;
  final ValueChanged<double> onChangeEnd;

  @override
  State<_FxImmediateSlider> createState() => _FxImmediateSliderState();
}

class _FxImmediateSliderState extends State<_FxImmediateSlider> {
  double? _activeValue;

  double get _effectiveValue => _activeValue ?? widget.value;

  @override
  void didUpdateWidget(covariant _FxImmediateSlider oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (_activeValue != null &&
        (_activeValue! - widget.value).abs() < 0.000001) {
      _activeValue = null;
    }
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final normalized = widget.max <= widget.min
        ? 0.0
        : ((_effectiveValue - widget.min) / (widget.max - widget.min)).clamp(
            0.0,
            1.0,
          );
    return LayoutBuilder(
      builder: (context, constraints) {
        const thumbSize = 10.0;
        final usableWidth = (constraints.maxWidth - thumbSize).clamp(
          1.0,
          double.infinity,
        );

        double valueFromLocalDx(double dx) {
          final t = ((dx - thumbSize / 2) / usableWidth).clamp(0.0, 1.0);
          return widget.min + (widget.max - widget.min) * t;
        }

        void updateDraft(double localDx) {
          final next = valueFromLocalDx(localDx);
          setState(() {
            _activeValue = next;
          });
          widget.onChanged(next);
        }

        return GestureDetector(
          behavior: HitTestBehavior.opaque,
          onTapDown: widget.enabled
              ? (details) => updateDraft(details.localPosition.dx)
              : null,
          onHorizontalDragUpdate: widget.enabled
              ? (details) => updateDraft(details.localPosition.dx)
              : null,
          onHorizontalDragEnd: widget.enabled
              ? (_) {
                  final committed = _effectiveValue;
                  setState(() {
                    _activeValue = null;
                  });
                  widget.onChangeEnd(committed);
                }
              : null,
          child: MouseRegion(
            cursor: widget.enabled
                ? SystemMouseCursors.click
                : SystemMouseCursors.forbidden,
            child: SizedBox(
              height: 20,
              child: Stack(
                alignment: Alignment.centerLeft,
                children: [
                  Positioned(
                    left: thumbSize / 2,
                    right: thumbSize / 2,
                    child: Container(
                      height: 4,
                      decoration: BoxDecoration(
                        color: widget.enabled
                            ? colors.editorSliderTrack
                            : colors.editorSliderTrackDisabled,
                        borderRadius: BorderRadius.circular(AppDims.radiusSm),
                      ),
                    ),
                  ),
                  Positioned(
                    left: thumbSize / 2,
                    child: Container(
                      width: usableWidth * normalized,
                      height: 4,
                      decoration: BoxDecoration(
                        color: widget.enabled
                            ? colors.editorSliderValue
                            : colors.editorSliderValueDisabled,
                        borderRadius: BorderRadius.circular(AppDims.radiusSm),
                      ),
                    ),
                  ),
                  Positioned(
                    left: normalized * usableWidth,
                    child: SizedBox.square(
                      dimension: thumbSize,
                      child: DecoratedBox(
                        decoration: BoxDecoration(
                          color: widget.enabled
                              ? colors.editorSliderThumb
                              : colors.mutedForeground,
                          borderRadius: BorderRadius.circular(999),
                          border: Border.all(color: colors.editorControlBorder),
                        ),
                      ),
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

class _FxIconButton extends StatelessWidget {
  const _FxIconButton({
    required this.tooltip,
    required this.child,
    this.enabled = true,
    this.selected = false,
    this.onPressed,
    super.key,
  });

  final String tooltip;
  final Widget child;
  final bool enabled;
  final bool selected;
  final VoidCallback? onPressed;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return AppTooltip(
      message: tooltip,
      child: SizedBox.square(
        dimension: 18,
        child: Button(
          onPressed: enabled ? onPressed : null,
          style: ButtonStyle(
            variance: ButtonVariance.ghost.copyWith(
              decoration: (context, states, decoration) => BoxDecoration(
                color: selected
                    ? colors.toolSelected
                    : states.hovered
                    ? colors.toolHovered
                    : Colors.transparent,
                borderRadius: BorderRadius.circular(AppDims.radiusSm),
              ),
              padding: (context, states, padding) => EdgeInsets.zero,
            ),
            density: ButtonDensity.icon,
          ),
          child: IconTheme(
            data: IconThemeData(
              color: enabled ? colors.foreground : colors.mutedForeground,
              size: 12,
            ),
            child: child,
          ),
        ),
      ),
    );
  }
}

class _FxPropertyIconButton extends StatelessWidget {
  const _FxPropertyIconButton({
    required this.tooltip,
    required this.child,
    required this.enabled,
    required this.onPressed,
    this.selected = false,
  });

  final String tooltip;
  final Widget child;
  final bool enabled;
  final VoidCallback onPressed;
  final bool selected;

  @override
  Widget build(BuildContext context) {
    return _FxIconButton(
      tooltip: tooltip,
      enabled: enabled,
      selected: selected,
      onPressed: enabled ? onPressed : null,
      child: child,
    );
  }
}

class _FxCheckbox extends StatelessWidget {
  const _FxCheckbox({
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
    return AppTooltip(
      message: value ? 'Disable effect' : 'Enable effect',
      child: GestureDetector(
        onTap: enabled ? () => onChanged(!value) : null,
        child: MouseRegion(
          cursor: enabled
              ? SystemMouseCursors.click
              : SystemMouseCursors.forbidden,
          child: Container(
            width: 14,
            height: 14,
            decoration: BoxDecoration(
              color: value
                  ? colors.editorCheckboxActive
                  : colors.editorCheckboxBackground,
              borderRadius: BorderRadius.circular(3),
              border: Border.all(color: colors.editorCheckboxBorder),
            ),
            child: value
                ? const Icon(LucideIcons.check, size: 10)
                : const SizedBox.shrink(),
          ),
        ),
      ),
    );
  }
}

class _FxInlineError extends StatelessWidget {
  const _FxInlineError({required this.message});

  final String message;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return DecoratedBox(
      decoration: BoxDecoration(
        color: colors.destructive.withValues(alpha: 0.12),
        borderRadius: BorderRadius.circular(AppDims.radius),
        border: Border.all(color: colors.destructive.withValues(alpha: 0.28)),
      ),
      child: Padding(
        padding: const EdgeInsets.all(AppDims.panelPad),
        child: Text(
          message,
          style: TextStyle(
            color: colors.destructive,
            fontSize: 11,
            fontWeight: FontWeight.w600,
          ),
        ),
      ),
    );
  }
}

class _FxParameterUiState {
  const _FxParameterUiState({
    required this.propertyState,
    required this.currentStoredValue,
  });

  final LayerTransformEditorPropertyState propertyState;
  final double currentStoredValue;

  @override
  bool operator ==(Object other) {
    return other is _FxParameterUiState &&
        other.propertyState == propertyState &&
        other.currentStoredValue == currentStoredValue;
  }

  @override
  int get hashCode => Object.hash(propertyState, currentStoredValue);
}

class _ActiveFxLayerContext {
  const _ActiveFxLayerContext({
    required this.compositionId,
    required this.layerId,
    required this.name,
    required this.locked,
  });

  final int compositionId;
  final int layerId;
  final String name;
  final bool locked;

  @override
  bool operator ==(Object other) {
    return other is _ActiveFxLayerContext &&
        other.compositionId == compositionId &&
        other.layerId == layerId &&
        other.name == name &&
        other.locked == locked;
  }

  @override
  int get hashCode => Object.hash(compositionId, layerId, name, locked);
}

class _FxParameterDefinition {
  const _FxParameterDefinition.numeric({
    required this.parameterIndex,
    required this.label,
    required this.minStored,
    required this.maxStored,
    required this.defaultStoredValue,
    required this.stepStored,
    required this.decimalPlaces,
    this.displayScale = 1.0,
    this.suffix = '',
  }) : isToggle = false;

  const _FxParameterDefinition.toggle({
    required this.parameterIndex,
    required this.label,
    required this.defaultStoredValue,
  }) : isToggle = true,
       minStored = 0.0,
       maxStored = 1.0,
       stepStored = 1.0,
       decimalPlaces = 0,
       displayScale = 1.0,
       suffix = '';

  final int parameterIndex;
  final String label;
  final bool isToggle;
  final double minStored;
  final double maxStored;
  final double defaultStoredValue;
  final double stepStored;
  final int decimalPlaces;
  final double displayScale;
  final String suffix;

  double get minDisplay => minStored * displayScale;
  double get maxDisplay => maxStored * displayScale;
  double get displayStep => stepStored * displayScale;

  double storedToDisplay(double storedValue) => storedValue * displayScale;

  double displayToStored(double displayValue) =>
      clampStored(displayValue / displayScale);

  double clampStored(double storedValue) {
    return storedValue.clamp(minStored, maxStored).toDouble();
  }

  String formatDisplay(double displayValue) {
    final clamped = displayValue.clamp(minDisplay, maxDisplay).toDouble();
    final fixed = clamped.toStringAsFixed(decimalPlaces);
    final trimmed = decimalPlaces == 0
        ? fixed
        : fixed.replaceFirst(RegExp(r'\.?0+$'), '');
    return '$trimmed$suffix';
  }
}

ProviderListenable<_ActiveFxLayerContext?> _activeFxLayerSelection() {
  return timelinePanelControllerProvider.select((state) {
    final compositionId = state.activeCompositionId;
    final layerId = state.activeLayerId;
    if (compositionId == null || compositionId <= 0 || layerId <= 0) {
      return null;
    }
    for (final layer in state.layers) {
      if (layer.id == layerId) {
        return _ActiveFxLayerContext(
          compositionId: compositionId,
          layerId: layer.id,
          name: layer.name,
          locked: layer.locked,
        );
      }
    }
    return null;
  });
}

ProviderListenable<_FxParameterUiState> _effectParameterUiStateSelection({
  required int layerId,
  required EngineLayerEffectSnapshot effect,
  required _FxParameterDefinition definition,
}) {
  return Provider<_FxParameterUiState>((ref) {
    final state = ref.watch(timelinePanelControllerProvider);
    final propertyId = TimelineAnimatedPropertyId.fromEffectParameter(
      slotIndex: effect.effectIndex,
      componentIndex: definition.parameterIndex,
    );
    final selected = ref.watch(
      timelineSelectionControllerProvider.select(
        (selection) =>
            selection.primaryProperty?.layerId == layerId &&
            selection.primaryProperty?.propertyId == propertyId,
      ),
    );
    final groups = state.animatedPropertyGroupsByLayerId[layerId] ?? const [];
    final rawCurrentStoredValue =
        _evaluateAnimatedParameterValue(
          groups: groups,
          propertyId: propertyId,
          frameIndex: state.activeFrame,
        ) ??
        effect.parameterValue(definition.parameterIndex);
    // Quantize the value to the parameter's step so that consecutive
    // playback ticks whose raw values differ by less than a step produce
    // the same _FxParameterUiState. Without this, equality on doubles
    // would re-mark the row dirty on every frame and the slider/text
    // input children would all rebuild.
    final step = definition.stepStored;
    final quantizedCurrentStoredValue = step > 0.0
        ? (rawCurrentStoredValue / step).round() * step
        : rawCurrentStoredValue;
    return _FxParameterUiState(
      propertyState: LayerTransformEditorPropertyState(
        animated: timelinePropertyIsAnimated(
          groups: groups,
          propertyId: propertyId,
        ),
        selected: selected,
        keyAtCurrentFrame: timelinePropertyHasKeyAtFrame(
          groups: groups,
          propertyId: propertyId,
          frameIndex: state.activeFrame,
        ),
      ),
      currentStoredValue: quantizedCurrentStoredValue,
    );
  });
}

double? _evaluateAnimatedParameterValue({
  required List<EngineAnimatedPropertyGroupSnapshot> groups,
  required TimelineAnimatedPropertyId propertyId,
  required int frameIndex,
}) {
  for (final channel in timelineChannelsForProperty(
    groups: groups,
    propertyId: propertyId,
  )) {
    if (channel.keyframes.isEmpty) {
      continue;
    }
    return _evaluateChannelValueAtFrame(channel.keyframes, frameIndex);
  }
  return null;
}

double _evaluateChannelValueAtFrame(
  List<EngineAnimationKeyframeSnapshot> keyframes,
  int frameIndex,
) {
  if (keyframes.isEmpty) {
    return 0.0;
  }
  final sampleTimeUnits = frameIndex * engineAnimationTimeUnitsPerFrame;
  var previous = keyframes.first;
  if (sampleTimeUnits <= previous.timeUnits) {
    return previous.value;
  }
  for (var index = 1; index < keyframes.length; index += 1) {
    final next = keyframes[index];
    if (sampleTimeUnits > next.timeUnits) {
      previous = next;
      continue;
    }
    if (sampleTimeUnits == next.timeUnits) {
      return next.value;
    }
    final frameDeltaUnits = next.timeUnits - previous.timeUnits;
    if (frameDeltaUnits <= 0) {
      return next.value;
    }
    if (previous.interpolation == EngineAnimationInterpolationMode.hold) {
      return previous.value;
    }
    final t = ((sampleTimeUnits - previous.timeUnits) / frameDeltaUnits).clamp(
      0.0,
      1.0,
    );
    if (previous.interpolation == EngineAnimationInterpolationMode.linear) {
      return previous.value + (next.value - previous.value) * t;
    }
    final dt = frameDeltaUnits / engineAnimationTimeUnitsPerFrame;
    final m0 = previous.outTangentSlope * dt;
    final m1 = next.inTangentSlope * dt;
    final t2 = t * t;
    final t3 = t2 * t;
    final h00 = 2 * t3 - 3 * t2 + 1;
    final h10 = t3 - 2 * t2 + t;
    final h01 = -2 * t3 + 3 * t2;
    final h11 = t3 - t2;
    return (h00 * previous.value) +
        (h10 * m0) +
        (h01 * next.value) +
        (h11 * m1);
  }
  return keyframes.last.value;
}

String _effectLabel(EngineLayerEffectSnapshot effect) {
  if (effect.effectType == EngineEffectType.fastBlur.value) {
    return timelineEffectLabel(effect.effectIndex);
  }
  return 'Effect ${effect.effectIndex + 1}';
}

EngineEffectType _effectTypeForSnapshot(EngineLayerEffectSnapshot effect) {
  return EngineEffectType.fromValue(effect.effectType);
}

(double, double, double, double) _effectParamsForUpdate(
  EngineLayerEffectSnapshot effect,
  int parameterIndex,
  double nextValue,
) {
  final value = nextValue.toDouble();
  return switch (parameterIndex) {
    0 => (value, effect.param1, effect.param2, effect.param3),
    1 => (effect.param0, value, effect.param2, effect.param3),
    2 => (effect.param0, effect.param1, value, effect.param3),
    3 => (effect.param0, effect.param1, effect.param2, value),
    _ => throw ArgumentError.value(
      parameterIndex,
      'parameterIndex',
      'must be between 0 and 3',
    ),
  };
}
