import 'dart:async';

import 'package:animation_app/features/toolbar/domain/editor_color.dart';
import 'package:animation_app/features/right_panel/domain/right_panel_brush_state.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:animation_app/shared/engine/brush_settings_service.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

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
      state = state.copyWith(
        settings: loadedSettings ?? state.settings,
        presetNames: presets,
        loadedFromEngine: true,
        lastError: () => loadedSettings == null
            ? 'Failed to decode or load brush settings from engine.'
            : null,
      );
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
      state = state.copyWith(presetNames: presets);
    } catch (error) {
      _recordError('Failed to refresh brush presets', error);
    } finally {
      state = state.copyWith(busy: false);
    }
  }

  Future<void> loadPreset(String name) async {
    await _flushDebouncedSettings();
    if (!ref.read(engineServiceProvider).initialized) return;
    state = state.copyWith(busy: true);
    try {
      final settings = await _service.loadPresetByName(name);
      if (settings != null) {
        state = state.copyWith(settings: settings, lastError: () => null);
      } else {
        state = state.copyWith(
          lastError: () => 'Failed to load brush preset "$name".',
        );
      }
      final presets = await _service.listPresets();
      state = state.copyWith(presetNames: presets);
    } catch (error) {
      _recordError('Failed to load brush preset "$name"', error);
    } finally {
      state = state.copyWith(busy: false);
    }
  }

  Future<void> applySettings(BrushSettings settings) async {
    await _flushDebouncedSettings();
    if (!ref.read(engineServiceProvider).initialized) {
      state = state.copyWith(settings: settings);
      return;
    }
    state = state.copyWith(settings: settings);
    state = state.copyWith(busy: true);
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
      state = state.copyWith(busy: false);
    }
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
      state = state.copyWith(busy: true);
      try {
        final ok = await _service.apply(next);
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
        state = state.copyWith(busy: false);
      }
      return;
    }
    _debouncedSettings = next;
    _debounceTimer?.cancel();
    _debounceTimer = Timer(_debounceDelay, () {
      unawaited(_flushDebouncedSettings());
    });
  }

  Future<void> syncPrimaryColor(EditorColor color) async {
    final nextColor = BrushColor(
      r: color.red8 / 255.0,
      g: color.green8 / 255.0,
      b: color.blue8 / 255.0,
      a: color.alpha8 / 255.0,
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
}
