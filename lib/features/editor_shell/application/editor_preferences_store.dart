import 'dart:io';

import 'package:animation_app/features/editor_shell/domain/editor_preferences_models.dart';
import 'package:path/path.dart' as p;
import 'package:path_provider/path_provider.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'editor_preferences_store.g.dart';

typedef PreferencesFileResolver = Future<File> Function();

@Riverpod(keepAlive: true)
EditorPreferencesStore editorPreferencesStore(Ref ref) {
  return const EditorPreferencesStore();
}

class EditorPreferencesStore {
  const EditorPreferencesStore({PreferencesFileResolver? fileResolver})
    : _fileResolver = fileResolver;

  final PreferencesFileResolver? _fileResolver;

  Future<EditorPreferences> loadPreferences() async {
    final file = await preferencesFile();
    if (!await file.exists()) {
      final defaults = EditorPreferences.defaults();
      await savePreferences(defaults);
      return defaults;
    }

    final loaded = _parsePreferencesIni(await file.readAsString());
    await savePreferences(loaded);
    return loaded;
  }

  Future<void> savePreferences(EditorPreferences preferences) async {
    final file = await preferencesFile();
    await file.parent.create(recursive: true);
    await file.writeAsString(_encodePreferencesIni(preferences), flush: true);
  }

  Future<File> preferencesFile() async {
    final fileResolver = _fileResolver;
    if (fileResolver != null) {
      return fileResolver();
    }
    if (Platform.isWindows) {
      final appData = Platform.environment['APPDATA'];
      if (appData != null && appData.trim().isNotEmpty) {
        return File(p.join(appData, 'AnimationAPP', 'preferences.ini'));
      }
    }
    final supportDir = await getApplicationSupportDirectory();
    return File(p.join(supportDir.path, 'AnimationAPP', 'preferences.ini'));
  }
}

EditorPreferences _parsePreferencesIni(String source) {
  try {
    final values = <String, Map<String, String>>{};
    var section = '';
    for (final rawLine in source.split('\n')) {
      final line = rawLine.trim();
      if (line.isEmpty || line.startsWith(';') || line.startsWith('#')) {
        continue;
      }
      if (line.startsWith('[') && line.endsWith(']')) {
        section = line.substring(1, line.length - 1).trim();
        values.putIfAbsent(section, () => <String, String>{});
        continue;
      }
      final equals = line.indexOf('=');
      if (equals <= 0 || section.isEmpty) {
        continue;
      }
      values.putIfAbsent(section, () => <String, String>{})[line
          .substring(0, equals)
          .trim()] = line
          .substring(equals + 1)
          .trim();
    }

    final defaults = EditorPreferences.defaults();
    final colors = values['labelColors'] ?? const <String, String>{};
    final palette = <EditorLabelPaletteEntry>[];
    for (final defaultEntry in defaults.labelPalette) {
      final name = colors['${defaultEntry.slot}.name']?.trim();
      final color = _parseArgb(colors['${defaultEntry.slot}.color']);
      palette.add(
        defaultEntry.copyWith(
          name: name == null || name.isEmpty ? defaultEntry.name : name,
          colorArgb: color ?? defaultEntry.colorArgb,
        ),
      );
    }

    final rawDefaults = values['labelDefaults'] ?? const <String, String>{};
    final labelDefaults = <String, int>{};
    for (final entry in defaults.labelDefaults.entries) {
      final value = rawDefaults[entry.key]?.trim();
      labelDefaults[entry.key] = _parseLabelSlot(value, palette) ?? entry.value;
    }
    final history = values['history'] ?? const <String, String>{};
    final historyLimit =
        _parseHistoryLimit(history['undoLimit']) ?? defaults.historyLimit;
    final preview = values['preview'] ?? const <String, String>{};
    final allowPreviewFrameDropping =
        _parseBool(preview['allowFrameDropping']) ??
        defaults.allowPreviewFrameDropping;
    return EditorPreferences(
      labelPalette: List.unmodifiable(palette),
      labelDefaults: Map.unmodifiable(labelDefaults),
      historyLimit: historyLimit,
      allowPreviewFrameDropping: allowPreviewFrameDropping,
    );
  } catch (_) {
    return EditorPreferences.defaults();
  }
}

String _encodePreferencesIni(EditorPreferences preferences) {
  final buffer = StringBuffer()..writeln('[labelColors]');
  for (final entry in preferences.labelPalette) {
    buffer
      ..writeln('${entry.slot}.name=${entry.name.trim()}')
      ..writeln('${entry.slot}.color=${_formatArgb(entry.colorArgb)}');
  }
  buffer
    ..writeln()
    ..writeln('[labelDefaults]');
  for (final key in defaultEditorLabelDefaults.keys) {
    final value =
        preferences.labelDefaults[key] ?? defaultEditorLabelDefaults[key]!;
    buffer.writeln('$key=$value');
  }
  buffer
    ..writeln()
    ..writeln('[history]')
    ..writeln(
      'undoLimit=${preferences.historyLimit.clamp(EditorPreferences.minHistoryLimit, EditorPreferences.maxHistoryLimit)}',
    )
    ..writeln()
    ..writeln('[preview]')
    ..writeln(
      'allowFrameDropping=${preferences.allowPreviewFrameDropping ? 'true' : 'false'}',
    );
  return buffer.toString();
}

int? _parseHistoryLimit(String? value) {
  final parsed = int.tryParse(value?.trim() ?? '');
  if (parsed == null) {
    return null;
  }
  return parsed
      .clamp(
        EditorPreferences.minHistoryLimit,
        EditorPreferences.maxHistoryLimit,
      )
      .toInt();
}

bool? _parseBool(String? value) {
  final text = value?.trim().toLowerCase();
  if (text == null || text.isEmpty) {
    return null;
  }
  switch (text) {
    case '1':
    case 'true':
    case 'yes':
    case 'on':
      return true;
    case '0':
    case 'false':
    case 'no':
    case 'off':
      return false;
    default:
      return null;
  }
}

int? _parseArgb(String? value) {
  final text = value?.trim();
  if (text == null || !text.startsWith('#')) {
    return null;
  }
  final hex = text.substring(1);
  final parsed = int.tryParse(hex, radix: 16);
  if (parsed == null) {
    return null;
  }
  if (hex.length == 6) {
    return 0xFF000000 | parsed;
  }
  if (hex.length == 8) {
    return parsed;
  }
  return null;
}

int? _parseLabelSlot(String? value, List<EditorLabelPaletteEntry> palette) {
  final text = value?.trim();
  if (text == null) {
    return null;
  }
  if (text.isEmpty || text == EditorPreferences.noneLabelName) {
    return EditorPreferences.noneLabelSlot;
  }
  final slot = int.tryParse(text);
  if (slot != null) {
    return slot >= EditorPreferences.noneLabelSlot &&
            slot <= EditorPreferences.maxLabelSlot
        ? slot
        : null;
  }
  for (final entry in palette) {
    if (entry.name == text) {
      return entry.slot;
    }
  }
  return null;
}

String _formatArgb(int value) {
  return '#${(value & 0xFFFFFFFF).toRadixString(16).padLeft(8, '0').toUpperCase()}';
}
