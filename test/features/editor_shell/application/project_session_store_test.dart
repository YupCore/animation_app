import 'dart:io';

import 'package:animation_app/features/editor_shell/application/project_session_store.dart';
import 'package:animation_app/features/editor_shell/domain/project_session_state.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:path/path.dart' as p;

void main() {
  test('missing session file returns empty state', () async {
    final dir = await Directory.systemTemp.createTemp('animation_app_session_');
    addTearDown(() => dir.delete(recursive: true));
    final file = File(p.join(dir.path, 'project_session.ini'));
    final store = ProjectSessionStore(fileResolver: () async => file);

    final session = await store.loadSession();

    expect(session.lastProjectPath, isNull);
    expect(await file.exists(), isFalse);
  });

  test('last project path round trips', () async {
    final dir = await Directory.systemTemp.createTemp('animation_app_session_');
    addTearDown(() => dir.delete(recursive: true));
    final file = File(p.join(dir.path, 'project_session.ini'));
    final store = ProjectSessionStore(fileResolver: () async => file);

    await store.saveSession(
      const ProjectSessionState(lastProjectPath: 'D:/projects/shot.animproj'),
    );
    final loaded = await store.loadSession();

    expect(loaded.lastProjectPath, 'D:/projects/shot.animproj');
    final text = await file.readAsString();
    expect(text, contains('[session]'));
    expect(text, contains('lastProjectPath=D:/projects/shot.animproj'));
  });

  test('corrupt or partial session file returns empty state', () async {
    final dir = await Directory.systemTemp.createTemp('animation_app_session_');
    addTearDown(() => dir.delete(recursive: true));
    final file = File(p.join(dir.path, 'project_session.ini'));
    await file.writeAsString('''
[other]
lastProjectPath=D:/projects/ignored.animproj
broken line
''');
    final store = ProjectSessionStore(fileResolver: () async => file);

    final loaded = await store.loadSession();

    expect(loaded.lastProjectPath, isNull);
  });
}
