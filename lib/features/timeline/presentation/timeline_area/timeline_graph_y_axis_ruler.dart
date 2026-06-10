import 'dart:math' as math;

import 'package:animation_app/features/timeline/domain/timeline_zoom_geometry.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter/foundation.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' hide Column, Row;

/// Renders the Y axis ticks and labels for the graph editor's value-vs-time
/// plot. The widget is intentionally paint-only: it listens to the viewport's
/// resolved Y range notifier and repaints whenever the range changes, but it
/// holds no business state of its own.
///
/// Width is fixed by `AppDims.timelineGraphYAxisWidth`. Vertical extent is
/// driven by the layout that hosts it (it is placed in a `Row` next to the
/// graph viewport inside the timeline area, not the layer names panel), so
/// the ruler automatically lines up with the plot rect.
class TimelineGraphYAxisRuler extends StatelessWidget {
  const TimelineGraphYAxisRuler({required this.yRangeListenable, super.key});

  final ValueListenable<TimelineGraphValueRange> yRangeListenable;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return SizedBox(
      key: const ValueKey('timeline-graph-y-axis-ruler'),
      width: AppDims.timelineGraphYAxisWidth,
      child: ValueListenableBuilder<TimelineGraphValueRange>(
        valueListenable: yRangeListenable,
        builder: (context, range, _) {
          return CustomPaint(
            painter: _GraphYAxisRulerPainter(
              range: range,
              background: colors.tracksHeader,
              tickColor: colors.mutedForeground.withValues(alpha: 0.85),
              labelColor: colors.foreground.withValues(alpha: 0.92),
              zeroLineColor: colors.primary.withValues(alpha: 0.5),
              borderColor: colors.border,
            ),
          );
        },
      ),
    );
  }
}

class _GraphYAxisRulerPainter extends CustomPainter {
  const _GraphYAxisRulerPainter({
    required this.range,
    required this.background,
    required this.tickColor,
    required this.labelColor,
    required this.zeroLineColor,
    required this.borderColor,
  });

  final TimelineGraphValueRange range;
  final Color background;
  final Color tickColor;
  final Color labelColor;
  final Color zeroLineColor;
  final Color borderColor;

  @override
  void paint(Canvas canvas, Size size) {
    final bg = Paint()..color = background;
    canvas.drawRect(Offset.zero & size, bg);
    final border = Paint()
      ..color = borderColor
      ..strokeWidth = 1;
    canvas.drawLine(
      Offset(size.width - 0.5, 0),
      Offset(size.width - 0.5, size.height),
      border,
    );
    final plot = Rect.fromLTRB(
      0,
      graphPlotInset,
      size.width,
      math.max(graphPlotInset, size.height - graphPlotInset),
    );
    if (plot.height <= 0) {
      return;
    }

    final step = _niceTickStep(range.span, plot.height);
    if (step <= 0) {
      return;
    }
    final firstTick = (range.min / step).ceil() * step;
    final labelInset = AppDims.gapSm;

    final tickPaint = Paint()
      ..color = tickColor
      ..strokeWidth = 1;
    for (var value = firstTick; value <= range.max + 1e-9; value += step) {
      final y = plot.bottom - ((value - range.min) / range.span) * plot.height;
      if (y < plot.top - 0.5 || y > plot.bottom + 0.5) {
        continue;
      }
      final tickRight = size.width - 1;
      canvas.drawLine(
        Offset(tickRight, y),
        Offset(tickRight - 4, y),
        tickPaint,
      );
      final label = _formatValue(value, step);
      final painter = TextPainter(
        text: TextSpan(
          text: label,
          style: TextStyle(color: labelColor, fontSize: 9),
        ),
        textDirection: TextDirection.ltr,
        maxLines: 1,
      )..layout();
      final clampedY = y.clamp(plot.top + 4, plot.bottom - painter.height);
      final labelX = math.max(0.0, size.width - 6 - painter.width);
      painter.paint(canvas, Offset(labelX, clampedY));
    }

    if (range.min < 0 && range.max > 0) {
      final zeroY = plot.bottom - ((0 - range.min) / range.span) * plot.height;
      final zeroPaint = Paint()
        ..color = zeroLineColor
        ..strokeWidth = 1;
      canvas.drawLine(Offset(0, zeroY), Offset(plot.right, zeroY), zeroPaint);
    }
    // Visual padding stub so the right border does not look glued to the
    // last tick's text. (No-op, just reserves labelInset layout space.)
    assert(labelInset > 0);
  }

  @override
  bool shouldRepaint(covariant _GraphYAxisRulerPainter oldDelegate) {
    return oldDelegate.range != range ||
        oldDelegate.background != background ||
        oldDelegate.tickColor != tickColor ||
        oldDelegate.labelColor != labelColor ||
        oldDelegate.zeroLineColor != zeroLineColor ||
        oldDelegate.borderColor != borderColor;
  }
}

/// "Nice" tick step in value space. Targets a label roughly every
/// [targetPixelSpacing] pixels in the plot, using the 1/2/5 × 10^n sequence.
double _niceTickStep(double rangeSpan, double plotHeight) {
  if (!rangeSpan.isFinite || rangeSpan <= 0 || plotHeight <= 0) {
    return 0;
  }
  const targetPixelSpacing = 36.0;
  final rawSteps = (plotHeight / targetPixelSpacing).clamp(1.0, 12.0);
  final rawStep = rangeSpan / rawSteps;
  final exponent = (math.log(rawStep) / math.log(10)).floor();
  final magnitude = math.pow(10.0, exponent).toDouble();
  final normalized = rawStep / magnitude;
  final nice = normalized < 1.5
      ? 1.0
      : normalized < 3.5
      ? 2.0
      : normalized < 7.5
      ? 5.0
      : 10.0;
  return nice * magnitude;
}

String _formatValue(double value, double step) {
  if (value.abs() < 1e-9) {
    return '0';
  }
  // Pick a decimal count based on the step magnitude: small steps need more
  // precision, large steps can be integers.
  final absStep = step.abs();
  var decimals = 0;
  if (absStep < 1) {
    decimals = absStep < 0.01 ? 3 : 2;
  } else if (absStep < 10) {
    decimals = 1;
  }
  // Trim trailing zeros and trailing decimal points for compact labels.
  var text = value.toStringAsFixed(decimals);
  if (text.contains('.')) {
    text = text.replaceFirst(RegExp(r'0+$'), '');
    text = text.replaceFirst(RegExp(r'\.$'), '');
  }
  return text;
}
