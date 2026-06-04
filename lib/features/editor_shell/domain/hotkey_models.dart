import 'package:flutter/services.dart';

enum HotkeyCommandId {
  undo,
  redo,
  quitEditor,
  newProject,
  openProject,
  saveProject,
  saveProjectAs,
  newComposition,
  compositionSettings,
  newPaintLayer,
  timelineTogglePlayback,
  timelineRevealAnimatedProperties,
  timelinePreviousKeyframe,
  timelineNextKeyframe,
  selectToolSelection,
  selectToolTransform,
  selectToolCrop,
  selectToolBrush,
  selectToolPen,
  selectToolEraser,
  selectToolColorPicker,
  selectToolPaintBucket,
  selectToolShape,
  selectToolText,
  selectToolLasso,
  selectToolHand,
  selectToolZoom,
  transformModeRect,
  transformModeTranslate,
  transformModeRotate,
  transformModeScale,
  transformBoundsSource,
  transformBoundsContent,
  transformModeCycle,
  transformPivotCompensationToggle,
  viewportZoomFit,
  viewportZoomActualSize,
  viewportZoomIn,
  viewportZoomOut,
  brushSizeDown,
  brushSizeUp,
  brushHardnessDown,
  brushHardnessUp,
  brushOpacityDown,
  brushOpacityUp,
  timelineFrameLeft,
  timelineFrameRight,
  timelineLayerUp,
  timelineLayerDown,
  timelineCreateBlankCel,
  timelineCopyCels,
  timelinePasteCels,
  timelineDeleteSelection,
  timelineToggleLayerVisibility,
  timelinePrecomposeSelected,
  toggleToolsPanel,
  toggleViewportPanel,
  toggleTimelinePanel,
  togglePropertiesPanel,
  toggleMediaPanel,
  toggleEffectsPanel,
  resetLayout,
  reloadShaders,
}

class HotkeyBinding {
  const HotkeyBinding({
    required this.key,
    this.ctrl = false,
    this.alt = false,
    this.shift = false,
    this.meta = false,
  });

  final String key;
  final bool ctrl;
  final bool alt;
  final bool shift;
  final bool meta;

  static HotkeyBinding? parse(String value) {
    final parts = value
        .split('+')
        .map((part) => part.trim())
        .where((part) => part.isNotEmpty)
        .toList(growable: false);
    if (parts.isEmpty) {
      return null;
    }

    var ctrl = false;
    var alt = false;
    var shift = false;
    var meta = false;
    String? key;

    for (final part in parts) {
      final token = _normalizeToken(part);
      switch (token) {
        case 'Ctrl':
          ctrl = true;
        case 'Alt':
          alt = true;
        case 'Shift':
          shift = true;
        case 'Meta':
          meta = true;
        default:
          if (key != null) {
            return null;
          }
          key = token;
      }
    }

    if (key == null) {
      return null;
    }
    if (!_validHotkeyKeys.contains(key)) {
      return null;
    }
    return HotkeyBinding(
      key: key,
      ctrl: ctrl,
      alt: alt,
      shift: shift,
      meta: meta,
    );
  }

  bool matches(KeyEvent event, HardwareKeyboard keyboard) {
    return key == normalizedKeyForEvent(event) &&
        ctrl == keyboard.isControlPressed &&
        alt == keyboard.isAltPressed &&
        shift == keyboard.isShiftPressed &&
        meta == keyboard.isMetaPressed;
  }

  @override
  String toString() {
    return [
      if (ctrl) 'Ctrl',
      if (alt) 'Alt',
      if (shift) 'Shift',
      if (meta) 'Meta',
      key,
    ].join('+');
  }

  @override
  bool operator ==(Object other) {
    return other is HotkeyBinding &&
        other.key == key &&
        other.ctrl == ctrl &&
        other.alt == alt &&
        other.shift == shift &&
        other.meta == meta;
  }

  @override
  int get hashCode => Object.hash(key, ctrl, alt, shift, meta);
}

const Map<HotkeyCommandId, HotkeyBinding> defaultHotkeyBindings = {
  HotkeyCommandId.undo: HotkeyBinding(key: 'Z', ctrl: true),
  HotkeyCommandId.redo: HotkeyBinding(key: 'Y', ctrl: true),
  HotkeyCommandId.quitEditor: HotkeyBinding(key: 'Q', ctrl: true),
  HotkeyCommandId.newProject: HotkeyBinding(key: 'N', ctrl: true, shift: true),
  HotkeyCommandId.openProject: HotkeyBinding(key: 'O', ctrl: true),
  HotkeyCommandId.saveProject: HotkeyBinding(key: 'S', ctrl: true),
  HotkeyCommandId.saveProjectAs: HotkeyBinding(
    key: 'S',
    ctrl: true,
    shift: true,
  ),
  HotkeyCommandId.newComposition: HotkeyBinding(key: 'N', ctrl: true),
  HotkeyCommandId.compositionSettings: HotkeyBinding(
    key: 'K',
    ctrl: true,
    alt: true,
  ),
  HotkeyCommandId.newPaintLayer: HotkeyBinding(key: 'P', ctrl: true, alt: true),
  HotkeyCommandId.timelineTogglePlayback: HotkeyBinding(key: 'Space'),
  HotkeyCommandId.timelineRevealAnimatedProperties: HotkeyBinding(key: 'U'),
  HotkeyCommandId.timelinePreviousKeyframe: HotkeyBinding(key: 'J'),
  HotkeyCommandId.timelineNextKeyframe: HotkeyBinding(key: 'K'),
  HotkeyCommandId.selectToolSelection: HotkeyBinding(key: 'A'),
  HotkeyCommandId.selectToolTransform: HotkeyBinding(key: 'W'),
  HotkeyCommandId.selectToolCrop: HotkeyBinding(key: 'C'),
  HotkeyCommandId.selectToolBrush: HotkeyBinding(key: 'B'),
  HotkeyCommandId.selectToolPen: HotkeyBinding(key: 'P'),
  HotkeyCommandId.selectToolEraser: HotkeyBinding(key: 'E'),
  HotkeyCommandId.selectToolColorPicker: HotkeyBinding(key: 'I'),
  HotkeyCommandId.selectToolPaintBucket: HotkeyBinding(key: 'G'),
  HotkeyCommandId.selectToolShape: HotkeyBinding(key: 'U'),
  HotkeyCommandId.selectToolText: HotkeyBinding(key: 'T'),
  HotkeyCommandId.selectToolLasso: HotkeyBinding(key: 'L'),
  HotkeyCommandId.selectToolHand: HotkeyBinding(key: 'H'),
  HotkeyCommandId.selectToolZoom: HotkeyBinding(key: 'Z'),
  HotkeyCommandId.transformModeRect: HotkeyBinding(key: '1'),
  HotkeyCommandId.transformModeTranslate: HotkeyBinding(key: '2'),
  HotkeyCommandId.transformModeRotate: HotkeyBinding(key: '3'),
  HotkeyCommandId.transformModeScale: HotkeyBinding(key: '4'),
  HotkeyCommandId.transformBoundsSource: HotkeyBinding(key: '1', shift: true),
  HotkeyCommandId.transformBoundsContent: HotkeyBinding(key: '2', shift: true),
  HotkeyCommandId.transformModeCycle: HotkeyBinding(key: 'Backquote'),
  HotkeyCommandId.transformPivotCompensationToggle: HotkeyBinding(key: 'P'),
  HotkeyCommandId.viewportZoomFit: HotkeyBinding(key: '0', ctrl: true),
  HotkeyCommandId.viewportZoomActualSize: HotkeyBinding(key: '1', ctrl: true),
  HotkeyCommandId.viewportZoomIn: HotkeyBinding(key: 'Equal', ctrl: true),
  HotkeyCommandId.viewportZoomOut: HotkeyBinding(key: 'Minus', ctrl: true),
  HotkeyCommandId.brushSizeDown: HotkeyBinding(key: 'BracketLeft'),
  HotkeyCommandId.brushSizeUp: HotkeyBinding(key: 'BracketRight'),
  HotkeyCommandId.brushHardnessDown: HotkeyBinding(
    key: 'BracketLeft',
    shift: true,
  ),
  HotkeyCommandId.brushHardnessUp: HotkeyBinding(
    key: 'BracketRight',
    shift: true,
  ),
  HotkeyCommandId.brushOpacityDown: HotkeyBinding(
    key: 'BracketLeft',
    alt: true,
  ),
  HotkeyCommandId.brushOpacityUp: HotkeyBinding(key: 'BracketRight', alt: true),
  HotkeyCommandId.timelineFrameLeft: HotkeyBinding(key: 'Left', ctrl: true),
  HotkeyCommandId.timelineFrameRight: HotkeyBinding(key: 'Right', ctrl: true),
  HotkeyCommandId.timelineLayerUp: HotkeyBinding(key: 'Up', ctrl: true),
  HotkeyCommandId.timelineLayerDown: HotkeyBinding(key: 'Down', ctrl: true),
  HotkeyCommandId.timelineCreateBlankCel: HotkeyBinding(key: 'B', ctrl: true),
  HotkeyCommandId.timelineCopyCels: HotkeyBinding(key: 'C', ctrl: true),
  HotkeyCommandId.timelinePasteCels: HotkeyBinding(key: 'V', ctrl: true),
  HotkeyCommandId.timelineDeleteSelection: HotkeyBinding(key: 'Delete'),
  HotkeyCommandId.timelineToggleLayerVisibility: HotkeyBinding(key: 'V'),
  HotkeyCommandId.timelinePrecomposeSelected: HotkeyBinding(
    key: 'C',
    ctrl: true,
    shift: true,
  ),
  HotkeyCommandId.toggleToolsPanel: HotkeyBinding(
    key: '1',
    ctrl: true,
    alt: true,
  ),
  HotkeyCommandId.toggleViewportPanel: HotkeyBinding(
    key: '2',
    ctrl: true,
    alt: true,
  ),
  HotkeyCommandId.toggleTimelinePanel: HotkeyBinding(
    key: '3',
    ctrl: true,
    alt: true,
  ),
  HotkeyCommandId.togglePropertiesPanel: HotkeyBinding(
    key: '4',
    ctrl: true,
    alt: true,
  ),
  HotkeyCommandId.toggleMediaPanel: HotkeyBinding(
    key: '5',
    ctrl: true,
    alt: true,
  ),
  HotkeyCommandId.toggleEffectsPanel: HotkeyBinding(
    key: '6',
    ctrl: true,
    alt: true,
  ),
  HotkeyCommandId.resetLayout: HotkeyBinding(key: '0', ctrl: true, alt: true),
  HotkeyCommandId.reloadShaders: HotkeyBinding(key: 'F5', ctrl: true, shift: true),
};

String hotkeyCommandIniName(HotkeyCommandId command) {
  for (final entry in hotkeyCommandIniNames.entries) {
    if (entry.value == command) {
      return entry.key;
    }
  }
  throw ArgumentError.value(command, 'command', 'Unknown hotkey command');
}

const Map<String, HotkeyCommandId> hotkeyCommandIniNames = {
  'undo': HotkeyCommandId.undo,
  'redo': HotkeyCommandId.redo,
  'quitEditor': HotkeyCommandId.quitEditor,
  'newProject': HotkeyCommandId.newProject,
  'openProject': HotkeyCommandId.openProject,
  'saveProject': HotkeyCommandId.saveProject,
  'saveProjectAs': HotkeyCommandId.saveProjectAs,
  'newComposition': HotkeyCommandId.newComposition,
  'compositionSettings': HotkeyCommandId.compositionSettings,
  'newPaintLayer': HotkeyCommandId.newPaintLayer,
  'timelineTogglePlayback': HotkeyCommandId.timelineTogglePlayback,
  'timelineRevealAnimatedProperties':
      HotkeyCommandId.timelineRevealAnimatedProperties,
  'timelinePreviousKeyframe': HotkeyCommandId.timelinePreviousKeyframe,
  'timelineNextKeyframe': HotkeyCommandId.timelineNextKeyframe,
  'selectToolSelection': HotkeyCommandId.selectToolSelection,
  'selectToolTransform': HotkeyCommandId.selectToolTransform,
  'selectToolCrop': HotkeyCommandId.selectToolCrop,
  'selectToolBrush': HotkeyCommandId.selectToolBrush,
  'selectToolPen': HotkeyCommandId.selectToolPen,
  'selectToolEraser': HotkeyCommandId.selectToolEraser,
  'selectToolColorPicker': HotkeyCommandId.selectToolColorPicker,
  'selectToolPaintBucket': HotkeyCommandId.selectToolPaintBucket,
  'selectToolShape': HotkeyCommandId.selectToolShape,
  'selectToolText': HotkeyCommandId.selectToolText,
  'selectToolLasso': HotkeyCommandId.selectToolLasso,
  'selectToolHand': HotkeyCommandId.selectToolHand,
  'selectToolZoom': HotkeyCommandId.selectToolZoom,
  'transformModeRect': HotkeyCommandId.transformModeRect,
  'transformModeTranslate': HotkeyCommandId.transformModeTranslate,
  'transformModeRotate': HotkeyCommandId.transformModeRotate,
  'transformModeScale': HotkeyCommandId.transformModeScale,
  'transformBoundsSource': HotkeyCommandId.transformBoundsSource,
  'transformBoundsContent': HotkeyCommandId.transformBoundsContent,
  'transformModeCycle': HotkeyCommandId.transformModeCycle,
  'transformPivotCompensationToggle':
      HotkeyCommandId.transformPivotCompensationToggle,
  'viewportZoomFit': HotkeyCommandId.viewportZoomFit,
  'viewportZoomActualSize': HotkeyCommandId.viewportZoomActualSize,
  'viewportZoomIn': HotkeyCommandId.viewportZoomIn,
  'viewportZoomOut': HotkeyCommandId.viewportZoomOut,
  'brushSizeDown': HotkeyCommandId.brushSizeDown,
  'brushSizeUp': HotkeyCommandId.brushSizeUp,
  'brushHardnessDown': HotkeyCommandId.brushHardnessDown,
  'brushHardnessUp': HotkeyCommandId.brushHardnessUp,
  'brushOpacityDown': HotkeyCommandId.brushOpacityDown,
  'brushOpacityUp': HotkeyCommandId.brushOpacityUp,
  'timelineFrameLeft': HotkeyCommandId.timelineFrameLeft,
  'timelineFrameRight': HotkeyCommandId.timelineFrameRight,
  'timelineLayerUp': HotkeyCommandId.timelineLayerUp,
  'timelineLayerDown': HotkeyCommandId.timelineLayerDown,
  'timelineCreateBlankCel': HotkeyCommandId.timelineCreateBlankCel,
  'timelineCopyCels': HotkeyCommandId.timelineCopyCels,
  'timelinePasteCels': HotkeyCommandId.timelinePasteCels,
  'timelineDeleteSelection': HotkeyCommandId.timelineDeleteSelection,
  'timelineToggleLayerVisibility':
      HotkeyCommandId.timelineToggleLayerVisibility,
  'timelinePrecomposeSelected': HotkeyCommandId.timelinePrecomposeSelected,
  'toggleToolsPanel': HotkeyCommandId.toggleToolsPanel,
  'toggleViewportPanel': HotkeyCommandId.toggleViewportPanel,
  'toggleTimelinePanel': HotkeyCommandId.toggleTimelinePanel,
  'togglePropertiesPanel': HotkeyCommandId.togglePropertiesPanel,
  'toggleMediaPanel': HotkeyCommandId.toggleMediaPanel,
  'toggleEffectsPanel': HotkeyCommandId.toggleEffectsPanel,
  'resetLayout': HotkeyCommandId.resetLayout,
  'reloadShaders': HotkeyCommandId.reloadShaders,
};

Map<HotkeyCommandId, HotkeyBinding> parseHotkeyIni(String source) {
  final bindings = <HotkeyCommandId, HotkeyBinding>{};
  var inBindingsSection = false;
  for (final rawLine in source.split('\n')) {
    final line = rawLine.trim();
    if (line.isEmpty || line.startsWith(';') || line.startsWith('#')) {
      continue;
    }
    if (line.startsWith('[') && line.endsWith(']')) {
      inBindingsSection = line.substring(1, line.length - 1) == 'bindings';
      continue;
    }
    if (!inBindingsSection) {
      continue;
    }
    final separator = line.indexOf('=');
    if (separator <= 0) {
      continue;
    }
    final command = hotkeyCommandIniNames[line.substring(0, separator).trim()];
    if (command == null) {
      continue;
    }
    final binding = HotkeyBinding.parse(line.substring(separator + 1));
    if (binding != null) {
      bindings[command] = binding;
    }
  }
  return bindings;
}

Map<HotkeyCommandId, HotkeyBinding> mergeHotkeyBindings(
  Map<HotkeyCommandId, HotkeyBinding> overrides,
) {
  return {...defaultHotkeyBindings, ...overrides};
}

String encodeHotkeyIni(Map<HotkeyCommandId, HotkeyBinding> bindings) {
  final merged = mergeHotkeyBindings(bindings);
  final buffer = StringBuffer()..writeln('[bindings]');
  for (final command in HotkeyCommandId.values) {
    final binding = merged[command] ?? defaultHotkeyBindings[command];
    if (binding == null) {
      continue;
    }
    buffer.writeln('${hotkeyCommandIniName(command)}=$binding');
  }
  return buffer.toString();
}

String normalizedKeyForEvent(KeyEvent event) {
  final logicalKey = event.logicalKey;
  final physicalKey = event.physicalKey;
  if (logicalKey == LogicalKeyboardKey.arrowLeft ||
      physicalKey == PhysicalKeyboardKey.numpad4) {
    return 'Left';
  }
  if (logicalKey == LogicalKeyboardKey.arrowRight ||
      physicalKey == PhysicalKeyboardKey.numpad6) {
    return 'Right';
  }
  if (logicalKey == LogicalKeyboardKey.arrowUp ||
      physicalKey == PhysicalKeyboardKey.numpad8) {
    return 'Up';
  }
  if (logicalKey == LogicalKeyboardKey.arrowDown ||
      physicalKey == PhysicalKeyboardKey.numpad2) {
    return 'Down';
  }
  if (logicalKey == LogicalKeyboardKey.delete) {
    return 'Delete';
  }
  if (logicalKey == LogicalKeyboardKey.space) {
    return 'Space';
  }
  if (logicalKey == LogicalKeyboardKey.equal) {
    return 'Equal';
  }
  if (logicalKey == LogicalKeyboardKey.minus) {
    return 'Minus';
  }
  if (logicalKey == LogicalKeyboardKey.bracketLeft) {
    return 'BracketLeft';
  }
  if (logicalKey == LogicalKeyboardKey.bracketRight) {
    return 'BracketRight';
  }
  if (logicalKey == LogicalKeyboardKey.backquote) {
    return 'Backquote';
  }

  final keyLabel = logicalKey.keyLabel.trim();
  if (keyLabel.length == 1) {
    return keyLabel.toUpperCase();
  }
  return _normalizeToken(logicalKey.debugName ?? keyLabel);
}

String _normalizeToken(String token) {
  final compact = token.trim().replaceAll(' ', '');
  final lower = compact.toLowerCase();
  switch (lower) {
    case 'control':
    case 'ctrl':
      return 'Ctrl';
    case 'alternate':
    case 'option':
    case 'alt':
      return 'Alt';
    case 'shift':
      return 'Shift';
    case 'meta':
    case 'cmd':
    case 'command':
    case 'win':
    case 'super':
      return 'Meta';
    case 'arrowleft':
    case 'left':
      return 'Left';
    case 'arrowright':
    case 'right':
      return 'Right';
    case 'arrowup':
    case 'up':
      return 'Up';
    case 'arrowdown':
    case 'down':
      return 'Down';
    case 'del':
    case 'delete':
      return 'Delete';
    case 'space':
    case 'spacebar':
      return 'Space';
    case '0':
    case 'digit0':
      return '0';
    case '1':
    case 'digit1':
      return '1';
    case '2':
    case 'digit2':
      return '2';
    case '3':
    case 'digit3':
      return '3';
    case '4':
    case 'digit4':
      return '4';
    case '5':
    case 'digit5':
      return '5';
    case '6':
    case 'digit6':
      return '6';
    case '=':
    case '+':
    case 'equal':
    case 'equals':
    case 'plus':
      return 'Equal';
    case '-':
    case 'minus':
      return 'Minus';
    case '[':
    case 'bracketleft':
    case 'leftbracket':
      return 'BracketLeft';
    case ']':
    case 'bracketright':
    case 'rightbracket':
      return 'BracketRight';
    case '`':
    case 'backquote':
    case 'grave':
    case 'graveaccent':
      return 'Backquote';
    default:
      return compact.length == 1 ? compact.toUpperCase() : compact;
  }
}

const Set<String> _validHotkeyKeys = {
  'A',
  'B',
  'C',
  'D',
  'E',
  'F',
  'G',
  'H',
  'I',
  'J',
  'K',
  'L',
  'M',
  'N',
  'O',
  'P',
  'Q',
  'R',
  'S',
  'T',
  'U',
  'V',
  'W',
  'X',
  'Y',
  'Z',
  '0',
  '1',
  '2',
  '3',
  '4',
  '5',
  '6',
  '7',
  '8',
  '9',
  'Left',
  'Right',
  'Up',
  'Down',
  'Delete',
  'Space',
  'Equal',
  'Minus',
  'BracketLeft',
  'BracketRight',
  'Backquote',
  // Function keys. The default binding for reloadShaders is F5
  // (Ctrl+Shift+F5) and the engine now treats F1..F12 as legal
  // editor hotkeys. Add the set here so parseHotkeyIni round-trips
  // the default bindings through encodeHotkeyIni.
  'F1',
  'F2',
  'F3',
  'F4',
  'F5',
  'F6',
  'F7',
  'F8',
  'F9',
  'F10',
  'F11',
  'F12',
};
