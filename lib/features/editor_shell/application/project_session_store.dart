import 'dart:io';

import 'package:animation_app/features/editor_shell/domain/project_session_state.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:path/path.dart' as p;
import 'package:path_provider/path_provider.dart';

typedef ProjectSessionFileResolver = Future<File> Function();

final projectSessionStoreProvider = Provider<ProjectSessionStore>(
  (ref) => const ProjectSessionStore(),
);

class ProjectSessionStore {
  const ProjectSessionStore({ProjectSessionFileResolver? fileResolver})
    : _fileResolver = fileResolver;

  final ProjectSessionFileResolver? _fileResolver;

  Future<ProjectSessionState> loadSession() async {
    try {
      final file = await sessionFile();
      if (!await file.exists()) {
        return const ProjectSessionState();
      }
      return _parseSessionIni(await file.readAsString());
    } catch (_) {
      return const ProjectSessionState();
    }
  }

  Future<void> saveSession(ProjectSessionState session) async {
    final file = await sessionFile();
    await file.parent.create(recursive: true);
    await file.writeAsString(_encodeSessionIni(session), flush: true);
  }

  Future<File> sessionFile() async {
    final fileResolver = _fileResolver;
    if (fileResolver != null) {
      return fileResolver();
    }
    if (Platform.isWindows) {
      final appData = Platform.environment['APPDATA'];
      if (appData != null && appData.trim().isNotEmpty) {
        return File(p.join(appData, 'AnimationAPP', 'project_session.ini'));
      }
    }
    final supportDir = await getApplicationSupportDirectory();
    return File(p.join(supportDir.path, 'AnimationAPP', 'project_session.ini'));
  }
}

ProjectSessionState _parseSessionIni(String source) {
  try {
    var section = '';
    String? lastProjectPath;
    var sawSessionSection = false;
    for (final rawLine in source.split('\n')) {
      final line = rawLine.trim();
      if (line.isEmpty || line.startsWith(';') || line.startsWith('#')) {
        continue;
      }
      if (line.startsWith('[') && line.endsWith(']')) {
        section = line.substring(1, line.length - 1).trim();
        if (section == 'session') {
          sawSessionSection = true;
        }
        continue;
      }
      final equals = line.indexOf('=');
      if (equals <= 0 || section != 'session') {
        continue;
      }
      final key = line.substring(0, equals).trim();
      if (key == 'lastProjectPath') {
        final value = line.substring(equals + 1).trim();
        lastProjectPath = value.isEmpty ? null : value;
      }
    }
    if (!sawSessionSection) {
      return const ProjectSessionState();
    }
    return ProjectSessionState(lastProjectPath: lastProjectPath);
  } catch (_) {
    return const ProjectSessionState();
  }
}

String _encodeSessionIni(ProjectSessionState session) {
  final buffer = StringBuffer()
    ..writeln('[session]')
    ..writeln('lastProjectPath=${session.lastProjectPath?.trim() ?? ''}');
  return buffer.toString();
}
