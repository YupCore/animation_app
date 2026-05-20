import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart';

FlutterExceptionHandler? _previousFlutterErrorHandler;
bool _keyboardStateRecoveryInstalled = false;
bool _recoveringKeyboardState = false;

void installKeyboardStateRecovery() {
  assert(() {
    if (_keyboardStateRecoveryInstalled) {
      return true;
    }
    _keyboardStateRecoveryInstalled = true;
    _previousFlutterErrorHandler = FlutterError.onError;
    FlutterError.onError = (details) {
      if (recoverKeyboardStateFromFlutterError(details)) {
        return;
      }
      final previous = _previousFlutterErrorHandler;
      if (previous != null) {
        previous(details);
      } else {
        FlutterError.presentError(details);
      }
    };
    return true;
  }());
}

@visibleForTesting
bool recoverKeyboardStateFromFlutterError(FlutterErrorDetails details) {
  if (_recoveringKeyboardState || !_isHardwareKeyboardStateAssert(details)) {
    return false;
  }

  _recoveringKeyboardState = true;
  try {
    _releasePressedKeys();
  } finally {
    _recoveringKeyboardState = false;
  }
  return true;
}

bool _isHardwareKeyboardStateAssert(FlutterErrorDetails details) {
  if (details.library != 'services library') {
    return false;
  }
  final message = details.exceptionAsString();
  return message.contains('HardwareKeyboard') &&
      message.contains('state shows that the physical key') &&
      (message.contains('already pressed') ||
          message.contains('not pressed') ||
          message.contains('different logical key'));
}

void _releasePressedKeys() {
  final keyboard = HardwareKeyboard.instance;
  final pressedKeys = keyboard.physicalKeysPressed.toList(growable: false);
  if (pressedKeys.isEmpty) {
    return;
  }

  final timeStamp = WidgetsBinding.instance.currentSystemFrameTimeStamp;
  for (final physicalKey in pressedKeys) {
    final logicalKey = keyboard.lookUpLayout(physicalKey);
    if (logicalKey == null) {
      continue;
    }
    keyboard.handleKeyEvent(
      KeyUpEvent(
        physicalKey: physicalKey,
        logicalKey: logicalKey,
        timeStamp: timeStamp,
        synthesized: true,
      ),
    );
  }
}
