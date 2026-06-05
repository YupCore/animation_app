import 'dart:io';

import 'package:animation_app/features/editor_shell/application/editor_preferences_store.dart';
import 'package:animation_app/features/editor_shell/domain/editor_preferences_models.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:path/path.dart' as p;

void main() {
  test('missing preferences file creates canonical defaults', () async {
    final dir = await Directory.systemTemp.createTemp('animation_app_prefs_');
    addTearDown(() => dir.delete(recursive: true));
    final file = File(p.join(dir.path, 'preferences.ini'));
    final store = EditorPreferencesStore(fileResolver: () async => file);

    final preferences = await store.loadPreferences();

    expect(preferences.labelPalette, hasLength(16));
    expect(preferences.labelPalette.first.name, 'Red');
    expect(preferences.labelPalette.first.colorArgb, 0xFFB53838);
    expect(preferences.labelDefaults['solid'], 1);
    expect(preferences.labelDefaults['paint'], 1);
    expect(preferences.labelDefaults['media'], 5);
    expect(preferences.historyLimit, EditorPreferences.defaultHistoryLimit);
    expect(preferences.allowPreviewFrameDropping, isTrue);
    expect(preferences.labelDefaults, isNot(contains('video')));
    expect(preferences.labelDefaults, isNot(contains('still')));
    expect(await file.exists(), isTrue);
    final text = await file.readAsString();
    expect(text, contains('[labelColors]'));
    expect(text, contains('1.color=#FFB53838'));
    expect(text, contains('[labelDefaults]'));
    expect(text, contains('paint=1'));
    expect(text, contains('[history]'));
    expect(text, contains('undoLimit=100'));
    expect(text, contains('[preview]'));
    expect(text, contains('allowFrameDropping=true'));
    expect(text, isNot(contains('video=')));
  });

  test('partial and invalid preferences repair to canonical ini', () async {
    final dir = await Directory.systemTemp.createTemp('animation_app_prefs_');
    addTearDown(() => dir.delete(recursive: true));
    final file = File(p.join(dir.path, 'preferences.ini'));
    await file.writeAsString('''
[labelColors]
1.name=Primary Red
1.color=#112233
2.name=
2.color=not-a-color

[labelDefaults]
solid=Primary Red
composition=

[history]
undoLimit=999

[preview]
allowFrameDropping=false
''');
    final store = EditorPreferencesStore(fileResolver: () async => file);

    final preferences = await store.loadPreferences();

    expect(preferences.labelPalette[0].name, 'Primary Red');
    expect(preferences.labelPalette[0].colorArgb, 0xFF112233);
    expect(preferences.labelPalette[1].name, 'Yellow');
    expect(preferences.labelPalette[1].colorArgb, 0xFFE4D84C);
    expect(preferences.labelDefaults['solid'], 1);
    expect(
      preferences.labelDefaults['composition'],
      EditorPreferences.noneLabelSlot,
    );
    expect(preferences.labelDefaults['paint'], 1);
    expect(preferences.labelDefaults['media'], 5);
    expect(preferences.historyLimit, EditorPreferences.maxHistoryLimit);
    expect(preferences.allowPreviewFrameDropping, isFalse);
    final repaired = await file.readAsString();
    expect(repaired, contains('16.name=Dark Green'));
    expect(repaired, contains('2.color=#FFE4D84C'));
    expect(repaired, contains('composition=0'));
    expect(repaired, contains('paint=1'));
    expect(repaired, contains('undoLimit=500'));
    expect(repaired, contains('allowFrameDropping=false'));
    expect(repaired, isNot(contains('video=')));
  });

  test('palette names colors and defaults round trip', () async {
    final dir = await Directory.systemTemp.createTemp('animation_app_prefs_');
    addTearDown(() => dir.delete(recursive: true));
    final file = File(p.join(dir.path, 'preferences.ini'));
    final store = EditorPreferencesStore(fileResolver: () async => file);
    final defaults = EditorPreferences.defaults();
    final custom = defaults.copyWith(
      labelPalette: [
        defaults.labelPalette.first.copyWith(
          name: 'Render Pass',
          colorArgb: 0xCC010203,
        ),
        ...defaults.labelPalette.skip(1),
      ],
      labelDefaults: {...defaults.labelDefaults, 'solid': 1, 'paint': 8},
      historyLimit: 42,
      allowPreviewFrameDropping: false,
    );

    await store.savePreferences(custom);
    final loaded = await store.loadPreferences();

    expect(loaded.labelPalette.first.name, 'Render Pass');
    expect(loaded.labelPalette.first.colorArgb, 0xCC010203);
    expect(loaded.labelDefaults['solid'], 1);
    expect(loaded.labelDefaults['paint'], 8);
    expect(loaded.historyLimit, 42);
    expect(loaded.allowPreviewFrameDropping, isFalse);
  });
}
