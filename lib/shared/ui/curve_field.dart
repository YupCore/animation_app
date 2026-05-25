import 'dart:math' as math;

import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/app_tooltip.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

const double _curveHeight = 96;
const double _pointHitRadius = 12;
const double _pointRadius = 4;
const double _activePointRadius = 5.5;
const double _pointStrokeWidth = 2;
const double _plotInset = _activePointRadius + _pointStrokeWidth + 1;
const double _boundsTopGutter = 14;
const double _boundsBottomGutter = 16;
const double _boundsLabelPadding = 6;
const double _boundsLabelFontSize = 10;

class CurveFieldBounds {
  const CurveFieldBounds({
    this.xMin = 0.0,
    this.xMax = 1.0,
    this.yMax = 1.0,
    this.decimals = 1,
  });

  final double xMin;
  final double xMax;
  final double yMax;
  final int decimals;

  String format(double value) => value.toStringAsFixed(decimals);

  @override
  bool operator ==(Object other) {
    return other is CurveFieldBounds &&
        other.xMin == xMin &&
        other.xMax == xMax &&
        other.yMax == yMax &&
        other.decimals == decimals;
  }

  @override
  int get hashCode => Object.hash(xMin, xMax, yMax, decimals);
}

class CurveField extends StatefulWidget {
  const CurveField({
    required this.fieldId,
    required this.value,
    required this.interpolation,
    required this.onInterpolationChanged,
    required this.onChanged,
    required this.onChangeCommitted,
    this.onInterpolationAndCurveCommitted,
    this.label = 'Curve',
    this.bounds = const CurveFieldBounds(),
    this.fieldKey,
    super.key,
  });

  final String fieldId;
  final String label;
  final List<CurvePoint> value;
  final CurveInterpolation interpolation;
  final ValueChanged<CurveInterpolation> onInterpolationChanged;
  final void Function(CurveInterpolation interpolation, List<CurvePoint> curve)?
  onInterpolationAndCurveCommitted;
  final ValueChanged<List<CurvePoint>> onChanged;
  final ValueChanged<List<CurvePoint>> onChangeCommitted;
  final CurveFieldBounds bounds;
  final Key? fieldKey;

  @override
  State<CurveField> createState() => _CurveFieldState();
}

class _CurveFieldState extends State<CurveField> {
  List<CurvePoint>? _draft;
  int? _activeIndex;

  List<CurvePoint> get _points =>
      _draft ??
      _normalizeCurvePoints(
        widget.value,
        fallbackInterpolation: widget.interpolation,
      );

  @override
  void didUpdateWidget(covariant CurveField oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (_draft != null &&
        _samePoints(
          _draft!,
          _normalizeCurvePoints(
            widget.value,
            fallbackInterpolation: widget.interpolation,
          ),
        )) {
      _draft = null;
    }
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      spacing: AppDims.gapSm,
      children: [
        Row(
          children: [
            Expanded(
              child: Text(
                widget.label,
                style: TextStyle(
                  color: colors.mutedForeground,
                  fontSize: 11,
                  height: 1,
                  fontWeight: FontWeight.w700,
                ),
              ),
            ),
            SizedBox(
              width: 126,
              child: Select<CurveInterpolation>(
                value: widget.interpolation,
                itemBuilder: (context, item) => Text(_interpolationName(item)),
                onChanged: (next) {
                  if (next != null) {
                    _applyInterpolationToAll(next);
                  }
                },
                popup: SelectPopup(
                  items: SelectItemList(
                    children: [
                      for (final item in CurveInterpolation.values)
                        SelectItemButton(
                          value: item,
                          child: Text(_interpolationName(item)),
                        ),
                    ],
                  ),
                ).call,
              ),
            ),
            AppTooltip(
              message: 'Add curve point',
              child: IconButton.ghost(
                onPressed: _addPoint,
                icon: const Icon(Icons.add),
              ),
            ),
            AppTooltip(
              message: 'Remove selected point',
              child: IconButton.ghost(
                onPressed: _activeIndex == null || _points.length <= 2
                    ? null
                    : () => _commit(_removeCurvePoint(_points, _activeIndex!)),
                icon: const Icon(Icons.remove),
              ),
            ),
            AppTooltip(
              message: 'Reset curve',
              child: IconButton.ghost(
                onPressed: () => _commit(const <CurvePoint>[]),
                icon: const Icon(Icons.refresh),
              ),
            ),
          ],
        ),
        SizedBox(
          height: _curveHeight,
          width: double.infinity,
          child: LayoutBuilder(
            builder: (context, constraints) {
              return GestureDetector(
                key: widget.fieldKey ?? Key('curve-${widget.fieldId}'),
                behavior: HitTestBehavior.opaque,
                onTapDown: (details) => _selectOrAddPoint(
                  details.localPosition,
                  constraints.biggest,
                ),
                onPanStart: (details) {
                  _activeIndex = _nearestPointIndex(
                    details.localPosition,
                    constraints.biggest,
                  );
                },
                onPanUpdate: (details) =>
                    _dragPoint(details.localPosition, constraints.biggest),
                onPanEnd: (_) => _commit(_points),
                onPanCancel: () => _commit(_points),
                child: CustomPaint(
                  painter: _CurvePainter(
                    points: _points,
                    activeIndex: _activeIndex,
                    bounds: widget.bounds,
                    colors: colors,
                  ),
                  child: const SizedBox.expand(),
                ),
              );
            },
          ),
        ),
        _buildPointModeRow(colors),
      ],
    );
  }

  Widget _buildPointModeRow(ColorScheme colors) {
    final index = _activeIndex;
    final points = _points;
    if (index == null || index < 0 || index >= points.length) {
      return const SizedBox.shrink();
    }

    final point = points[index];
    final hasOutgoingSegment = index < points.length - 1;
    final textStyle = TextStyle(
      color: colors.mutedForeground,
      fontSize: 10,
      height: 1,
      fontWeight: FontWeight.w700,
    );

    return DecoratedBox(
      decoration: BoxDecoration(
        color: colors.editorControlSurfaceRaised,
        border: Border.all(color: colors.editorControlBorder),
        borderRadius: BorderRadius.circular(AppDims.radiusSm),
      ),
      child: Padding(
        padding: const EdgeInsets.symmetric(horizontal: 6, vertical: 5),
        child: Row(
          children: [
            SizedBox(
              width: 36,
              child: Text(
                'P${index + 1}',
                style: textStyle.copyWith(color: colors.foreground),
              ),
            ),
            Expanded(
              child: Text(
                'X ${point.x.toStringAsFixed(2)}  Y ${point.y.toStringAsFixed(2)}',
                overflow: TextOverflow.ellipsis,
                softWrap: false,
                style: textStyle,
              ),
            ),
            Text(hasOutgoingSegment ? 'Segment' : 'End', style: textStyle),
            const SizedBox(width: 6),
            SizedBox(
              width: 126,
              height: 28,
              child: Select<CurveInterpolation>(
                value: point.interpolation,
                itemBuilder: (context, item) => Text(_interpolationName(item)),
                onChanged: hasOutgoingSegment
                    ? (next) {
                        if (next != null) {
                          _changePointInterpolation(index, next);
                        }
                      }
                    : null,
                popup: SelectPopup(
                  items: SelectItemList(
                    children: [
                      for (final item in CurveInterpolation.values)
                        SelectItemButton(
                          value: item,
                          child: Text(_interpolationName(item)),
                        ),
                    ],
                  ),
                ).call,
              ),
            ),
          ],
        ),
      ),
    );
  }

  String _interpolationName(CurveInterpolation interpolation) {
    switch (interpolation) {
      case CurveInterpolation.off:
        return 'Off';
      case CurveInterpolation.linear:
        return 'Linear';
      case CurveInterpolation.smooth:
        return 'Smooth';
      case CurveInterpolation.easeIn:
        return 'Ease In';
      case CurveInterpolation.easeOut:
        return 'Ease Out';
      case CurveInterpolation.easeInOut:
        return 'Ease In/Out';
    }
  }

  void _addPoint() {
    final point = CurvePoint(
      x: 0.5,
      y: 0.5,
      interpolation: widget.interpolation,
    );
    final next = _withCurvePoint(_points, _points.length, point);
    _activeIndex = next.indexWhere((it) => it.x == point.x && it.y == point.y);
    _commit(next);
  }

  void _selectOrAddPoint(Offset local, Size size) {
    final nearest = _nearestPointIndex(local, size);
    if (nearest != null) {
      setState(() => _activeIndex = nearest);
      return;
    }
    final point = _pointFromOffset(
      local,
      size,
      interpolation: widget.interpolation,
    );
    final next = _withCurvePoint(_points, _points.length, point);
    setState(() {
      _draft = next;
      _activeIndex = _indexOfClosest(next, point);
    });
    widget.onChanged(next);
    _commit(next);
  }

  void _dragPoint(Offset local, Size size) {
    final index = _activeIndex;
    if (index == null) {
      return;
    }
    final point = _pointFromOffset(
      local,
      size,
      interpolation: _points[index].interpolation,
    );
    final next = _withCurvePoint(_points, index, point);
    final nextActive = _indexOfClosest(next, point);
    setState(() {
      _draft = next;
      _activeIndex = nextActive;
    });
    widget.onChanged(next);
  }

  void _commit(List<CurvePoint> points) {
    final next = _normalizeCurvePoints(
      points,
      fallbackInterpolation: widget.interpolation,
    );
    setState(() => _draft = next);
    widget.onChangeCommitted(points.isEmpty ? const <CurvePoint>[] : next);
  }

  CurvePoint _pointFromOffset(
    Offset offset,
    Size size, {
    required CurveInterpolation interpolation,
  }) {
    final plot = _curvePlotRect(size);
    return CurvePoint(
      x: ((offset.dx - plot.left) / plot.width).clamp(0.0, 1.0).toDouble(),
      y: (1.0 - (offset.dy - plot.top) / plot.height)
          .clamp(0.0, 1.0)
          .toDouble(),
      interpolation: interpolation,
    );
  }

  void _applyInterpolationToAll(CurveInterpolation interpolation) {
    final next = _normalizeCurvePoints([
      for (final point in _points) point.copyWith(interpolation: interpolation),
    ], fallbackInterpolation: interpolation);
    setState(() => _draft = next);
    final combinedCommit = widget.onInterpolationAndCurveCommitted;
    if (combinedCommit != null) {
      combinedCommit(interpolation, next);
      return;
    }
    widget.onInterpolationChanged(interpolation);
  }

  void _changePointInterpolation(int index, CurveInterpolation interpolation) {
    final next = _points.toList();
    next[index] = next[index].copyWith(interpolation: interpolation);
    _commit(next);
  }

  int? _nearestPointIndex(Offset offset, Size size) {
    final points = _points;
    final plot = _curvePlotRect(size);
    var nearestDistance = double.infinity;
    int? nearest;
    for (var i = 0; i < points.length; i++) {
      final pointOffset = Offset(
        plot.left + points[i].x * plot.width,
        plot.top + (1.0 - points[i].y) * plot.height,
      );
      final distance = (pointOffset - offset).distance;
      if (distance < nearestDistance) {
        nearestDistance = distance;
        nearest = i;
      }
    }
    return nearestDistance <= _pointHitRadius ? nearest : null;
  }

  int _indexOfClosest(List<CurvePoint> points, CurvePoint point) {
    var best = 0;
    var bestDistance = double.infinity;
    for (var i = 0; i < points.length; i++) {
      final dx = points[i].x - point.x;
      final dy = points[i].y - point.y;
      final distance = dx * dx + dy * dy;
      if (distance < bestDistance) {
        best = i;
        bestDistance = distance;
      }
    }
    return best;
  }

  bool _samePoints(List<CurvePoint> a, List<CurvePoint> b) {
    if (a.length != b.length) {
      return false;
    }
    for (var i = 0; i < a.length; i++) {
      if ((a[i].x - b[i].x).abs() > 0.000001 ||
          (a[i].y - b[i].y).abs() > 0.000001 ||
          a[i].interpolation != b[i].interpolation) {
        return false;
      }
    }
    return true;
  }
}

Rect _curvePlotRect(Size size) {
  final inset = math.min(_plotInset, math.min(size.width, size.height) / 2);
  final left = inset;
  final top = math.max(inset, _boundsTopGutter);
  final right = size.width - inset;
  final bottom = size.height - math.max(inset, _boundsBottomGutter);
  if (right <= left || bottom <= top) {
    return (Offset.zero & size).deflate(inset);
  }
  return Rect.fromLTRB(left, top, right, bottom);
}

List<CurvePoint> _normalizeCurvePoints(
  List<CurvePoint> points, {
  CurveInterpolation fallbackInterpolation = CurveInterpolation.smooth,
}) {
  final source = points.isEmpty
      ? [
          CurvePoint(x: 0.0, y: 0.0, interpolation: fallbackInterpolation),
          CurvePoint(x: 1.0, y: 1.0, interpolation: fallbackInterpolation),
        ]
      : points;
  final normalized = [
    for (final point in source)
      CurvePoint(
        x: point.x.clamp(0.0, 1.0).toDouble(),
        y: point.y.clamp(0.0, 1.0).toDouble(),
        interpolation: point.interpolation,
      ),
  ]..sort((a, b) => a.x.compareTo(b.x));
  if (normalized.length == 1) {
    final point = normalized.single;
    return [
      CurvePoint(x: 0.0, y: 0.0, interpolation: fallbackInterpolation),
      point,
      CurvePoint(x: 1.0, y: 1.0, interpolation: fallbackInterpolation),
    ]..sort((a, b) => a.x.compareTo(b.x));
  }
  return List.unmodifiable(normalized);
}

List<CurvePoint> _withCurvePoint(
  List<CurvePoint> points,
  int index,
  CurvePoint point,
) {
  final next = _normalizeCurvePoints(
    points,
    fallbackInterpolation: point.interpolation,
  ).toList();
  if (index >= 0 && index < next.length) {
    next[index] = point;
  } else {
    next.add(point);
  }
  return _normalizeCurvePoints(
    next,
    fallbackInterpolation: point.interpolation,
  );
}

List<CurvePoint> _removeCurvePoint(List<CurvePoint> points, int index) {
  final next = _normalizeCurvePoints(points).toList();
  if (next.length <= 2 || index < 0 || index >= next.length) {
    return next;
  }
  next.removeAt(index);
  return _normalizeCurvePoints(next);
}

class _CurvePainter extends CustomPainter {
  const _CurvePainter({
    required this.points,
    required this.activeIndex,
    required this.bounds,
    required this.colors,
  });

  final List<CurvePoint> points;
  final int? activeIndex;
  final CurveFieldBounds bounds;
  final ColorScheme colors;

  @override
  void paint(Canvas canvas, Size size) {
    final rect = Offset.zero & size;
    final plot = _curvePlotRect(size);
    final bg = Paint()
      ..color = colors.editorControlSurface
      ..style = PaintingStyle.fill;
    final border = Paint()
      ..color = colors.editorControlBorder
      ..style = PaintingStyle.stroke
      ..strokeWidth = 1;
    final grid = Paint()
      ..color = colors.editorControlBorder.scaleAlpha(0.55)
      ..style = PaintingStyle.stroke
      ..strokeWidth = 1;
    final curve = Paint()
      ..color = colors.primary
      ..style = PaintingStyle.stroke
      ..strokeCap = StrokeCap.round
      ..strokeWidth = 2;
    final shade = Paint()
      ..color = colors.primary.scaleAlpha(0.13)
      ..style = PaintingStyle.fill;
    final pointFill = Paint()
      ..color = colors.panel
      ..style = PaintingStyle.fill;
    final activePointFill = Paint()
      ..color = const Color(0xFFFFFFFF)
      ..style = PaintingStyle.fill;
    final pointStroke = Paint()
      ..color = colors.primary
      ..style = PaintingStyle.stroke
      ..strokeWidth = _pointStrokeWidth;

    canvas.drawRRect(
      RRect.fromRectAndRadius(rect, const Radius.circular(AppDims.radiusSm)),
      bg,
    );
    for (var i = 1; i < 4; i++) {
      final x = plot.left + plot.width * i / 4;
      final y = plot.top + plot.height * i / 4;
      canvas.drawLine(Offset(x, plot.top), Offset(x, plot.bottom), grid);
      canvas.drawLine(Offset(plot.left, y), Offset(plot.right, y), grid);
    }

    final offsets = [for (final point in points) _pointOffset(point, plot)];
    final curvePath = _curvePath(points, plot);
    canvas.drawPath(_curveShadePath(curvePath, offsets, plot), shade);
    canvas.drawPath(curvePath, curve);

    for (var i = 0; i < offsets.length; i++) {
      final isActive = i == activeIndex;
      final radius = isActive ? _activePointRadius : _pointRadius;
      canvas.drawCircle(
        offsets[i],
        radius,
        isActive ? activePointFill : pointFill,
      );
      canvas.drawCircle(offsets[i], radius, pointStroke);
    }
    canvas.drawRRect(
      RRect.fromRectAndRadius(
        rect.deflate(0.5),
        const Radius.circular(AppDims.radiusSm),
      ),
      border,
    );
    _paintBounds(canvas, size, plot);
  }

  @override
  bool shouldRepaint(covariant _CurvePainter oldDelegate) {
    return oldDelegate.points != points ||
        oldDelegate.activeIndex != activeIndex ||
        oldDelegate.bounds != bounds ||
        oldDelegate.colors != colors;
  }

  void _paintBounds(Canvas canvas, Size size, Rect plot) {
    final style = TextStyle(
      color: colors.mutedForeground.scaleAlpha(0.82),
      fontSize: _boundsLabelFontSize,
      height: 1,
      fontWeight: FontWeight.w700,
    );
    _paintLabel(
      canvas,
      bounds.format(bounds.yMax),
      Offset(plot.left, _boundsLabelPadding),
      style,
    );
    _paintLabel(
      canvas,
      bounds.format(bounds.xMin),
      Offset(
        plot.left,
        size.height - _boundsLabelPadding - _boundsLabelFontSize,
      ),
      style,
    );
    final maxLabel = bounds.format(bounds.xMax);
    final maxPainter = _labelPainter(maxLabel, style)..layout();
    maxPainter.paint(
      canvas,
      Offset(
        plot.right - maxPainter.width,
        size.height - _boundsLabelPadding - _boundsLabelFontSize,
      ),
    );
  }

  void _paintLabel(Canvas canvas, String text, Offset offset, TextStyle style) {
    final painter = _labelPainter(text, style)..layout();
    painter.paint(canvas, offset);
  }

  TextPainter _labelPainter(String text, TextStyle style) {
    return TextPainter(
      text: TextSpan(text: text, style: style),
      textDirection: TextDirection.ltr,
    );
  }
}

Path _curveShadePath(Path curvePath, List<Offset> offsets, Rect plot) {
  final path = Path.from(curvePath);
  if (offsets.isEmpty) {
    return path;
  }
  path
    ..lineTo(offsets.last.dx, plot.bottom)
    ..lineTo(offsets.first.dx, plot.bottom)
    ..close();
  return path;
}

Path _curvePath(List<CurvePoint> points, Rect plot) {
  final path = Path();
  if (points.isEmpty) {
    return path;
  }

  final first = _pointOffset(points.first, plot);
  path.moveTo(first.dx, first.dy);
  if (points.length == 1) {
    return path;
  }

  final hasSmoothSegment = points
      .take(points.length - 1)
      .any((point) => point.interpolation == CurveInterpolation.smooth);
  final slopes = hasSmoothSegment ? _monotonicSlopes(points) : const <double>[];

  for (var i = 0; i < points.length - 1; i++) {
    final start = points[i];
    final end = points[i + 1];
    final segmentInterpolation = start.interpolation;
    final startOffset = _pointOffset(start, plot);
    final endOffset = _pointOffset(end, plot);
    if (segmentInterpolation == CurveInterpolation.off) {
      path.lineTo(endOffset.dx, startOffset.dy);
      path.lineTo(endOffset.dx, endOffset.dy);
      continue;
    }

    const steps = 18;
    for (var step = 1; step <= steps; step++) {
      final t = step / steps;
      final x = start.x + (end.x - start.x) * t;
      final y = segmentInterpolation == CurveInterpolation.smooth
          ? _hermite(
              t,
              start.y,
              end.y,
              slopes[i] * (end.x - start.x),
              slopes[i + 1] * (end.x - start.x),
            )
          : start.y + (end.y - start.y) * _shapeCurveT(segmentInterpolation, t);
      final offset = _pointOffset(CurvePoint(x: x, y: y), plot);
      path.lineTo(offset.dx, offset.dy);
    }
  }

  return path;
}

Offset _pointOffset(CurvePoint point, Rect plot) {
  return Offset(
    plot.left + point.x * plot.width,
    plot.top + (1.0 - point.y) * plot.height,
  );
}

List<double> _monotonicSlopes(List<CurvePoint> points) {
  final slopes = List<double>.filled(points.length, 0.0);
  if (points.length < 2) {
    return slopes;
  }

  final deltas = List<double>.filled(points.length - 1, 0.0);
  final widths = List<double>.filled(points.length - 1, 0.0);
  for (var i = 0; i < points.length - 1; i++) {
    widths[i] = points[i + 1].x - points[i].x;
    deltas[i] = widths[i] > 0.0001
        ? (points[i + 1].y - points[i].y) / widths[i]
        : 0.0;
  }

  slopes.first = deltas.first;
  for (var i = 1; i < points.length - 1; i++) {
    if (deltas[i - 1] * deltas[i] <= 0.0) {
      slopes[i] = 0.0;
    } else {
      slopes[i] =
          (widths[i - 1] + widths[i]) /
          (widths[i - 1] / deltas[i - 1] + widths[i] / deltas[i]);
    }
  }
  slopes[points.length - 1] = deltas.last;

  for (var i = 0; i < points.length - 1; i++) {
    if (deltas[i].abs() < 0.00001) {
      slopes[i] = 0.0;
      slopes[i + 1] = 0.0;
    } else {
      final alpha = slopes[i] / deltas[i];
      final beta = slopes[i + 1] / deltas[i];
      final radiusSquared = alpha * alpha + beta * beta;
      if (radiusSquared > 9.0) {
        final tau = 3.0 / math.sqrt(radiusSquared);
        slopes[i] = tau * alpha * deltas[i];
        slopes[i + 1] = tau * beta * deltas[i];
      }
    }
  }

  return slopes;
}

double _hermite(double t, double p0, double p1, double m0, double m1) {
  final t2 = t * t;
  final t3 = t2 * t;

  final h00 = 2.0 * t3 - 3.0 * t2 + 1.0;
  final h10 = t3 - 2.0 * t2 + t;
  final h01 = -2.0 * t3 + 3.0 * t2;
  final h11 = t3 - t2;

  return h00 * p0 + h10 * m0 + h01 * p1 + h11 * m1;
}

double _shapeCurveT(CurveInterpolation interpolation, double t) {
  switch (interpolation) {
    case CurveInterpolation.off:
    case CurveInterpolation.linear:
      return t;
    case CurveInterpolation.smooth:
    case CurveInterpolation.easeInOut:
      return t * t * (3.0 - 2.0 * t);
    case CurveInterpolation.easeIn:
      return t * t;
    case CurveInterpolation.easeOut:
      final inverse = 1.0 - t;
      return 1.0 - inverse * inverse;
  }
}
