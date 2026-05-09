import 'package:animation_app/features/right_panel/domain/right_panel_brush_state.dart';
import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:animation_app/shared/engine/brush_settings_service.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

part 'right_panel_brush_controller.g.dart';

@Riverpod(keepAlive: true)
class RightPanelBrushController extends _$RightPanelBrushController {
  bool _loading = false;

  @override
  RightPanelBrushState build() => RightPanelBrushState.initial();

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
    if (!ref.read(engineServiceProvider).initialized) return;
    final presets = await _service.listPresets(_engine);
    state = state.copyWith(presetNames: presets);
  }

  Future<void> loadPreset(String name) async {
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
    if (!ref.read(engineServiceProvider).initialized) {
      state = state.copyWith(settings: settings);
      return;
    }
    state = state.copyWith(settings: settings);
    await _service.applyToEngine(settings, _engine);
  }

  Future<void> updateSetting(
    BrushSettings Function(BrushSettings current) updater,
  ) async {
    final next = updater(state.settings);
    await applySettings(next);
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
}
