import 'dart:ui';

import 'package:animation_app/shared/ui/keyboard_state_guard.dart';
import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  tearDown(_releasePressedTestKeys);

  testWidgets('releases pressed keys when app becomes inactive', (
    tester,
  ) async {
    await tester.pumpWidget(const KeyboardStateGuard(child: SizedBox()));

    _pressTestKey();
    expect(
      HardwareKeyboard.instance.isPhysicalKeyPressed(PhysicalKeyboardKey.keyE),
      isTrue,
    );

    tester.binding.handleAppLifecycleStateChanged(AppLifecycleState.inactive);

    expect(
      HardwareKeyboard.instance.isPhysicalKeyPressed(PhysicalKeyboardKey.keyE),
      isFalse,
    );
  });

  testWidgets('releases pressed keys when view loses focus', (tester) async {
    await tester.pumpWidget(const KeyboardStateGuard(child: SizedBox()));

    _pressTestKey();
    expect(
      HardwareKeyboard.instance.isPhysicalKeyPressed(PhysicalKeyboardKey.keyE),
      isTrue,
    );

    tester.binding.handleViewFocusChanged(
      const ViewFocusEvent(
        viewId: 0,
        state: ViewFocusState.unfocused,
        direction: ViewFocusDirection.undefined,
      ),
    );

    expect(
      HardwareKeyboard.instance.isPhysicalKeyPressed(PhysicalKeyboardKey.keyE),
      isFalse,
    );
  });
}

void _pressTestKey() {
  HardwareKeyboard.instance.handleKeyEvent(
    const KeyDownEvent(
      physicalKey: PhysicalKeyboardKey.keyE,
      logicalKey: LogicalKeyboardKey.keyE,
      character: 'e',
      timeStamp: Duration.zero,
    ),
  );
}

void _releasePressedTestKeys() {
  final keyboard = HardwareKeyboard.instance;
  for (final physicalKey in keyboard.physicalKeysPressed.toList()) {
    final logicalKey = keyboard.lookUpLayout(physicalKey);
    if (logicalKey == null) {
      continue;
    }
    keyboard.handleKeyEvent(
      KeyUpEvent(
        physicalKey: physicalKey,
        logicalKey: logicalKey,
        timeStamp: Duration.zero,
        synthesized: true,
      ),
    );
  }
}
