import 'package:animation_app/features/editor_shell/domain/hotkey_models.dart';
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('HotkeyBinding parses modifiers and normalizes keys', () {
    expect(
      HotkeyBinding.parse('ctrl + alt + k'),
      const HotkeyBinding(key: 'K', ctrl: true, alt: true),
    );
    expect(
      HotkeyBinding.parse('Ctrl+ArrowLeft'),
      const HotkeyBinding(key: 'Left', ctrl: true),
    );
    expect(
      HotkeyBinding.parse('Shift+['),
      const HotkeyBinding(key: 'BracketLeft', shift: true),
    );
    expect(
      HotkeyBinding.parse('Ctrl+Equal'),
      const HotkeyBinding(key: 'Equal', ctrl: true),
    );
    expect(HotkeyBinding.parse('`'), const HotkeyBinding(key: 'Backquote'));
    expect(HotkeyBinding.parse('space'), const HotkeyBinding(key: 'Space'));
    expect(HotkeyBinding.parse('Ctrl+Alt'), isNull);
    expect(HotkeyBinding.parse('Ctrl+S+P'), isNull);
    expect(HotkeyBinding.parse('Ctrl+NoSuchKey'), isNull);
  });

  test('parseHotkeyIni merges valid overrides with defaults', () {
    final overrides = parseHotkeyIni('''
[bindings]
saveProject=Ctrl+Shift+S
viewportZoomIn=Ctrl+Equal
unknownCommand=Ctrl+U
newPaintLayer=bad+value+P
''');
    final bindings = mergeHotkeyBindings(overrides);

    expect(
      bindings[HotkeyCommandId.saveProject],
      const HotkeyBinding(key: 'S', ctrl: true, shift: true),
    );
    expect(
      bindings[HotkeyCommandId.viewportZoomIn],
      const HotkeyBinding(key: 'Equal', ctrl: true),
    );
    expect(
      bindings[HotkeyCommandId.newPaintLayer],
      defaultHotkeyBindings[HotkeyCommandId.newPaintLayer],
    );
    expect(
      bindings[HotkeyCommandId.timelinePrecomposeSelected],
      const HotkeyBinding(key: 'C', ctrl: true, shift: true),
    );
  });

  test('normalizedKeyForEvent treats numpad arrows as arrows', () {
    expect(
      normalizedKeyForEvent(
        const KeyDownEvent(
          physicalKey: PhysicalKeyboardKey.numpad4,
          logicalKey: LogicalKeyboardKey.numpad4,
          timeStamp: Duration.zero,
        ),
      ),
      'Left',
    );
    expect(
      normalizedKeyForEvent(
        const KeyDownEvent(
          physicalKey: PhysicalKeyboardKey.numpad6,
          logicalKey: LogicalKeyboardKey.numpad6,
          timeStamp: Duration.zero,
        ),
      ),
      'Right',
    );
  });

  test('encodeHotkeyIni writes a complete canonical binding file', () {
    final source = encodeHotkeyIni({
      HotkeyCommandId.saveProject: const HotkeyBinding(
        key: 'S',
        ctrl: true,
        shift: true,
      ),
    });

    expect(source, startsWith('[bindings]\n'));
    expect(source, contains('saveProject=Ctrl+Shift+S\n'));
    expect(source, contains('newComposition=Ctrl+N\n'));
    expect(source, contains('selectToolSelection=A\n'));
    expect(source, contains('transformModeCycle=Backquote\n'));
    expect(source, contains('timelineTogglePlayback=Space\n'));
    expect(source, contains('timelineToggleLayerVisibility=V\n'));
    expect(source, contains('timelinePrecomposeSelected=Ctrl+Shift+C\n'));
    expect(parseHotkeyIni(source).keys.toSet(), HotkeyCommandId.values.toSet());
  });
}
