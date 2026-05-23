import 'dart:io';

import 'package:animation_app/features/editor_shell/application/hotkey_preferences_store.dart';
import 'package:animation_app/features/editor_shell/domain/hotkey_models.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('missing keybindings file is created with defaults', () async {
    final directory = await Directory.systemTemp.createTemp(
      'animation_app_hotkeys_',
    );
    addTearDown(() => directory.delete(recursive: true));
    final file = File('${directory.path}/nested/keybindings.ini');
    final store = HotkeyPreferencesStore(fileResolver: () async => file);

    final overrides = await store.loadOverrides();

    expect(overrides, isEmpty);
    expect(await file.exists(), isTrue);
    final source = await file.readAsString();
    expect(source, contains('quitEditor=Ctrl+Q\n'));
    expect(source, contains('selectToolSelection=A\n'));
    expect(source, contains('timelineFrameRight=Ctrl+Right\n'));
    expect(source, contains('timelineCreateBlankCel=Ctrl+B\n'));
    expect(source, contains('timelineCopyCels=Ctrl+C\n'));
    expect(source, contains('timelinePasteCels=Ctrl+V\n'));
    expect(source, contains('timelineToggleLayerVisibility=V\n'));
    expect(source, contains('timelinePrecomposeSelected=Ctrl+Shift+C\n'));
  });

  test(
    'partial keybindings file preserves valid overrides and adds defaults',
    () async {
      final directory = await Directory.systemTemp.createTemp(
        'animation_app_hotkeys_',
      );
      addTearDown(() => directory.delete(recursive: true));
      final file = File('${directory.path}/keybindings.ini');
      await file.writeAsString('''
[bindings]
saveProject=Ctrl+Shift+S
newPaintLayer=bad+value+P
unknownCommand=Ctrl+U
viewportZoomIn=Ctrl+Equal
''');
      final store = HotkeyPreferencesStore(fileResolver: () async => file);

      final overrides = await store.loadOverrides();

      expect(
        overrides[HotkeyCommandId.saveProject],
        const HotkeyBinding(key: 'S', ctrl: true, shift: true),
      );
      expect(
        overrides[HotkeyCommandId.viewportZoomIn],
        const HotkeyBinding(key: 'Equal', ctrl: true),
      );
      expect(overrides, isNot(contains(HotkeyCommandId.newPaintLayer)));

      final repaired = await file.readAsString();
      expect(repaired, contains('saveProject=Ctrl+Shift+S\n'));
      expect(repaired, contains('newPaintLayer=Ctrl+Alt+P\n'));
      expect(repaired, contains('timelineDeleteSelection=Delete\n'));
      expect(repaired, contains('timelinePrecomposeSelected=Ctrl+Shift+C\n'));
      expect(repaired, isNot(contains('bad+value+P')));
      expect(repaired, isNot(contains('unknownCommand')));
    },
  );

  test('unusable keybindings file is replaced with defaults', () async {
    final directory = await Directory.systemTemp.createTemp(
      'animation_app_hotkeys_',
    );
    addTearDown(() => directory.delete(recursive: true));
    final file = File('${directory.path}/keybindings.ini');
    await file.writeAsString('not ini at all');
    final store = HotkeyPreferencesStore(fileResolver: () async => file);

    final overrides = await store.loadOverrides();

    expect(overrides, isEmpty);
    final repaired = await file.readAsString();
    expect(repaired, contains('saveProject=Ctrl+S\n'));
    expect(repaired, contains('selectToolText=T\n'));
  });
}
