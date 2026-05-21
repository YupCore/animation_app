import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:animation_app/shared/engine/brush_preset_names.dart';

class RightPanelBrushState {
  const RightPanelBrushState({
    required this.settings,
    required this.presetNames,
    required this.selectedPresetName,
    required this.loadedFromEngine,
    required this.busy,
    required this.lastError,
  });

  final BrushSettings settings;
  final List<String> presetNames;
  final String? selectedPresetName;
  final bool loadedFromEngine;
  final bool busy;
  final String? lastError;

  factory RightPanelBrushState.initial() => RightPanelBrushState(
    settings: BrushSettings.defaults(),
    presetNames: const [],
    selectedPresetName: EngineBrushPresetNames.hardRound,
    loadedFromEngine: false,
    busy: false,
    lastError: null,
  );

  RightPanelBrushState copyWith({
    BrushSettings? settings,
    List<String>? presetNames,
    String? Function()? selectedPresetName,
    bool? loadedFromEngine,
    bool? busy,
    String? Function()? lastError,
  }) {
    return RightPanelBrushState(
      settings: settings ?? this.settings,
      presetNames: presetNames ?? this.presetNames,
      selectedPresetName: selectedPresetName != null
          ? selectedPresetName()
          : this.selectedPresetName,
      loadedFromEngine: loadedFromEngine ?? this.loadedFromEngine,
      busy: busy ?? this.busy,
      lastError: lastError != null ? lastError() : this.lastError,
    );
  }
}
