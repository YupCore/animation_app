import 'package:animation_app/features/timeline/domain/timeline_metrics.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' hide IconButton;

class TimelineRuler extends StatelessWidget {
  const TimelineRuler({
    required this.metrics,
    this.leadingInset = 0,
    super.key,
  });

  final TimelineMetrics metrics;
  final double leadingInset;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return DecoratedBox(
      key: const ValueKey('timeline-ruler'),
      decoration: BoxDecoration(
        color: colors.tracksHeader.withValues(alpha: 0.88),
        border: Border(bottom: BorderSide(color: colors.border)),
      ),
      child: CustomPaint(
        key: const ValueKey('timeline-ruler-labels'),
        painter: TimelineRulerPainter(
          metrics: metrics,
          startGutter: leadingInset + AppDims.timelineFrameStartGutter,
          timeColor: colors.foreground.withValues(alpha: 0.86),
          frameColor: colors.mutedForeground.withValues(alpha: 0.92),
          timeTickColor: colors.foreground.withValues(alpha: 0.62),
          frameTickColor: colors.mutedForeground.withValues(alpha: 0.72),
        ),
      ),
    );
  }
}

class TimelineRulerPainter extends CustomPainter {
  const TimelineRulerPainter({
    required this.metrics,
    required this.startGutter,
    required this.timeColor,
    required this.frameColor,
    required this.timeTickColor,
    required this.frameTickColor,
  });

  final TimelineMetrics metrics;
  final double startGutter;
  final Color timeColor;
  final Color frameColor;
  final Color timeTickColor;
  final Color frameTickColor;

  @override
  void paint(Canvas canvas, Size size) {
    final timeTickPaint = Paint()
      ..color = timeTickColor
      ..strokeWidth = 1.25;
    final frameTickPaint = Paint()
      ..color = frameTickColor
      ..strokeWidth = 1;
    final tickBottom = size.height - 1;

    for (
      var frame = 0;
      frame <= metrics.durationFrames;
      frame += metrics.timeMajorTickEvery
    ) {
      final x = startGutter + metrics.xForFrame(frame) + 0.5;
      canvas.drawLine(Offset(x, 14), Offset(x, tickBottom), timeTickPaint);
    }

    for (
      var frame = 0;
      frame <= metrics.durationFrames;
      frame += metrics.majorTickEvery
    ) {
      if (frame % metrics.timeMajorTickEvery == 0) {
        continue;
      }
      final x = startGutter + metrics.xForFrame(frame) + 0.5;
      canvas.drawLine(
        Offset(x, tickBottom - 10),
        Offset(x, tickBottom),
        frameTickPaint,
      );
    }

    var lastTimeRight = -double.infinity;
    for (
      var frame = 0;
      frame < metrics.durationFrames;
      frame += metrics.timeMajorTickEvery
    ) {
      final label = metrics.timeLabelForFrame(frame);
      final painter = TextPainter(
        text: TextSpan(
          text: label,
          style: TextStyle(color: timeColor, fontSize: 10),
        ),
        maxLines: 1,
        textDirection: TextDirection.ltr,
      )..layout();
      final tickX = startGutter + metrics.xForFrame(frame) + 0.5;
      final x = _centeredLabelX(
        tickX: tickX,
        labelWidth: painter.width,
        rulerWidth: size.width,
      );
      if (x < lastTimeRight + 8 || x + painter.width > size.width) {
        continue;
      }
      painter.paint(canvas, Offset(x, 1));
      lastTimeRight = x + painter.width;
    }

    var lastFrameRight = -double.infinity;
    for (
      var frame = 0;
      frame < metrics.durationFrames;
      frame += metrics.majorTickEvery
    ) {
      final label = '${frame + 1}';
      final painter = TextPainter(
        text: TextSpan(
          text: label,
          style: TextStyle(color: frameColor, fontSize: 9),
        ),
        maxLines: 1,
        textDirection: TextDirection.ltr,
      )..layout();
      final tickX = startGutter + metrics.xForFrame(frame) + 0.5;
      final x = frame % metrics.timeMajorTickEvery == 0
          ? _rightOfTickLabelX(
              tickX: tickX,
              labelWidth: painter.width,
              rulerWidth: size.width,
            )
          : _centeredLabelX(
              tickX: tickX,
              labelWidth: painter.width,
              rulerWidth: size.width,
            );
      if (x < lastFrameRight + 3 || x + painter.width > size.width) {
        continue;
      }
      painter.paint(canvas, Offset(x, 18));
      lastFrameRight = x + painter.width;
    }
  }

  @override
  bool shouldRepaint(covariant TimelineRulerPainter oldDelegate) {
    return oldDelegate.metrics.durationFrames != metrics.durationFrames ||
        oldDelegate.metrics.pixelsPerFrame != metrics.pixelsPerFrame ||
        oldDelegate.metrics.fpsNumerator != metrics.fpsNumerator ||
        oldDelegate.metrics.fpsDenominator != metrics.fpsDenominator ||
        oldDelegate.startGutter != startGutter ||
        oldDelegate.timeColor != timeColor ||
        oldDelegate.frameColor != frameColor ||
        oldDelegate.timeTickColor != timeTickColor ||
        oldDelegate.frameTickColor != frameTickColor;
  }
}

double _centeredLabelX({
  required double tickX,
  required double labelWidth,
  required double rulerWidth,
}) {
  return (tickX - labelWidth / 2).clamp(0.0, rulerWidth - labelWidth);
}

double _rightOfTickLabelX({
  required double tickX,
  required double labelWidth,
  required double rulerWidth,
}) {
  return (tickX + 4).clamp(0.0, rulerWidth - labelWidth);
}

class TimelineGrid extends StatelessWidget {
  const TimelineGrid({required this.metrics, this.leadingInset = 0, super.key});

  final TimelineMetrics metrics;
  final double leadingInset;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return CustomPaint(
      key: const ValueKey('timeline-frame-grid'),
      painter: TimelineGridPainter(
        metrics: metrics,
        startGutter: leadingInset + AppDims.timelineFrameStartGutter,
        minorColor: colors.border.withValues(alpha: 0.54),
        frameMajorColor: colors.mutedForeground.withValues(alpha: 0.44),
        timeMajorColor: colors.foreground.withValues(alpha: 0.58),
      ),
    );
  }
}

class TimelineGridPainter extends CustomPainter {
  const TimelineGridPainter({
    required this.metrics,
    required this.startGutter,
    required this.minorColor,
    required this.frameMajorColor,
    required this.timeMajorColor,
  });

  final TimelineMetrics metrics;
  final double startGutter;
  final Color minorColor;
  final Color frameMajorColor;
  final Color timeMajorColor;

  @override
  void paint(Canvas canvas, Size size) {
    final minorPaint = Paint()
      ..color = minorColor
      ..strokeWidth = 1;
    final frameMajorPaint = Paint()
      ..color = frameMajorColor
      ..strokeWidth = 1;
    final timeMajorPaint = Paint()
      ..color = timeMajorColor
      ..strokeWidth = 1.5;
    if (metrics.minorTickEvery < metrics.majorTickEvery) {
      for (
        var frame = 0;
        frame <= metrics.durationFrames;
        frame += metrics.minorTickEvery
      ) {
        if (frame % metrics.majorTickEvery == 0 ||
            frame % metrics.timeMajorTickEvery == 0) {
          continue;
        }
        final x = startGutter + metrics.xForFrame(frame) + 0.5;
        canvas.drawLine(Offset(x, 0), Offset(x, size.height), minorPaint);
      }
    }
    for (
      var frame = 0;
      frame <= metrics.durationFrames;
      frame += metrics.majorTickEvery
    ) {
      if (frame % metrics.timeMajorTickEvery == 0) {
        continue;
      }
      final x = startGutter + metrics.xForFrame(frame) + 0.5;
      canvas.drawLine(Offset(x, 0), Offset(x, size.height), frameMajorPaint);
    }
    for (
      var frame = 0;
      frame <= metrics.durationFrames;
      frame += metrics.timeMajorTickEvery
    ) {
      final x = startGutter + metrics.xForFrame(frame) + 0.5;
      canvas.drawLine(Offset(x, 0), Offset(x, size.height), timeMajorPaint);
    }
  }

  @override
  bool shouldRepaint(covariant TimelineGridPainter oldDelegate) {
    return oldDelegate.metrics.durationFrames != metrics.durationFrames ||
        oldDelegate.metrics.pixelsPerFrame != metrics.pixelsPerFrame ||
        oldDelegate.metrics.fpsNumerator != metrics.fpsNumerator ||
        oldDelegate.metrics.fpsDenominator != metrics.fpsDenominator ||
        oldDelegate.startGutter != startGutter ||
        oldDelegate.minorColor != minorColor ||
        oldDelegate.frameMajorColor != frameMajorColor ||
        oldDelegate.timeMajorColor != timeMajorColor;
  }
}
