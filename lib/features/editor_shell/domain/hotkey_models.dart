import 'package:flutter/services.dart';

enum HotkeyCommandId {
  quitEditor,
  saveProject,
  newComposition,
  projectSettings,
  newPaintLayer,
  timelineFrameLeft,
  timelineFrameRight,
  timelineLayerUp,
  timelineLayerDown,
  timelineDeleteLayer,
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
  HotkeyCommandId.quitEditor: HotkeyBinding(key: 'Q', ctrl: true),
  HotkeyCommandId.saveProject: HotkeyBinding(key: 'S', ctrl: true),
  HotkeyCommandId.newComposition: HotkeyBinding(key: 'N', ctrl: true),
  HotkeyCommandId.projectSettings: HotkeyBinding(
    key: 'K',
    ctrl: true,
    alt: true,
  ),
  HotkeyCommandId.newPaintLayer: HotkeyBinding(key: 'P', ctrl: true, alt: true),
  HotkeyCommandId.timelineFrameLeft: HotkeyBinding(key: 'Left', ctrl: true),
  HotkeyCommandId.timelineFrameRight: HotkeyBinding(key: 'Right', ctrl: true),
  HotkeyCommandId.timelineLayerUp: HotkeyBinding(key: 'Up', ctrl: true),
  HotkeyCommandId.timelineLayerDown: HotkeyBinding(key: 'Down', ctrl: true),
  HotkeyCommandId.timelineDeleteLayer: HotkeyBinding(key: 'Delete'),
};

const Map<String, HotkeyCommandId> hotkeyCommandIniNames = {
  'quitEditor': HotkeyCommandId.quitEditor,
  'saveProject': HotkeyCommandId.saveProject,
  'newComposition': HotkeyCommandId.newComposition,
  'projectSettings': HotkeyCommandId.projectSettings,
  'newPaintLayer': HotkeyCommandId.newPaintLayer,
  'timelineFrameLeft': HotkeyCommandId.timelineFrameLeft,
  'timelineFrameRight': HotkeyCommandId.timelineFrameRight,
  'timelineLayerUp': HotkeyCommandId.timelineLayerUp,
  'timelineLayerDown': HotkeyCommandId.timelineLayerDown,
  'timelineDeleteLayer': HotkeyCommandId.timelineDeleteLayer,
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
    default:
      return compact.length == 1 ? compact.toUpperCase() : compact;
  }
}
