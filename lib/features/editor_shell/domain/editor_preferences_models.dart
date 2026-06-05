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
    required this.historyLimit,
    required this.allowPreviewFrameDropping,
  });

  static const noneLabelName = 'None';
  static const noneLabelSlot = 0;
  static const maxLabelSlot = 16;
  static const missingLabelColorArgb = 0xFF5A5A5A;
  static const defaultHistoryLimit = 100;
  static const minHistoryLimit = 1;
  static const maxHistoryLimit = 500;
  static const defaultAllowPreviewFrameDropping = true;

  final List<EditorLabelPaletteEntry> labelPalette;
  final Map<String, int> labelDefaults;
  final int historyLimit;
  final bool allowPreviewFrameDropping;

  factory EditorPreferences.defaults() => const EditorPreferences(
    labelPalette: defaultEditorLabelPalette,
    labelDefaults: defaultEditorLabelDefaults,
    historyLimit: defaultHistoryLimit,
    allowPreviewFrameDropping: defaultAllowPreviewFrameDropping,
  );

  EditorPreferences copyWith({
    List<EditorLabelPaletteEntry>? labelPalette,
    Map<String, int>? labelDefaults,
    int? historyLimit,
    bool? allowPreviewFrameDropping,
  }) {
    return EditorPreferences(
      labelPalette: labelPalette ?? this.labelPalette,
      labelDefaults: labelDefaults ?? this.labelDefaults,
      historyLimit: historyLimit ?? this.historyLimit,
      allowPreviewFrameDropping:
          allowPreviewFrameDropping ?? this.allowPreviewFrameDropping,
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
  EditorLabelPaletteEntry(slot: 1, name: 'Red', colorArgb: 0xFFB53838),
  EditorLabelPaletteEntry(slot: 2, name: 'Yellow', colorArgb: 0xFFE4D84C),
  EditorLabelPaletteEntry(slot: 3, name: 'Aqua', colorArgb: 0xFFA9CBC7),
  EditorLabelPaletteEntry(slot: 4, name: 'Pink', colorArgb: 0xFFE5BCC9),
  EditorLabelPaletteEntry(slot: 5, name: 'Lavender', colorArgb: 0xFFA9A9CA),
  EditorLabelPaletteEntry(slot: 6, name: 'Peach', colorArgb: 0xFFE7C19E),
  EditorLabelPaletteEntry(slot: 7, name: 'Sea Foam', colorArgb: 0xFFB3C7B3),
  EditorLabelPaletteEntry(slot: 8, name: 'Blue', colorArgb: 0xFF677DE0),
  EditorLabelPaletteEntry(slot: 9, name: 'Green', colorArgb: 0xFF4AA44C),
  EditorLabelPaletteEntry(slot: 10, name: 'Purple', colorArgb: 0xFF8E2C9A),
  EditorLabelPaletteEntry(slot: 11, name: 'Orange', colorArgb: 0xFFE8920D),
  EditorLabelPaletteEntry(slot: 12, name: 'Brown', colorArgb: 0xFF7F452A),
  EditorLabelPaletteEntry(slot: 13, name: 'Fuchsia', colorArgb: 0xFFF46DD6),
  EditorLabelPaletteEntry(slot: 14, name: 'Cyan', colorArgb: 0xFF3DA2A5),
  EditorLabelPaletteEntry(slot: 15, name: 'Sandstone', colorArgb: 0xFFA89677),
  EditorLabelPaletteEntry(slot: 16, name: 'Dark Green', colorArgb: 0xFF1E401E),
];

const defaultEditorLabelDefaults = <String, int>{
  'composition': 15,
  'solid': 1,
  'audio': 7,
  'camera': 4,
  'media': 5,
  'shape': 8,
  'paint': 1,
  'adjustment': 5,
  'nullObject': 1,
  'text': 1,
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
