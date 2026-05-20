import 'dart:async';

import 'package:animation_app/features/toolbar/domain/editor_color.dart';
import 'package:animation_app/features/right_panel/domain/right_panel_brush_state.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:animation_app/shared/engine/brush_settings_service.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'right_panel_brush_controller.g.dart';

enum BrushApplyMode { immediate, debounced }

enum ActiveBrushToolSlot { paint, smudge, blur }

@Riverpod(keepAlive: true)
class RightPanelBrushController extends _$RightPanelBrushController {
  static const Duration _debounceDelay = Duration(milliseconds: 75);
  static const String _defaultPaintPresetName = 'HardRound';
  static const String _hiddenSmudgePresetName = 'Smudge';
  static const double _sizeStep = 2.0;
  static const double _unitStep = 0.05;

  bool _loading = false;
  ActiveBrushToolSlot _activeToolSlot = ActiveBrushToolSlot.paint;
  Timer? _debounceTimer;
  BrushSettings? _debouncedSettings;
  BrushSettings? _paintToolSettings;
  BrushSettings? _smudgeToolSettings;
  BrushSettings? _blurToolSettings;

  @override
  RightPanelBrushState build() {
    ref.onDispose(() {
      _debounceTimer?.cancel();
      _debounceTimer = null;
      _debouncedSettings = null;
    });
    return RightPanelBrushState.initial();
  }

  BrushSettingsBridgeClient get _service =>
      ref.read(brushSettingsBridgeClientProvider);

  Future<void> initializeIfReady() async {
    if (_loading || state.loadedFromEngine) return;
    if (!ref.read(engineServiceProvider).initialized) return;
    _loading = true;
    state = state.copyWith(busy: true);
    try {
      final loadedSettings = await _service.load();
      final presets = await _service.listPresets();
      final visiblePresets = _visibleBrushPresetNames(presets);
      final BrushSettings nextSettings;
      if (_activeToolSlot == ActiveBrushToolSlot.paint) {
        nextSettings = loadedSettings ?? state.settings;
        _paintToolSettings = nextSettings;
      } else {
        _paintToolSettings =
            loadedSettings ?? _paintToolSettings ?? BrushSettings.defaults();
        nextSettings = switch (_activeToolSlot) {
          ActiveBrushToolSlot.smudge => _smudgeToolSettings ?? state.settings,
          ActiveBrushToolSlot.blur => _blurToolSettings ?? state.settings,
          ActiveBrushToolSlot.paint => _paintToolSettings ?? state.settings,
        };
        _cacheActiveSettings(nextSettings);
      }
      state = state.copyWith(
        settings: nextSettings,
        presetNames: visiblePresets,
        selectedPresetName: () =>
            _presetNameForSettings(visiblePresets, nextSettings),
        loadedFromEngine: loadedSettings != null,
        lastError: () => loadedSettings == null
            ? 'Failed to decode or load brush settings from engine.'
            : null,
      );
      if (_activeToolSlot != ActiveBrushToolSlot.paint) {
        await _applyToEngine(nextSettings, busy: false);
      }
    } catch (error) {
      _recordError('Failed to initialize brush settings', error);
    } finally {
      state = state.copyWith(busy: false);
      _loading = false;
    }
  }

  Future<void> refreshPresets() async {
    await _flushDebouncedSettings();
    if (!ref.read(engineServiceProvider).initialized) return;
    state = state.copyWith(busy: true);
    try {
      final presets = await _service.listPresets();
      final visiblePresets = _visibleBrushPresetNames(presets);
      state = state.copyWith(
        presetNames: visiblePresets,
        selectedPresetName: () =>
            _selectedPresetAfterRefresh(visiblePresets, state.settings),
      );
    } catch (error) {
      _recordError('Failed to refresh brush presets', error);
    } finally {
      state = state.copyWith(busy: false);
    }
  }

  Future<void> loadPreset(String name) async {
    await _flushDebouncedSettings();
    if (!ref.read(engineServiceProvider).initialized) return;
    final currentColor = _currentPaintColor();
    state = state.copyWith(busy: true);
    try {
      final settings = await _service.loadPresetByName(name);
      if (settings != null) {
        final colorPreservingSettings = settings.copyWith(color: currentColor);
        _activeToolSlot = ActiveBrushToolSlot.paint;
        _paintToolSettings = colorPreservingSettings;
        _cacheActiveSettings(colorPreservingSettings);
        state = state.copyWith(
          settings: colorPreservingSettings,
          selectedPresetName: () => name,
          lastError: () => null,
        );
        await _applyToEngine(colorPreservingSettings, busy: false);
      } else {
        state = state.copyWith(
          lastError: () => 'Failed to load brush preset "$name".',
        );
      }
      final presets = await _service.listPresets();
      final visiblePresets = _visibleBrushPresetNames(presets);
      state = state.copyWith(
        presetNames: visiblePresets,
        selectedPresetName: () =>
            visiblePresets.contains(name) ? name : state.selectedPresetName,
      );
    } catch (error) {
      _recordError('Failed to load brush preset "$name"', error);
    } finally {
      state = state.copyWith(busy: false);
    }
  }

  Future<void> resetSelectedPreset() async {
    await _flushDebouncedSettings();
    if (!ref.read(engineServiceProvider).initialized) return;
    final presetName =
        state.selectedPresetName ??
        _presetNameForSettings(state.presetNames, state.settings);
    if (presetName == null || presetName.isEmpty) {
      await refreshPresets();
      return;
    }
    await loadPreset(presetName);
  }

  Future<void> applySettings(BrushSettings settings) async {
    await _flushDebouncedSettings();
    if (!ref.read(engineServiceProvider).initialized) {
      state = state.copyWith(settings: settings);
      _cacheActiveSettings(settings);
      return;
    }
    state = state.copyWith(settings: settings);
    _cacheActiveSettings(settings);
    await _applyToEngine(settings, busy: true);
  }

  Future<void> updateSetting(
    BrushSettings Function(BrushSettings) updater, {
    BrushApplyMode applyMode = BrushApplyMode.immediate,
  }) async {
    final next = updater(state.settings);
    if (!ref.read(engineServiceProvider).initialized) {
      state = state.copyWith(settings: next);
      _cacheActiveSettings(next);
      return;
    }
    state = state.copyWith(settings: next);
    _cacheActiveSettings(next);
    if (applyMode == BrushApplyMode.immediate) {
      await _flushDebouncedSettings();
      await _applyToEngine(next, busy: true);
      return;
    }
    _debouncedSettings = next;
    _debounceTimer?.cancel();
    _debounceTimer = Timer(_debounceDelay, () {
      unawaited(_flushDebouncedSettings());
    });
  }

  Future<void> stepSize(int direction) {
    if (direction == 0) {
      return Future.value();
    }
    return updateSetting(
      (current) => current.copyWith(
        size: current.size.copyWith(
          baseValue: (current.size.baseValue + direction * _sizeStep)
              .clamp(1.0, 500.0)
              .toDouble(),
        ),
      ),
      applyMode: BrushApplyMode.debounced,
    );
  }

  Future<void> stepHardness(int direction) {
    if (direction == 0) {
      return Future.value();
    }
    return updateSetting(
      (current) => current.copyWith(
        hardness: current.hardness.copyWith(
          baseValue: (current.hardness.baseValue + direction * _unitStep)
              .clamp(0.0, 1.0)
              .toDouble(),
        ),
      ),
      applyMode: BrushApplyMode.debounced,
    );
  }

  Future<void> stepOpacity(int direction) {
    if (direction == 0) {
      return Future.value();
    }
    return updateSetting(
      (current) => current.copyWith(
        opacity: current.opacity.copyWith(
          baseValue: (current.opacity.baseValue + direction * _unitStep)
              .clamp(0.0, 1.0)
              .toDouble(),
        ),
      ),
      applyMode: BrushApplyMode.debounced,
    );
  }

  Future<void> syncPrimaryColor(EditorColor color) async {
    final nextColor = BrushColor(
      r: color.red8 / 255.0,
      g: color.green8 / 255.0,
      b: color.blue8 / 255.0,
      a: color.alpha8 / 255.0,
    );
    if (_activeToolSlot != ActiveBrushToolSlot.paint) {
      final paint = _paintToolSettings ?? BrushSettings.defaults();
      _paintToolSettings = paint.copyWith(color: nextColor);
      return;
    }
    if (state.settings.color.r == nextColor.r &&
        state.settings.color.g == nextColor.g &&
        state.settings.color.b == nextColor.b &&
        state.settings.color.a == nextColor.a) {
      return;
    }
    await updateSetting((current) => current.copyWith(color: nextColor));
  }

  Future<void> activateSmudgeTool() async {
    await _flushDebouncedSettings();
    if (_activeToolSlot == ActiveBrushToolSlot.paint) {
      _paintToolSettings = state.settings;
    } else {
      _cacheActiveSettings(state.settings);
    }
    _activeToolSlot = ActiveBrushToolSlot.smudge;
    final next =
        _smudgeToolSettings ?? _defaultSmudgeToolSettings(state.settings);
    _smudgeToolSettings = next;
    await applySettings(next);
  }

  Future<void> activateBlurTool() async {
    await _flushDebouncedSettings();
    if (_activeToolSlot == ActiveBrushToolSlot.paint) {
      _paintToolSettings = state.settings;
    } else {
      _cacheActiveSettings(state.settings);
    }
    _activeToolSlot = ActiveBrushToolSlot.blur;
    final next = _blurToolSettings ?? _defaultBlurToolSettings(state.settings);
    _blurToolSettings = next;
    await applySettings(next);
  }

  Future<void> activatePaintTool() async {
    await _flushDebouncedSettings();
    if (_activeToolSlot != ActiveBrushToolSlot.paint) {
      _cacheActiveSettings(state.settings);
    }
    _activeToolSlot = ActiveBrushToolSlot.paint;
    final next = _paintToolSettings ?? BrushSettings.defaults();
    _paintToolSettings = next;
    await applySettings(next);
  }

  Future<void> _flushDebouncedSettings() async {
    _debounceTimer?.cancel();
    _debounceTimer = null;
    final settings = _debouncedSettings;
    if (settings == null) {
      return;
    }
    _debouncedSettings = null;
    if (!ref.read(engineServiceProvider).initialized) {
      return;
    }
    await _applyToEngine(settings, busy: false);
  }

  Future<void> _applyToEngine(
    BrushSettings settings, {
    required bool busy,
  }) async {
    if (busy) {
      state = state.copyWith(busy: true);
    }
    try {
      final ok = await _service.apply(settings);
      if (ok) {
        _clearError();
      } else {
        state = state.copyWith(
          lastError: () => 'Failed to apply brush settings to engine.',
        );
      }
    } catch (error) {
      _recordError('Failed to apply brush settings', error);
    } finally {
      if (busy) {
        state = state.copyWith(busy: false);
      }
    }
  }

  void _clearError() {
    if (state.lastError == null) {
      return;
    }
    state = state.copyWith(lastError: () => null);
  }

  void _recordError(String context, Object error) {
    state = state.copyWith(lastError: () => '$context: $error');
  }

  void _cacheActiveSettings(BrushSettings settings) {
    switch (_activeToolSlot) {
      case ActiveBrushToolSlot.paint:
        _paintToolSettings = settings;
      case ActiveBrushToolSlot.smudge:
        _smudgeToolSettings = settings;
      case ActiveBrushToolSlot.blur:
        _blurToolSettings = settings;
    }
  }

  BrushColor _currentPaintColor() {
    final color = _activeToolSlot == ActiveBrushToolSlot.paint
        ? state.settings.color
        : (_paintToolSettings?.color ?? state.settings.color);
    return color.a <= 0.0 ? color.copyWith(a: 1.0) : color;
  }

  List<String> _visibleBrushPresetNames(List<String> names) {
    return List.unmodifiable(
      names.where((name) => name != _hiddenSmudgePresetName),
    );
  }

  String? _selectedPresetAfterRefresh(
    List<String> visiblePresets,
    BrushSettings settings,
  ) {
    final selected = state.selectedPresetName;
    if (selected != null && visiblePresets.contains(selected)) {
      return selected;
    }
    return _presetNameForSettings(visiblePresets, settings);
  }

  String? _presetNameForSettings(
    List<String> visiblePresets,
    BrushSettings settings,
  ) {
    if (visiblePresets.contains(settings.name)) {
      return settings.name;
    }
    final normalizedSettingsName = _normalizePresetIdentity(settings.name);
    for (final preset in visiblePresets) {
      if (_normalizePresetIdentity(preset) == normalizedSettingsName) {
        return preset;
      }
    }
    if (visiblePresets.contains(_defaultPaintPresetName)) {
      return _defaultPaintPresetName;
    }
    return visiblePresets.isEmpty ? null : visiblePresets.first;
  }

  String _normalizePresetIdentity(String value) =>
      value.replaceAll(RegExp(r'\s+'), '').toLowerCase();

  BrushSettings _defaultSmudgeToolSettings(BrushSettings base) {
    return base.copyWith(
      name: 'Smudge Tool',
      type: BrushType.smudge,
      blendMode: BrushBlendMode.normal,
      textureScale: 1.0,
      brushTipUri: '',
      maskUri: '',
      size: const ParameterSettings(baseValue: 42.0),
      opacity: const ParameterSettings(baseValue: 1.0),
      flow: const ParameterSettings(baseValue: 1.0),
      hardness: const ParameterSettings(baseValue: 0.75),
      sharpness: const ParameterSettings(baseValue: 8.0),
      spacing: const ParameterSettings(baseValue: 0.025),
      ratio: const ParameterSettings(baseValue: 1.0),
      softness: const ParameterSettings(baseValue: 0.0),
      dabShape: DabShape.ellipse,
      hfade: 1.0,
      vfade: 1.0,
      density: 1.0,
      randomness: 0.0,
      superellipsePower: 2.0,
      spikeCount: 5.0,
      spikeDepth: 0.5,
      dabsPerBasicRadius: 0.0,
      dabsPerActualRadius: 0.0,
      dabsPerSecond: 0.0,
      rotationSmoothingSeconds: 0.0,
      sharpnessThreshold: 0.0,
      angle: 0.0,
      rotationMode: RotationMode.fixed,
      rotationAmount: const ParameterSettings(baseValue: 1.0),
      scatter: const ScatterSettings(),
      mirror: const MirrorSettings(),
      accumulationMode: AccumulationMode.normal,
      maskingBrush: const MaskingBrushSettings(),
      colorDynamics: const ColorDynamics(),
      colorMix: const ColorMixSettings(),
      smudge: const SmudgeSettings(
        mode: SmudgeMode.smear,
        pickup: ParameterSettings(baseValue: 0.9),
        length: ParameterSettings(baseValue: 0.45),
        radius: ParameterSettings(baseValue: 0.5),
        colorBlend: ParameterSettings(baseValue: 0.0),
      ),
      airbrush: const AirbrushSettings(),
      precision: const PrecisionSettings(antiAliasing: 1.0),
      color: const BrushColor(r: 0.0, g: 0.0, b: 0.0, a: 0.0),
      smoothing: 0.0,
      sizeFade: const FadeSettings(),
      opacityFade: const FadeSettings(),
    );
  }

  BrushSettings _defaultBlurToolSettings(BrushSettings base) {
    return base.copyWith(
      name: 'Blur Tool',
      type: BrushType.blur,
      blendMode: BrushBlendMode.normal,
      textureScale: 1.0,
      brushTipUri: '',
      maskUri: '',
      size: const ParameterSettings(baseValue: 42.0),
      opacity: const ParameterSettings(baseValue: 1.0),
      flow: const ParameterSettings(baseValue: 1.0),
      hardness: const ParameterSettings(baseValue: 0.65),
      sharpness: const ParameterSettings(baseValue: 8.0),
      spacing: const ParameterSettings(baseValue: 0.025),
      ratio: const ParameterSettings(baseValue: 1.0),
      softness: const ParameterSettings(baseValue: 0.0),
      dabShape: DabShape.ellipse,
      hfade: 1.0,
      vfade: 1.0,
      density: 1.0,
      randomness: 0.0,
      superellipsePower: 2.0,
      spikeCount: 5.0,
      spikeDepth: 0.5,
      dabsPerBasicRadius: 0.0,
      dabsPerActualRadius: 0.0,
      dabsPerSecond: 0.0,
      rotationSmoothingSeconds: 0.0,
      sharpnessThreshold: 0.0,
      angle: 0.0,
      rotationMode: RotationMode.fixed,
      rotationAmount: const ParameterSettings(baseValue: 1.0),
      scatter: const ScatterSettings(),
      mirror: const MirrorSettings(),
      accumulationMode: AccumulationMode.normal,
      maskingBrush: const MaskingBrushSettings(),
      colorDynamics: const ColorDynamics(),
      colorMix: const ColorMixSettings(),
      blur: const BlurSettings(
        strength: ParameterSettings(baseValue: 0.75),
        radius: ParameterSettings(baseValue: 0.45),
      ),
      airbrush: const AirbrushSettings(),
      precision: const PrecisionSettings(antiAliasing: 1.0),
      color: const BrushColor(r: 0.0, g: 0.0, b: 0.0, a: 0.0),
      smoothing: 0.0,
      sizeFade: const FadeSettings(),
      opacityFade: const FadeSettings(),
    );
  }
}
