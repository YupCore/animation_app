import 'dart:async';

import 'package:animation_app/features/right_panel/domain/right_panel_brush_state.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:animation_app/shared/engine/brush_settings_service.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

part 'right_panel_brush_controller.g.dart';

enum BrushApplyMode { immediate, debounced }

@Riverpod(keepAlive: true)
class RightPanelBrushController extends _$RightPanelBrushController {
  static const Duration _debounceDelay = Duration(milliseconds: 75);

  bool _loading = false;
  Timer? _debounceTimer;
  BrushSettings? _debouncedSettings;

  @override
  RightPanelBrushState build() {
    ref.onDispose(() {
      _debounceTimer?.cancel();
      _debounceTimer = null;
      _debouncedSettings = null;
    });
    return RightPanelBrushState.initial();
  }

  BrushSettingsService get _service =>
      ref.read(brushSettingsServiceProvider.notifier);
  EngineService get _engine => ref.read(engineServiceProvider.notifier);

  Future<void> initializeIfReady() async {
    if (_loading || state.loadedFromEngine) return;
    if (!ref.read(engineServiceProvider).initialized) return;
    _loading = true;
    state = state.copyWith(busy: true);
    final settings = await _service.loadFromEngine(_engine);
    final presets = await _service.listPresets(_engine);
    state = state.copyWith(
      settings: settings,
      presetNames: presets,
      loadedFromEngine: true,
      busy: false,
    );
    _loading = false;
  }

  Future<void> refreshPresets() async {
    await _flushDebouncedSettings();
    if (!ref.read(engineServiceProvider).initialized) return;
    final presets = await _service.listPresets(_engine);
    state = state.copyWith(presetNames: presets);
  }

  Future<void> loadPreset(String name) async {
    await _flushDebouncedSettings();
    if (!ref.read(engineServiceProvider).initialized) return;
    state = state.copyWith(busy: true);
    final settings = await _service.loadPresetByName(name, _engine);
    if (settings != null) {
      state = state.copyWith(settings: settings);
    }
    final presets = await _service.listPresets(_engine);
    state = state.copyWith(presetNames: presets, busy: false);
  }

  Future<void> applySettings(BrushSettings settings) async {
    await _flushDebouncedSettings();
    if (!ref.read(engineServiceProvider).initialized) {
      state = state.copyWith(settings: settings);
      return;
    }
    state = state.copyWith(settings: settings);
    await _service.applyToEngine(settings, _engine);
  }

  Future<void> updateSetting(
    BrushSettings Function(BrushSettings) updater, {
    BrushApplyMode applyMode = BrushApplyMode.immediate,
  }) async {
    final next = updater(state.settings);
    if (!ref.read(engineServiceProvider).initialized) {
      state = state.copyWith(settings: next);
      return;
    }
    state = state.copyWith(settings: next);
    if (applyMode == BrushApplyMode.immediate) {
      await _flushDebouncedSettings();
      await _service.applyToEngine(next, _engine);
      return;
    }
    _debouncedSettings = next;
    _debounceTimer?.cancel();
    _debounceTimer = Timer(_debounceDelay, () {
      unawaited(_flushDebouncedSettings());
    });
  }

  Future<void> syncPrimaryColor(ColorDerivative color) async {
    final uiColor = color.toColor();
    final nextColor = BrushColor(
      r: uiColor.r,
      g: uiColor.g,
      b: uiColor.b,
      a: uiColor.a,
    );
    if (state.settings.color.r == nextColor.r &&
        state.settings.color.g == nextColor.g &&
        state.settings.color.b == nextColor.b &&
        state.settings.color.a == nextColor.a) {
      return;
    }
    await updateSetting((current) => current.copyWith(color: nextColor));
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
    await _service.applyToEngine(settings, _engine);
  }
}
