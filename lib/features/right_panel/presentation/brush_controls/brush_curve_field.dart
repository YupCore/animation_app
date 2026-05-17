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

class BrushCurveField extends StatefulWidget {
  const BrushCurveField({
    required this.fieldId,
    required this.value,
    required this.onChanged,
    required this.onChangeCommitted,
    super.key,
  });

  final String fieldId;
  final List<CurvePoint> value;
  final ValueChanged<List<CurvePoint>> onChanged;
  final ValueChanged<List<CurvePoint>> onChangeCommitted;

  @override
  State<BrushCurveField> createState() => _BrushCurveFieldState();
}

class _BrushCurveFieldState extends State<BrushCurveField> {
  List<CurvePoint>? _draft;
  int? _activeIndex;

  List<CurvePoint> get _points => _draft ?? _normalizeCurvePoints(widget.value);

  @override
  void didUpdateWidget(covariant BrushCurveField oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (_draft != null &&
        _samePoints(_draft!, _normalizeCurvePoints(widget.value))) {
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
                'Curve',
                style: TextStyle(
                  color: colors.mutedForeground,
                  fontSize: 11,
                  height: 1,
                  fontWeight: FontWeight.w700,
                ),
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
                key: Key('brush-${widget.fieldId}-curve'),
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
                    colors: colors,
                  ),
                  child: const SizedBox.expand(),
                ),
              );
            },
          ),
        ),
      ],
    );
  }

  void _addPoint() {
    const point = CurvePoint(x: 0.5, y: 0.5);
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
    final point = _pointFromOffset(local, size);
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
    final point = _pointFromOffset(local, size);
    final next = _withCurvePoint(_points, index, point);
    final nextActive = _indexOfClosest(next, point);
    setState(() {
      _draft = next;
      _activeIndex = nextActive;
    });
    widget.onChanged(next);
  }

  void _commit(List<CurvePoint> points) {
    final next = _normalizeCurvePoints(points);
    setState(() => _draft = next);
    widget.onChangeCommitted(points.isEmpty ? const <CurvePoint>[] : next);
  }

  CurvePoint _pointFromOffset(Offset offset, Size size) {
    final plot = _curvePlotRect(size);
    return CurvePoint(
      x: ((offset.dx - plot.left) / plot.width).clamp(0.0, 1.0).toDouble(),
      y: (1.0 - (offset.dy - plot.top) / plot.height)
          .clamp(0.0, 1.0)
          .toDouble(),
    );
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
          (a[i].y - b[i].y).abs() > 0.000001) {
        return false;
      }
    }
    return true;
  }
}

Rect _curvePlotRect(Size size) {
  final inset = math.min(_plotInset, math.min(size.width, size.height) / 2);
  return (Offset.zero & size).deflate(inset);
}

List<CurvePoint> _normalizeCurvePoints(List<CurvePoint> points) {
  final source = points.isEmpty
      ? const [CurvePoint(x: 0.0, y: 0.0), CurvePoint(x: 1.0, y: 1.0)]
      : points;
  final normalized = [
    for (final point in source)
      CurvePoint(
        x: point.x.clamp(0.0, 1.0).toDouble(),
        y: point.y.clamp(0.0, 1.0).toDouble(),
      ),
  ]..sort((a, b) => a.x.compareTo(b.x));
  if (normalized.length == 1) {
    final point = normalized.single;
    return [
      const CurvePoint(x: 0.0, y: 0.0),
      point,
      const CurvePoint(x: 1.0, y: 1.0),
    ]..sort((a, b) => a.x.compareTo(b.x));
  }
  return List.unmodifiable(normalized);
}

List<CurvePoint> _withCurvePoint(
  List<CurvePoint> points,
  int index,
  CurvePoint point,
) {
  final next = _normalizeCurvePoints(points).toList();
  if (index >= 0 && index < next.length) {
    next[index] = point;
  } else {
    next.add(point);
  }
  return _normalizeCurvePoints(next);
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
    required this.colors,
  });

  final List<CurvePoint> points;
  final int? activeIndex;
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

    final path = Path();
    final offsets = [
      for (final point in points)
        Offset(
          plot.left + point.x * plot.width,
          plot.top + (1.0 - point.y) * plot.height,
        ),
    ];
    for (var i = 0; i < offsets.length; i++) {
      if (i == 0) {
        path.moveTo(offsets[i].dx, offsets[i].dy);
      } else {
        path.lineTo(offsets[i].dx, offsets[i].dy);
      }
    }
    canvas.drawPath(path, curve);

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
  }

  @override
  bool shouldRepaint(covariant _CurvePainter oldDelegate) {
    return oldDelegate.points != points ||
        oldDelegate.activeIndex != activeIndex ||
        oldDelegate.colors != colors;
  }
}
