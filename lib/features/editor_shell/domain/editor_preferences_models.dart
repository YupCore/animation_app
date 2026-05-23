class EditorLabelPaletteEntry {
  const EditorLabelPaletteEntry({
    required this.slot,
    required this.name,
    required this.colorArgb,
  });

  final int slot;
  final String name;
  final int colorArgb;

  EditorLabelPaletteEntry copyWith({String? name, int? colorArgb}) {
    return EditorLabelPaletteEntry(
      slot: slot,
      name: name ?? this.name,
      colorArgb: colorArgb ?? this.colorArgb,
    );
  }
}

class EditorPreferences {
  const EditorPreferences({
    required this.labelPalette,
    required this.labelDefaults,
  });

  static const noneLabelName = 'None';
  static const noneLabelSlot = 0;
  static const maxLabelSlot = 16;
  static const missingLabelColorArgb = 0xFF5A5A5A;

  final List<EditorLabelPaletteEntry> labelPalette;
  final Map<String, int> labelDefaults;

  factory EditorPreferences.defaults() => const EditorPreferences(
    labelPalette: defaultEditorLabelPalette,
    labelDefaults: defaultEditorLabelDefaults,
  );

  EditorPreferences copyWith({
    List<EditorLabelPaletteEntry>? labelPalette,
    Map<String, int>? labelDefaults,
  }) {
    return EditorPreferences(
      labelPalette: labelPalette ?? this.labelPalette,
      labelDefaults: labelDefaults ?? this.labelDefaults,
    );
  }
}

class EditorPreferencesState {
  const EditorPreferencesState({
    required this.preferences,
    this.preferencesWindowOpen = false,
    this.preferencesWindowRequestId = 0,
    this.busy = false,
    this.errorMessage,
  });

  final EditorPreferences preferences;
  final bool preferencesWindowOpen;
  final int preferencesWindowRequestId;
  final bool busy;
  final String? errorMessage;

  EditorPreferencesState copyWith({
    EditorPreferences? preferences,
    bool? preferencesWindowOpen,
    int? preferencesWindowRequestId,
    bool? busy,
    String? Function()? errorMessage,
  }) {
    return EditorPreferencesState(
      preferences: preferences ?? this.preferences,
      preferencesWindowOpen:
          preferencesWindowOpen ?? this.preferencesWindowOpen,
      preferencesWindowRequestId:
          preferencesWindowRequestId ?? this.preferencesWindowRequestId,
      busy: busy ?? this.busy,
      errorMessage: errorMessage != null ? errorMessage() : this.errorMessage,
    );
  }
}

class ResolvedEditorLabel {
  const ResolvedEditorLabel({
    required this.slot,
    required this.name,
    required this.colorArgb,
    required this.missing,
  });

  final int slot;
  final String name;
  final int colorArgb;
  final bool missing;

  bool get hasLabel => slot != EditorPreferences.noneLabelSlot;
}

const defaultEditorLabelPalette = <EditorLabelPaletteEntry>[
  EditorLabelPaletteEntry(slot: 1, name: 'Red', colorArgb: 0xFFB03A3D),
  EditorLabelPaletteEntry(slot: 2, name: 'Yellow', colorArgb: 0xFFE1D54A),
  EditorLabelPaletteEntry(slot: 3, name: 'Aqua', colorArgb: 0xFF9FC7C3),
  EditorLabelPaletteEntry(slot: 4, name: 'Pink', colorArgb: 0xFFD8A8B7),
  EditorLabelPaletteEntry(slot: 5, name: 'Lavender', colorArgb: 0xFFA9A6C8),
  EditorLabelPaletteEntry(slot: 6, name: 'Peach', colorArgb: 0xFFDFB58C),
  EditorLabelPaletteEntry(slot: 7, name: 'Sea Foam', colorArgb: 0xFFA9BDA9),
  EditorLabelPaletteEntry(slot: 8, name: 'Blue', colorArgb: 0xFF5D78D6),
  EditorLabelPaletteEntry(slot: 9, name: 'Green', colorArgb: 0xFF48A34F),
  EditorLabelPaletteEntry(slot: 10, name: 'Purple', colorArgb: 0xFF9A2AAD),
  EditorLabelPaletteEntry(slot: 11, name: 'Orange', colorArgb: 0xFFD98512),
  EditorLabelPaletteEntry(slot: 12, name: 'Brown', colorArgb: 0xFF925332),
  EditorLabelPaletteEntry(slot: 13, name: 'Fuchsia', colorArgb: 0xFFE65BB7),
  EditorLabelPaletteEntry(slot: 14, name: 'Cyan', colorArgb: 0xFF45B7B5),
  EditorLabelPaletteEntry(slot: 15, name: 'Sandstone', colorArgb: 0xFFB3A684),
  EditorLabelPaletteEntry(slot: 16, name: 'Dark Green', colorArgb: 0xFF255E2C),
];

const defaultEditorLabelDefaults = <String, int>{
  'composition': EditorPreferences.noneLabelSlot,
  'solid': EditorPreferences.noneLabelSlot,
  'video': EditorPreferences.noneLabelSlot,
  'camera': EditorPreferences.noneLabelSlot,
  'audio': EditorPreferences.noneLabelSlot,
  'light': EditorPreferences.noneLabelSlot,
  'still': EditorPreferences.noneLabelSlot,
  'shape': EditorPreferences.noneLabelSlot,
  'folder': EditorPreferences.noneLabelSlot,
  'adjustment': EditorPreferences.noneLabelSlot,
  'nullObject': EditorPreferences.noneLabelSlot,
  'text': EditorPreferences.noneLabelSlot,
  'markerComment': EditorPreferences.noneLabelSlot,
  'markerSegmentation': EditorPreferences.noneLabelSlot,
};

int defaultLabelSlotForLayerKind(EditorPreferences preferences, String key) {
  final slot =
      preferences.labelDefaults[key] ?? EditorPreferences.noneLabelSlot;
  return slot < EditorPreferences.noneLabelSlot ||
          slot > EditorPreferences.maxLabelSlot
      ? EditorPreferences.noneLabelSlot
      : slot;
}

ResolvedEditorLabel resolveEditorLabel(
  EditorPreferences preferences,
  int labelSlot,
) {
  if (labelSlot == EditorPreferences.noneLabelSlot) {
    return const ResolvedEditorLabel(
      slot: EditorPreferences.noneLabelSlot,
      name: '',
      colorArgb: 0,
      missing: false,
    );
  }
  for (final entry in preferences.labelPalette) {
    if (entry.slot == labelSlot) {
      return ResolvedEditorLabel(
        slot: labelSlot,
        name: entry.name,
        colorArgb: entry.colorArgb,
        missing: false,
      );
    }
  }
  return ResolvedEditorLabel(
    slot: labelSlot,
    name: 'Label $labelSlot',
    colorArgb: EditorPreferences.missingLabelColorArgb,
    missing: true,
  );
}
