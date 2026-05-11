import 'package:animation_app/shared/engine/brush_settings.dart';

class RightPanelBrushState {
  const RightPanelBrushState({
    required this.settings,
    required this.presetNames,
    required this.loadedFromEngine,
    required this.busy,
    required this.lastError,
  });

  final BrushSettings settings;
  final List<String> presetNames;
  final bool loadedFromEngine;
  final bool busy;
  final String? lastError;

  factory RightPanelBrushState.initial() => RightPanelBrushState(
    settings: BrushSettings.defaults(),
    presetNames: const [],
    loadedFromEngine: false,
    busy: false,
    lastError: null,
  );

  RightPanelBrushState copyWith({
    BrushSettings? settings,
    List<String>? presetNames,
    bool? loadedFromEngine,
    bool? busy,
    String? Function()? lastError,
  }) {
    return RightPanelBrushState(
      settings: settings ?? this.settings,
      presetNames: presetNames ?? this.presetNames,
      loadedFromEngine: loadedFromEngine ?? this.loadedFromEngine,
      busy: busy ?? this.busy,
      lastError: lastError != null ? lastError() : this.lastError,
    );
  }
}
