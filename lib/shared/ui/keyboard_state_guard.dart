import 'dart:ui';

import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart';

class KeyboardStateGuard extends StatefulWidget {
  const KeyboardStateGuard({required this.child, super.key});

  final Widget child;

  @override
  State<KeyboardStateGuard> createState() => _KeyboardStateGuardState();
}

class _KeyboardStateGuardState extends State<KeyboardStateGuard>
    with WidgetsBindingObserver {
  @override
  void initState() {
    super.initState();
    WidgetsBinding.instance.addObserver(this);
  }

  @override
  void dispose() {
    WidgetsBinding.instance.removeObserver(this);
    super.dispose();
  }

  @override
  void didChangeAppLifecycleState(AppLifecycleState state) {
    switch (state) {
      case AppLifecycleState.inactive:
      case AppLifecycleState.hidden:
      case AppLifecycleState.paused:
      case AppLifecycleState.detached:
        releasePressedKeys();
      case AppLifecycleState.resumed:
        break;
    }
  }

  @override
  void didChangeViewFocus(ViewFocusEvent event) {
    if (event.state == ViewFocusState.unfocused) {
      releasePressedKeys();
    }
  }

  @visibleForTesting
  void releasePressedKeys() {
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

  @override
  Widget build(BuildContext context) => widget.child;
}
