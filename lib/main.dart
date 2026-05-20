import 'package:animation_app/app.dart';
import 'package:animation_app/shared/ui/keyboard_state_recovery.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

void main() {
  installKeyboardStateRecovery();
  runApp(const ProviderScope(child: AnimationApp()));
}
