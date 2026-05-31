import 'dart:io';

import 'package:flutter_riverpod/flutter_riverpod.dart';

bool envTruthy(String? value) {
  if (value == null || value.isEmpty) {
    return false;
  }
  switch (value.toLowerCase()) {
    case '1':
    case 'true':
    case 'yes':
    case 'on':
      return true;
    default:
      return false;
  }
}

final viewportDebugModeProvider = Provider<bool>(
  (ref) => envTruthy(Platform.environment['ANIMATIONAPP_VIEWPORT_DEBUG']),
);
