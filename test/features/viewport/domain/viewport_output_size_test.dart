import 'dart:ui';

import 'package:animation_app/features/viewport/domain/viewport_output_size.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('output size matches viewport logical size at 1x', () {
    final size = computeViewportOutputSize(
      viewportSize: const Size(960, 540),
      devicePixelRatio: 1.0,
    );

    expect(size.width, 960);
    expect(size.height, 540);
  });

  test('output size uses physical display pixels', () {
    final size = computeViewportOutputSize(
      viewportSize: const Size(480, 270),
      devicePixelRatio: 2.0,
    );

    expect(size.width, 960);
    expect(size.height, 540);
  });

  test('output size is stable for same viewport', () {
    final first = computeViewportOutputSize(
      viewportSize: const Size(960, 540),
      devicePixelRatio: 1.0,
    );
    final second = computeViewportOutputSize(
      viewportSize: const Size(960, 540),
      devicePixelRatio: 1.0,
    );

    expect(second.width, first.width);
    expect(second.height, first.height);
  });

  test('output size returns safe 1x1 for invalid viewport dimensions', () {
    final size = computeViewportOutputSize(
      viewportSize: const Size(0, 540),
      devicePixelRatio: 1.0,
    );

    expect(size.width, 1);
    expect(size.height, 1);
  });

  test('output size falls back to 1x when dpr is invalid', () {
    final size = computeViewportOutputSize(
      viewportSize: const Size(300, 200),
      devicePixelRatio: double.nan,
    );

    expect(size.width, 300);
    expect(size.height, 200);
  });
}
