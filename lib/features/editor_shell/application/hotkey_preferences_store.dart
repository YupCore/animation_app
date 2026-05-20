import 'dart:io';

import 'package:animation_app/features/editor_shell/domain/hotkey_models.dart';
import 'package:path/path.dart' as p;
import 'package:path_provider/path_provider.dart';

typedef KeybindingsFileResolver = Future<File> Function();

class HotkeyPreferencesStore {
  const HotkeyPreferencesStore({KeybindingsFileResolver? fileResolver})
    : _fileResolver = fileResolver;

  final KeybindingsFileResolver? _fileResolver;

  Future<Map<HotkeyCommandId, HotkeyBinding>> loadOverrides() async {
    final file = await keybindingsFile();
    var overrides = const <HotkeyCommandId, HotkeyBinding>{};
    if (!await file.exists()) {
      await _writeCanonical(file, defaultHotkeyBindings);
      return overrides;
    }
    try {
      overrides = parseHotkeyIni(await file.readAsString());
    } catch (_) {
      overrides = const {};
    }
    await _writeCanonical(file, mergeHotkeyBindings(overrides));
    return overrides;
  }

  Future<File> keybindingsFile() async {
    final fileResolver = _fileResolver;
    if (fileResolver != null) {
      return fileResolver();
    }
    if (Platform.isWindows) {
      final appData = Platform.environment['APPDATA'];
      if (appData != null && appData.trim().isNotEmpty) {
        return File(p.join(appData, 'AnimationAPP', 'keybindings.ini'));
      }
    }
    final supportDir = await getApplicationSupportDirectory();
    return File(p.join(supportDir.path, 'AnimationAPP', 'keybindings.ini'));
  }

  Future<void> _writeCanonical(
    File file,
    Map<HotkeyCommandId, HotkeyBinding> bindings,
  ) async {
    await file.parent.create(recursive: true);
    await file.writeAsString(encodeHotkeyIni(bindings), flush: true);
  }
}
