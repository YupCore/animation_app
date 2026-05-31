import 'package:animation_app/shared/engine/viewport_debug_config.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('envTruthy accepts supported truthy values', () {
    expect(envTruthy('1'), isTrue);
    expect(envTruthy('true'), isTrue);
    expect(envTruthy('yes'), isTrue);
    expect(envTruthy('on'), isTrue);
    expect(envTruthy('FALSE'), isFalse);
    expect(envTruthy(null), isFalse);
  });
}
