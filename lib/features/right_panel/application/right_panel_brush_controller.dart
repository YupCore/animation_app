import 'dart:async';

import 'package:animation_app/features/editor_shell/application/editor_history_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_history_models.dart';
import 'package:animation_app/features/toolbar/domain/editor_color.dart';
import 'package:animation_app/features/right_panel/domain/right_panel_brush_state.dart';
import 'package:animation_app/shared/engine/brush_preset_names.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:animation_app/shared/engine/brush_settings_service.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'right_panel_brush_controller.g.dart';

enum BrushApplyMode { immediate, debounced }

enum ActiveBrushToolSlot { paint, smudge, blur, liquify, eraser, fill }

@Riverpod(keepAlive: true)
class RightPanelBrushController extends _$RightPanelBrushController {
  static const Duration _debounceDelay = Duration(milliseconds: 75);
  static const String _defaultPaintPresetName =
      EngineBrushPresetNames.hardRound;
  static const String _hiddenSmudgePresetName = EngineBrushPresetNames.smudge;
  static const String _hiddenBlurPresetName = EngineBrushPresetNames.blur;
  static const String _hiddenLiquifyPresetName = EngineBrushPresetNames.liquify;
  static const String _hiddenFillPresetName = EngineBrushPresetNames.fill;
  static const double _sizeStep = 2.0;
  static const double _unitStep = 0.05;

  bool _loading = false;
  ActiveBrushToolSlot _activeToolSlot = ActiveBrushToolSlot.paint;
  Timer? _debounceTimer;
  BrushSettings? _debouncedSettings;
  BrushSettings? _historyDraftBase;
  BrushSettings? _paintToolSettings;
  BrushSettings? _smudgeToolSettings;
  BrushSettings? _blurToolSettings;
  BrushSettings? _liquifyToolSettings;
  BrushSettings? _fillToolSettings;

  @override
  RightPanelBrushState build() {
    ref.onDispose(() {
      _debounceTimer?.cancel();
      _debounceTimer = null;
      _debouncedSettings = null;
      _historyDraftBase = null;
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
          ActiveBrushToolSlot.liquify => _liquifyToolSettings ?? state.settings,
          ActiveBrushToolSlot.eraser => _paintToolSettings ?? state.settings,
          ActiveBrushToolSlot.fill => _fillToolSettings ?? state.settings,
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
        await _applyActiveSettingsToEngine(nextSettings, busy: false);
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
        if (_activeToolSlot == ActiveBrushToolSlot.smudge ||
            _activeToolSlot == ActiveBrushToolSlot.blur ||
            _activeToolSlot == ActiveBrushToolSlot.liquify ||
            _activeToolSlot == ActiveBrushToolSlot.fill) {
          _activeToolSlot = ActiveBrushToolSlot.paint;
        }
        _paintToolSettings = colorPreservingSettings;
        _cacheActiveSettings(colorPreservingSettings);
        state = state.copyWith(
          settings: colorPreservingSettings,
          selectedPresetName: () => name,
          lastError: () => null,
        );
        await _applyActiveSettingsToEngine(
          colorPreservingSettings,
          busy: false,
        );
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

  Future<void> savePreset(String name) async {
    await _flushDebouncedSettings();
    final presetName = name.trim();
    if (presetName.isEmpty) {
      state = state.copyWith(lastError: () => 'Preset name is required.');
      return;
    }
    state = state.copyWith(busy: true);
    try {
      final next = state.settings.copyWith(name: presetName);
      await _service.savePreset(presetName, next);
      state = state.copyWith(
        settings: next,
        selectedPresetName: () => presetName,
      );
      _cacheActiveSettings(next);
      if (ref.read(engineServiceProvider).initialized) {
        await _applyActiveSettingsToEngine(next, busy: false);
      }
      await _refreshPresetsAfterMutation(selectedName: presetName);
      _clearError();
    } catch (error) {
      _recordError('Failed to save brush preset "$presetName"', error);
    } finally {
      state = state.copyWith(busy: false);
    }
  }

  Future<void> renamePreset(String oldName, String newName) async {
    await _flushDebouncedSettings();
    final from = oldName.trim();
    final to = newName.trim();
    if (from.isEmpty || to.isEmpty) {
      state = state.copyWith(lastError: () => 'Preset name is required.');
      return;
    }
    state = state.copyWith(busy: true);
    try {
      await _service.renamePreset(from, to);
      final selected = state.selectedPresetName == from
          ? to
          : state.selectedPresetName;
      final next = state.settings.name == from
          ? state.settings.copyWith(name: to)
          : state.settings;
      state = state.copyWith(
        settings: next,
        selectedPresetName: () => selected,
      );
      _cacheActiveSettings(next);
      if (ref.read(engineServiceProvider).initialized) {
        await _applyActiveSettingsToEngine(next, busy: false);
      }
      await _refreshPresetsAfterMutation(selectedName: selected);
      _clearError();
    } catch (error) {
      _recordError('Failed to rename brush preset "$from"', error);
    } finally {
      state = state.copyWith(busy: false);
    }
  }

  Future<void> deletePreset(String name) async {
    await _flushDebouncedSettings();
    final presetName = name.trim();
    if (presetName.isEmpty) {
      state = state.copyWith(lastError: () => 'Preset name is required.');
      return;
    }
    state = state.copyWith(busy: true);
    try {
      await _service.deletePreset(presetName);
      await _refreshPresetsAfterMutation(
        selectedName: state.selectedPresetName == presetName
            ? null
            : state.selectedPresetName,
      );
      _clearError();
    } catch (error) {
      _recordError('Failed to delete brush preset "$presetName"', error);
    } finally {
      state = state.copyWith(busy: false);
    }
  }

  Future<void> applySettings(BrushSettings settings) async {
    final before = state.settings;
    await applySettingsRaw(settings);
    _recordBrushHistory(before, settings);
  }

  Future<void> applySettingsRaw(BrushSettings settings) async {
    await _flushDebouncedSettings();
    if (!ref.read(engineServiceProvider).initialized) {
      state = state.copyWith(settings: settings);
      _cacheActiveSettings(settings);
      return;
    }
    state = state.copyWith(settings: settings);
    _cacheActiveSettings(settings);
    await _applyActiveSettingsToEngine(settings, busy: true);
  }

  Future<void> updateSetting(
    BrushSettings Function(BrushSettings) updater, {
    BrushApplyMode applyMode = BrushApplyMode.immediate,
  }) async {
    final before = _historyDraftBase ?? state.settings;
    final next = updater(state.settings);
    if (!ref.read(engineServiceProvider).initialized) {
      state = state.copyWith(settings: next);
      _cacheActiveSettings(next);
      if (applyMode == BrushApplyMode.immediate) {
        _historyDraftBase = null;
        _recordBrushHistory(before, next);
      } else {
        _historyDraftBase ??= before;
      }
      return;
    }
    state = state.copyWith(settings: next);
    _cacheActiveSettings(next);
    if (applyMode == BrushApplyMode.immediate) {
      _historyDraftBase = null;
      await _flushDebouncedSettings();
      await _applyActiveSettingsToEngine(next, busy: true);
      _recordBrushHistory(before, next);
      return;
    }
    _historyDraftBase ??= before;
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
    final before = state.settings;
    await syncPrimaryColorRaw(color);
    _recordBrushHistory(before, state.settings);
  }

  Future<void> syncPrimaryColorRaw(EditorColor color) async {
    final nextColor = BrushColor(
      r: color.red8 / 255.0,
      g: color.green8 / 255.0,
      b: color.blue8 / 255.0,
      a: color.alpha8 / 255.0,
    );
    if (_activeToolSlot == ActiveBrushToolSlot.smudge ||
        _activeToolSlot == ActiveBrushToolSlot.blur ||
        _activeToolSlot == ActiveBrushToolSlot.liquify ||
        _activeToolSlot == ActiveBrushToolSlot.fill) {
      final paint = _paintToolSettings ?? BrushSettings.defaults();
      _paintToolSettings = paint.copyWith(color: nextColor);
      if (_activeToolSlot == ActiveBrushToolSlot.fill) {
        _fillToolSettings = (_fillToolSettings ?? BrushSettings.defaults())
            .copyWith(color: nextColor);
      }
      return;
    }
    if (state.settings.color.r == nextColor.r &&
        state.settings.color.g == nextColor.g &&
        state.settings.color.b == nextColor.b &&
        state.settings.color.a == nextColor.a) {
      return;
    }
    await applySettingsRaw(state.settings.copyWith(color: nextColor));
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
        _smudgeToolSettings ??
        await _loadToolSettings(
          slot: ActiveBrushToolSlot.smudge,
          presetName: _hiddenSmudgePresetName,
        );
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
    final next =
        _blurToolSettings ??
        await _loadToolSettings(
          slot: ActiveBrushToolSlot.blur,
          presetName: _hiddenBlurPresetName,
        );
    _blurToolSettings = next;
    await applySettings(next);
  }

  Future<void> activateLiquifyTool() async {
    await _flushDebouncedSettings();
    if (_activeToolSlot == ActiveBrushToolSlot.paint) {
      _paintToolSettings = state.settings;
    } else {
      _cacheActiveSettings(state.settings);
    }
    _activeToolSlot = ActiveBrushToolSlot.liquify;
    final next =
        _liquifyToolSettings ??
        await _loadToolSettings(
          slot: ActiveBrushToolSlot.liquify,
          presetName: _hiddenLiquifyPresetName,
        );
    _liquifyToolSettings = next;
    await applySettings(next);
  }

  Future<void> activateEraserTool() async {
    await _flushDebouncedSettings();
    if (_activeToolSlot == ActiveBrushToolSlot.paint) {
      _paintToolSettings = state.settings;
    } else {
      _cacheActiveSettings(state.settings);
    }
    _activeToolSlot = ActiveBrushToolSlot.eraser;
    final next = _paintToolSettings ?? state.settings;
    _paintToolSettings = next;
    await applySettings(next);
  }

  Future<void> activateFillTool() async {
    await _flushDebouncedSettings();
    if (_activeToolSlot == ActiveBrushToolSlot.paint) {
      _paintToolSettings = state.settings;
    } else {
      _cacheActiveSettings(state.settings);
    }
    _activeToolSlot = ActiveBrushToolSlot.fill;
    final next =
        _fillToolSettings ??
        await _loadToolSettings(
          slot: ActiveBrushToolSlot.fill,
          presetName: _hiddenFillPresetName,
        );
    _fillToolSettings = next;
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
    await _applyActiveSettingsToEngine(settings, busy: false);
    final before = _historyDraftBase;
    _historyDraftBase = null;
    if (before != null) {
      _recordBrushHistory(before, settings);
    }
  }

  Future<void> _refreshPresetsAfterMutation({String? selectedName}) async {
    final presets = await _service.listPresets();
    final visiblePresets = _visibleBrushPresetNames(presets);
    state = state.copyWith(
      presetNames: visiblePresets,
      selectedPresetName: () {
        if (selectedName != null && visiblePresets.contains(selectedName)) {
          return selectedName;
        }
        return _selectedPresetAfterRefresh(visiblePresets, state.settings);
      },
    );
  }

  void _recordBrushHistory(BrushSettings before, BrushSettings after) {
    ref
        .read(editorHistoryControllerProvider.notifier)
        .recordApplied(
          ValueChangeHistoryCommand<BrushSettings>(
            label: 'Brush Settings',
            before: before,
            after: after,
            apply: (ref, value) => ref
                .read(rightPanelBrushControllerProvider.notifier)
                .applySettingsRaw(value),
          ),
        );
  }

  Future<void> _applyActiveSettingsToEngine(
    BrushSettings settings, {
    required bool busy,
  }) async {
    await _applyToEngine(_engineSettingsForActiveSlot(settings), busy: busy);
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
      case ActiveBrushToolSlot.liquify:
        _liquifyToolSettings = settings;
      case ActiveBrushToolSlot.fill:
        _fillToolSettings = settings;
      case ActiveBrushToolSlot.eraser:
        _paintToolSettings = settings;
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
      names.where(
        (name) =>
            name != _hiddenSmudgePresetName &&
            name != _hiddenBlurPresetName &&
            name != _hiddenLiquifyPresetName &&
            name != _hiddenFillPresetName,
      ),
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

  Future<BrushSettings> _loadToolSettings({
    required ActiveBrushToolSlot slot,
    required String presetName,
  }) async {
    final fallback = _fallbackToolSettings(slot);
    if (!ref.read(engineServiceProvider).initialized) {
      return fallback;
    }
    try {
      final loaded = await _service.loadPresetByName(presetName);
      if (loaded == null) {
        return fallback;
      }
      return _normalizeToolSettings(slot, loaded);
    } catch (_) {
      return fallback;
    }
  }

  BrushSettings _fallbackToolSettings(ActiveBrushToolSlot slot) {
    final defaults = ref.read(engineServiceProvider).engineDefaults;
    if (defaults != null) {
      return switch (slot) {
        ActiveBrushToolSlot.smudge => _normalizeToolSettings(
          slot,
          defaults.smudgeToolSettings,
        ),
        ActiveBrushToolSlot.blur => _normalizeToolSettings(
          slot,
          defaults.blurToolSettings,
        ),
        ActiveBrushToolSlot.liquify => _normalizeToolSettings(
          slot,
          defaults.liquifyToolSettings,
        ),
        ActiveBrushToolSlot.fill => _normalizeToolSettings(
          slot,
          defaults.fillToolSettings,
        ),
        ActiveBrushToolSlot.eraser => _paintToolSettings ?? state.settings,
        ActiveBrushToolSlot.paint => state.settings,
      };
    }
    return switch (slot) {
      ActiveBrushToolSlot.smudge => _normalizeToolSettings(
        slot,
        const BrushSettings(
          name: 'Smudge Tool',
          type: BrushType.smudge,
          color: BrushColor(r: 0.0, g: 0.0, b: 0.0, a: 0.0),
        ),
      ),
      ActiveBrushToolSlot.blur => _normalizeToolSettings(
        slot,
        const BrushSettings(
          name: 'Blur Tool',
          type: BrushType.blur,
          color: BrushColor(r: 0.0, g: 0.0, b: 0.0, a: 0.0),
        ),
      ),
      ActiveBrushToolSlot.liquify => _normalizeToolSettings(
        slot,
        const BrushSettings(
          name: 'Liquify Tool',
          type: BrushType.liquify,
          color: BrushColor(r: 0.0, g: 0.0, b: 0.0, a: 0.0),
        ),
      ),
      ActiveBrushToolSlot.fill => _normalizeToolSettings(
        slot,
        const BrushSettings(
          name: 'Fill Tool',
          type: BrushType.fill,
        ),
      ),
      ActiveBrushToolSlot.eraser => _paintToolSettings ?? state.settings,
      ActiveBrushToolSlot.paint => state.settings,
    };
  }

  BrushSettings _normalizeToolSettings(
    ActiveBrushToolSlot slot,
    BrushSettings settings,
  ) {
    return switch (slot) {
      ActiveBrushToolSlot.smudge => settings.copyWith(
        name: 'Smudge Tool',
        type: BrushType.smudge,
        brushTipUri: '',
        maskUri: '',
        color: const BrushColor(r: 0.0, g: 0.0, b: 0.0, a: 0.0),
      ),
      ActiveBrushToolSlot.blur => settings.copyWith(
        name: 'Blur Tool',
        type: BrushType.blur,
        brushTipUri: '',
        maskUri: '',
        color: const BrushColor(r: 0.0, g: 0.0, b: 0.0, a: 0.0),
      ),
      ActiveBrushToolSlot.liquify => settings.copyWith(
        name: 'Liquify Tool',
        type: BrushType.liquify,
        brushTipUri: '',
        maskUri: '',
        color: const BrushColor(r: 0.0, g: 0.0, b: 0.0, a: 0.0),
      ),
      ActiveBrushToolSlot.fill => settings.copyWith(
        name: 'Fill Tool',
        type: BrushType.fill,
        brushTipUri: '',
        maskUri: '',
        color: const BrushColor(r: 0.0, g: 0.0, b: 0.0, a: 1.0),
      ),
      ActiveBrushToolSlot.eraser => settings,
      ActiveBrushToolSlot.paint => settings,
    };
  }

  BrushSettings _engineSettingsForActiveSlot(BrushSettings settings) {
    if (_activeToolSlot != ActiveBrushToolSlot.eraser) {
      return settings;
    }
    return settings.copyWith(
      blendMode: BrushBlendMode.normal,
      type: BrushType.eraser,
      color: const BrushColor(r: 1.0, g: 1.0, b: 1.0, a: 1.0),
    );
  }
}
