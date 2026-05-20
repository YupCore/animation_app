import 'dart:io';

import 'package:animation_app/features/editor_shell/domain/hotkey_models.dart';
import 'package:path/path.dart' as p;
import 'package:path_provider/path_provider.dart';

class HotkeyPreferencesStore {
  const HotkeyPreferencesStore();

  Future<Map<HotkeyCommandId, HotkeyBinding>> loadOverrides() async {
    final file = await keybindingsFile();
    if (!await file.exists()) {
      return const {};
    }
    try {
      return parseHotkeyIni(await file.readAsString());
    } catch (_) {
      return const {};
    }
  }

  Future<File> keybindingsFile() async {
    if (Platform.isWindows) {
      final appData = Platform.environment['APPDATA'];
      if (appData != null && appData.trim().isNotEmpty) {
        return File(p.join(appData, 'AnimationAPP', 'keybindings.ini'));
      }
    }
    final supportDir = await getApplicationSupportDirectory();
    return File(p.join(supportDir.path, 'AnimationAPP', 'keybindings.ini'));
  }
}
