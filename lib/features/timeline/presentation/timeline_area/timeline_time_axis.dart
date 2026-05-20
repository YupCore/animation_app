import 'package:animation_app/features/timeline/domain/timeline_metrics.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' hide IconButton;

class TimelineRuler extends StatelessWidget {
  const TimelineRuler({required this.metrics, super.key});

  final TimelineMetrics metrics;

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
          startGutter: AppDims.timelineFrameStartGutter,
          color: colors.mutedForeground,
        ),
      ),
    );
  }
}

class TimelineRulerPainter extends CustomPainter {
  const TimelineRulerPainter({
    required this.metrics,
    required this.startGutter,
    required this.color,
  });

  final TimelineMetrics metrics;
  final double startGutter;
  final Color color;

  @override
  void paint(Canvas canvas, Size size) {
    var lastRight = -double.infinity;
    for (
      var frame = 0;
      frame < metrics.durationFrames;
      frame += metrics.majorTickEvery
    ) {
      final label = '${frame + 1}';
      final painter = TextPainter(
        text: TextSpan(
          text: label,
          style: TextStyle(color: color, fontSize: 10),
        ),
        maxLines: 1,
        textDirection: TextDirection.ltr,
      )..layout();
      final x = startGutter + metrics.xForFrame(frame) + 2;
      if (x < lastRight + 3 || x + painter.width > size.width) {
        continue;
      }
      painter.paint(canvas, Offset(x, 4));
      lastRight = x + painter.width;
    }
  }

  @override
  bool shouldRepaint(covariant TimelineRulerPainter oldDelegate) {
    return oldDelegate.metrics.durationFrames != metrics.durationFrames ||
        oldDelegate.metrics.pixelsPerFrame != metrics.pixelsPerFrame ||
        oldDelegate.startGutter != startGutter ||
        oldDelegate.color != color;
  }
}

class TimelineGrid extends StatelessWidget {
  const TimelineGrid({required this.metrics, super.key});

  final TimelineMetrics metrics;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return CustomPaint(
      key: const ValueKey('timeline-frame-grid'),
      painter: TimelineGridPainter(
        metrics: metrics,
        startGutter: AppDims.timelineFrameStartGutter,
        minorColor: colors.border.withValues(alpha: 0.34),
        majorColor: colors.border.withValues(alpha: 0.62),
      ),
    );
  }
}

class TimelineGridPainter extends CustomPainter {
  const TimelineGridPainter({
    required this.metrics,
    required this.startGutter,
    required this.minorColor,
    required this.majorColor,
  });

  final TimelineMetrics metrics;
  final double startGutter;
  final Color minorColor;
  final Color majorColor;

  @override
  void paint(Canvas canvas, Size size) {
    final minorPaint = Paint()
      ..color = minorColor
      ..strokeWidth = 1;
    final majorPaint = Paint()
      ..color = majorColor
      ..strokeWidth = 1;
    for (
      var frame = 0;
      frame <= metrics.durationFrames;
      frame += metrics.minorTickEvery
    ) {
      final x = startGutter + metrics.xForFrame(frame) + 0.5;
      final paint = frame % metrics.majorTickEvery == 0
          ? majorPaint
          : minorPaint;
      canvas.drawLine(Offset(x, 0), Offset(x, size.height), paint);
    }
  }

  @override
  bool shouldRepaint(covariant TimelineGridPainter oldDelegate) {
    return oldDelegate.metrics.durationFrames != metrics.durationFrames ||
        oldDelegate.metrics.pixelsPerFrame != metrics.pixelsPerFrame ||
        oldDelegate.startGutter != startGutter ||
        oldDelegate.minorColor != minorColor ||
        oldDelegate.majorColor != majorColor;
  }
}
