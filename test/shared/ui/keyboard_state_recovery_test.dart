import 'package:animation_app/shared/ui/keyboard_state_recovery.dart';
import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  tearDown(_releasePressedTestKeys);

  testWidgets('recovers from duplicate key down state assert', (tester) async {
    await tester.pumpWidget(const SizedBox());

    _pressTestKey();
    expect(
      HardwareKeyboard.instance.isPhysicalKeyPressed(
        PhysicalKeyboardKey.escape,
      ),
      isTrue,
    );

    final recovered = recoverKeyboardStateFromFlutterError(
      const FlutterErrorDetails(
        library: 'services library',
        exception:
            "A KeyDownEvent is dispatched, but the state shows that the "
            "physical key is already pressed. `HardwareKeyboard`.",
      ),
    );

    expect(recovered, isTrue);
    expect(
      HardwareKeyboard.instance.isPhysicalKeyPressed(
        PhysicalKeyboardKey.escape,
      ),
      isFalse,
    );
  });

  testWidgets('ignores unrelated Flutter errors', (tester) async {
    await tester.pumpWidget(const SizedBox());

    expect(
      recoverKeyboardStateFromFlutterError(
        const FlutterErrorDetails(
          library: 'widgets library',
          exception: 'layout broke',
        ),
      ),
      isFalse,
    );
  });
}

void _pressTestKey() {
  HardwareKeyboard.instance.handleKeyEvent(
    const KeyDownEvent(
      physicalKey: PhysicalKeyboardKey.escape,
      logicalKey: LogicalKeyboardKey.escape,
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
