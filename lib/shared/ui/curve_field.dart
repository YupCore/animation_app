import 'dart:math' as math;

import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/app_tooltip.dart';
import 'package:animation_app/shared/ui/drag_input_field.dart';
import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart' as widgets;
import 'package:shadcn_flutter/shadcn_flutter.dart';

const double _curveHeight = 112;
const double _pointEditorHeight = 38;
const double _pointHitRadius = 12;
const double _segmentHitRadius = 8;
const double _pointRadius = 4;
const double _activePointRadius = 5.5;
const double _pointStrokeWidth = 2;
const double _plotInset = _activePointRadius + _pointStrokeWidth + 1;
const double _boundsTopGutter = 14;
const double _boundsBottomGutter = 16;
const double _boundsLabelPadding = 6;
const double _boundsLabelFontSize = 10;
const double _badgeLabelFontSize = 9;
const double _coordinateInputWidth = 64;
const int _curveSegmentSteps = 18;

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

  double displayX(double normalized) => xMin + normalized * (xMax - xMin);

  double displayY(double normalized) => normalized * yMax;

  double normalizeX(double value) {
    final range = xMax - xMin;
    if (range.abs() <= 0.000001) {
      return 0.0;
    }
    return ((value - xMin) / range).clamp(0.0, 1.0).toDouble();
  }

  double normalizeY(double value) {
    if (yMax.abs() <= 0.000001) {
      return 0.0;
    }
    return (value / yMax).clamp(0.0, 1.0).toDouble();
  }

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
  final ValueChanged<List<CurvePoint>> onChangeCommitted;
  final CurveFieldBounds bounds;
  final Key? fieldKey;

  @override
  State<CurveField> createState() => _CurveFieldState();
}

class _CurveFieldState extends State<CurveField> {
  late final widgets.FocusNode _focusNode;
  List<CurvePoint>? _draft;
  int? _activeIndex;
  Set<int> _selectedIndices = const {};
  Offset? _dragStartLocal;
  List<CurvePoint>? _dragStartPoints;
  Set<int> _dragIndices = const {};
  Offset? _boxStart;
  Offset? _boxCurrent;
  int? _hoverIndex;
  int? _hoverSegmentIndex;

  List<CurvePoint> get _points =>
      _draft ??
      _normalizeCurvePoints(
        widget.value,
        fallbackInterpolation: widget.interpolation,
      );

  @override
  void initState() {
    super.initState();
    _focusNode = widgets.FocusNode(debugLabel: 'CurveField ${widget.fieldId}');
  }

  @override
  void dispose() {
    _focusNode.dispose();
    super.dispose();
  }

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
    _sanitizeSelection();
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return widgets.Focus(
      focusNode: _focusNode,
      onKeyEvent: _handleKeyEvent,
      child: Column(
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
                  itemBuilder: (context, item) =>
                      Text(_interpolationName(item)),
                  onChanged: (next) {
                    if (next != null) {
                      _requestFocus();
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
                  onPressed: () {
                    _requestFocus();
                    _addPoint();
                  },
                  icon: const Icon(Icons.add),
                ),
              ),
              AppTooltip(
                message: 'Remove selected point',
                child: IconButton.ghost(
                  onPressed: !_hasRemovableSelection
                      ? null
                      : () {
                          _requestFocus();
                          _removeSelectedPoints(_selectedIndices);
                        },
                  icon: const Icon(Icons.remove),
                ),
              ),
              AppTooltip(
                message: 'Reset curve',
                child: IconButton.ghost(
                  onPressed: () {
                    _requestFocus();
                    _commit(const <CurvePoint>[]);
                  },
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
                return MouseRegion(
                  cursor: _hoverIndex == null
                      ? SystemMouseCursors.precise
                      : SystemMouseCursors.click,
                  onHover: (event) =>
                      _updateHover(event.localPosition, constraints.biggest),
                  onExit: (_) => _clearHover(),
                  child: GestureDetector(
                    key: widget.fieldKey ?? Key('curve-${widget.fieldId}'),
                    behavior: HitTestBehavior.opaque,
                    onTapUp: (details) => _selectOrAddPoint(
                      details.localPosition,
                      constraints.biggest,
                    ),
                    onDoubleTapDown: (details) => _removePointAtPosition(
                      details.localPosition,
                      constraints.biggest,
                    ),
                    onPanStart: (details) {
                      _startDragOrBoxSelection(
                        details.localPosition,
                        constraints.biggest,
                      );
                    },
                    onPanUpdate: (details) => _updateDragOrBoxSelection(
                      details.localPosition,
                      constraints.biggest,
                    ),
                    onPanEnd: (_) => _finishDragOrBoxSelection(),
                    onPanCancel: _finishDragOrBoxSelection,
                    child: CustomPaint(
                      painter: _CurvePainter(
                        points: _points,
                        activeIndex: _activeIndex,
                        hoverIndex: _hoverIndex,
                        hoverSegmentIndex: _hoverSegmentIndex,
                        selectedIndices: _selectedIndices,
                        selectionBox: _selectionBox,
                        bounds: widget.bounds,
                        colors: colors,
                      ),
                      child: const SizedBox.expand(),
                    ),
                  ),
                );
              },
            ),
          ),
          _buildPointModeRow(colors),
        ],
      ),
    );
  }

  KeyEventResult _handleKeyEvent(widgets.FocusNode node, KeyEvent event) {
    if (event is! KeyDownEvent && event is! KeyRepeatEvent) {
      return KeyEventResult.ignored;
    }
    if (event.logicalKey != LogicalKeyboardKey.delete) {
      return KeyEventResult.ignored;
    }
    if (_primaryFocusIsTextInput()) {
      return KeyEventResult.ignored;
    }
    if (HardwareKeyboard.instance.isControlPressed ||
        HardwareKeyboard.instance.isAltPressed ||
        HardwareKeyboard.instance.isShiftPressed ||
        HardwareKeyboard.instance.isMetaPressed) {
      return KeyEventResult.ignored;
    }
    if (_hasRemovableSelection) {
      _removeSelectedPoints(_selectedIndices);
    }
    return KeyEventResult.handled;
  }

  bool get _hasRemovableSelection {
    return _points.length > 2 &&
        _selectedIndices.any(
          (index) => index > 0 && index < _points.length - 1,
        );
  }

  bool _primaryFocusIsTextInput() {
    final context = widgets.FocusManager.instance.primaryFocus?.context;
    if (context == null) {
      return false;
    }
    if (_contextIsEditableText(context)) {
      return true;
    }

    var foundEditableAncestor = false;
    context.visitAncestorElements((element) {
      if (_contextIsEditableText(element)) {
        foundEditableAncestor = true;
        return false;
      }
      return true;
    });
    return foundEditableAncestor;
  }

  void _requestFocus() {
    if (!_focusNode.hasFocus) {
      _focusNode.requestFocus();
    }
  }

  Rect? get _selectionBox {
    final start = _boxStart;
    final current = _boxCurrent;
    if (start == null || current == null) {
      return null;
    }
    return Rect.fromPoints(start, current);
  }

  Widget _buildPointModeRow(ColorScheme colors) {
    final index = _activeIndex;
    final points = _points;
    final textStyle = TextStyle(
      color: colors.mutedForeground,
      fontSize: 10,
      height: 1,
      fontWeight: FontWeight.w700,
    );

    if (index == null || index < 0 || index >= points.length) {
      return SizedBox(
        height: _pointEditorHeight,
        child: DecoratedBox(
          decoration: BoxDecoration(
            color: colors.editorControlSurfaceRaised.scaleAlpha(0.58),
            border: Border.all(color: colors.editorControlBorder),
            borderRadius: BorderRadius.circular(AppDims.radiusSm),
          ),
          child: Padding(
            padding: const EdgeInsets.symmetric(horizontal: 8),
            child: Align(
              alignment: Alignment.centerLeft,
              child: Text('No point selected', style: textStyle),
            ),
          ),
        ),
      );
    }

    final point = points[index];
    final hasOutgoingSegment = index < points.length - 1;

    return SizedBox(
      height: _pointEditorHeight,
      child: DecoratedBox(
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
                width: 42,
                child: Text(
                  _selectedIndices.length > 1
                      ? '${_selectedIndices.length} pts'
                      : 'P${index + 1}',
                  style: textStyle.copyWith(color: colors.foreground),
                  overflow: TextOverflow.ellipsis,
                  softWrap: false,
                ),
              ),
              AppTooltip(
                message: _isLockedEndpoint(index)
                    ? 'Endpoint X is locked'
                    : 'Drag or type point X',
                child: _CurveCoordinateField(
                  label: 'X',
                  value: point.x,
                  displayValue: widget.bounds.displayX(point.x),
                  displayMin: widget.bounds.xMin,
                  displayMax: widget.bounds.xMax,
                  displayStep: _coordinateStep(
                    widget.bounds.xMax - widget.bounds.xMin,
                  ),
                  decimals: widget.bounds.decimals,
                  enabled: !_isLockedEndpoint(index),
                  normalize: widget.bounds.normalizeX,
                  onChanged: (next) =>
                      _changePointCoordinate(index, x: next, commit: false),
                  onCommitted: (next) =>
                      _changePointCoordinate(index, x: next, commit: true),
                ),
              ),
              const SizedBox(width: 4),
              AppTooltip(
                message: 'Drag or type point Y',
                child: _CurveCoordinateField(
                  label: 'Y',
                  value: point.y,
                  displayValue: widget.bounds.displayY(point.y),
                  displayMin: 0.0,
                  displayMax: widget.bounds.yMax,
                  displayStep: _coordinateStep(widget.bounds.yMax),
                  decimals: widget.bounds.decimals,
                  enabled: true,
                  normalize: widget.bounds.normalizeY,
                  onChanged: (next) =>
                      _changePointCoordinate(index, y: next, commit: false),
                  onCommitted: (next) =>
                      _changePointCoordinate(index, y: next, commit: true),
                ),
              ),
              const Spacer(),
              Text(hasOutgoingSegment ? 'Segment' : 'End', style: textStyle),
              const SizedBox(width: 6),
              SizedBox(
                width: 126,
                height: 28,
                child: Select<CurveInterpolation>(
                  value: point.interpolation,
                  itemBuilder: (context, item) =>
                      Text(_interpolationName(item)),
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
      ),
    );
  }

  void _updateHover(Offset local, Size size) {
    final nextPoint = _nearestPointIndex(local, size);
    final nextSegment = nextPoint == null
        ? _nearestSegmentIndex(local, size)
        : _segmentForPoint(nextPoint);
    if (nextPoint == _hoverIndex && nextSegment == _hoverSegmentIndex) {
      return;
    }
    setState(() {
      _hoverIndex = nextPoint;
      _hoverSegmentIndex = nextSegment;
    });
  }

  void _clearHover() {
    if (_hoverIndex == null && _hoverSegmentIndex == null) {
      return;
    }
    setState(() {
      _hoverIndex = null;
      _hoverSegmentIndex = null;
    });
  }

  int? _segmentForPoint(int index) {
    if (index < _points.length - 1) {
      return index;
    }
    if (index > 0) {
      return index - 1;
    }
    return null;
  }

  int? _selectedSegmentIndex() {
    final index = _activeIndex;
    if (index == null) {
      return null;
    }
    return _segmentForPoint(index);
  }

  int? _nearestSegmentIndex(Offset offset, Size size) {
    return _nearestCurveSegmentIndex(
      points: _points,
      local: offset,
      size: size,
    );
  }

  int _bestInsertionSegment() {
    final points = _points;
    final selected = _selectedSegmentIndex();
    if (selected != null && selected >= 0 && selected < points.length - 1) {
      return selected;
    }
    var widestIndex = 0;
    var widest = -1.0;
    for (var i = 0; i < points.length - 1; i++) {
      final width = points[i + 1].x - points[i].x;
      if (width > widest) {
        widest = width;
        widestIndex = i;
      }
    }
    return widestIndex;
  }

  CurvePoint _midpointForSegment(int index) {
    final points = _points;
    return _pointOnCurveSegment(
      points,
      index,
      0.5,
      slopes: _curveSlopes(points),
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
    final point = _midpointForSegment(_bestInsertionSegment());
    final next = _withCurvePoint(_points, _points.length, point);
    _activeIndex = next.indexWhere((it) => it.x == point.x && it.y == point.y);
    _selectedIndices = {_activeIndex ?? 0};
    _commit(next);
  }

  void _selectOrAddPoint(Offset local, Size size) {
    _requestFocus();
    if (_boxStart != null || _dragStartLocal != null) {
      return;
    }
    final nearest = _nearestPointIndex(local, size);
    if (nearest != null) {
      setState(() => _selectPoint(nearest, toggle: _selectionModifierPressed));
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
      _selectedIndices = {_activeIndex!};
    });
    _commit(next);
  }

  void _removePointAtPosition(Offset local, Size size) {
    _requestFocus();
    final index = _nearestPointIndex(local, size);
    if (index == null || _isLockedEndpoint(index)) {
      return;
    }
    _removeSelectedPoints({index});
  }

  void _removeSelectedPoints(Set<int> indices) {
    setState(() {
      _selectedIndices = const {};
      _activeIndex = null;
    });
    _commit(_removeCurvePoints(_points, indices));
  }

  void _startDragOrBoxSelection(Offset local, Size size) {
    _requestFocus();
    final index = _nearestPointIndex(local, size);
    setState(() {
      if (index == null) {
        _boxStart = local;
        _boxCurrent = local;
        _dragStartLocal = null;
        _dragStartPoints = null;
        _dragIndices = const {};
        return;
      }

      if (!_selectedIndices.contains(index)) {
        _selectPoint(index, toggle: _selectionModifierPressed);
      } else {
        _activeIndex = index;
      }
      _dragStartLocal = local;
      _dragStartPoints = _points.toList(growable: false);
      _dragIndices = _selectedIndices.isEmpty ? {index} : _selectedIndices;
      _boxStart = null;
      _boxCurrent = null;
    });
  }

  void _updateDragOrBoxSelection(Offset local, Size size) {
    if (_boxStart != null) {
      _updateSelectionBox(local, size);
      return;
    }

    final start = _dragStartLocal;
    final startPoints = _dragStartPoints;
    if (start == null || startPoints == null || _dragIndices.isEmpty) {
      return;
    }
    final plot = _curvePlotRect(size);
    var deltaX = (local.dx - start.dx) / plot.width;
    var deltaY = -(local.dy - start.dy) / plot.height;
    if (_axisConstraintPressed) {
      if (deltaX.abs() >= deltaY.abs()) {
        deltaY = 0.0;
      } else {
        deltaX = 0.0;
      }
    }
    final next = startPoints.toList();
    for (final index in _dragIndices) {
      if (index < 0 || index >= next.length) {
        continue;
      }
      final point = startPoints[index];
      next[index] = point.copyWith(
        x: _isLockedEndpoint(index)
            ? point.x
            : (point.x + deltaX).clamp(0.0, 1.0).toDouble(),
        y: (point.y + deltaY).clamp(0.0, 1.0).toDouble(),
      );
    }
    final normalized = _normalizeCurvePoints(
      next,
      fallbackInterpolation: widget.interpolation,
    );
    setState(() {
      _draft = normalized;
      _selectedIndices = _remapSelectedIndices(normalized, next, _dragIndices);
      _activeIndex = _selectedIndices.contains(_activeIndex)
          ? _activeIndex
          : _selectedIndices.isEmpty
          ? null
          : _selectedIndices.first;
    });
  }

  void _finishDragOrBoxSelection() {
    final hadDrag = _dragStartLocal != null;
    setState(() {
      _dragStartLocal = null;
      _dragStartPoints = null;
      _dragIndices = const {};
      _boxStart = null;
      _boxCurrent = null;
    });
    if (hadDrag) {
      _commit(_points);
    }
  }

  void _updateSelectionBox(Offset local, Size size) {
    final start = _boxStart;
    if (start == null) {
      return;
    }
    final plot = _curvePlotRect(size);
    final box = Rect.fromPoints(start, local);
    final selected = <int>{};
    final points = _points;
    for (var i = 0; i < points.length; i++) {
      if (box.inflate(_pointRadius).contains(_pointOffset(points[i], plot))) {
        selected.add(i);
      }
    }
    setState(() {
      _boxCurrent = local;
      _selectedIndices = selected;
      _activeIndex = selected.isEmpty ? null : selected.last;
    });
  }

  void _changePointCoordinate(
    int index, {
    double? x,
    double? y,
    required bool commit,
  }) {
    final points = _points.toList();
    if (index < 0 || index >= points.length) {
      return;
    }
    final original = points[index];
    final point = original.copyWith(
      x: _isLockedEndpoint(index)
          ? original.x
          : (x ?? original.x).clamp(0.0, 1.0).toDouble(),
      y: (y ?? original.y).clamp(0.0, 1.0).toDouble(),
    );
    final next = _withCurvePoint(points, index, point);
    final nextActive = _indexOfClosest(next, point);
    setState(() {
      _draft = next;
      _activeIndex = nextActive;
      _selectedIndices = {nextActive};
    });
    if (commit) {
      _commit(next);
    }
  }

  void _commit(List<CurvePoint> points) {
    final next = _normalizeCurvePoints(
      points,
      fallbackInterpolation: widget.interpolation,
    );
    setState(() {
      _draft = next;
      _selectedIndices = {
        for (final index in _selectedIndices)
          if (index >= 0 && index < next.length) index,
      };
      if (_activeIndex != null &&
          (_activeIndex! < 0 || _activeIndex! >= next.length)) {
        _activeIndex = _selectedIndices.isEmpty ? null : _selectedIndices.first;
      }
    });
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

  bool get _selectionModifierPressed {
    final keys = HardwareKeyboard.instance.logicalKeysPressed;
    return keys.contains(LogicalKeyboardKey.controlLeft) ||
        keys.contains(LogicalKeyboardKey.controlRight) ||
        keys.contains(LogicalKeyboardKey.metaLeft) ||
        keys.contains(LogicalKeyboardKey.metaRight);
  }

  bool get _axisConstraintPressed {
    final keys = HardwareKeyboard.instance.logicalKeysPressed;
    return keys.contains(LogicalKeyboardKey.shiftLeft) ||
        keys.contains(LogicalKeyboardKey.shiftRight);
  }

  bool _isLockedEndpoint(int index) {
    final length = _points.length;
    return index == 0 || index == length - 1;
  }

  void _selectPoint(int index, {required bool toggle}) {
    _activeIndex = index;
    if (toggle) {
      final next = {..._selectedIndices};
      if (!next.add(index)) {
        next.remove(index);
      }
      _selectedIndices = next;
      if (_selectedIndices.isEmpty) {
        _activeIndex = null;
      }
      return;
    }
    _selectedIndices = {index};
  }

  Set<int> _remapSelectedIndices(
    List<CurvePoint> normalized,
    List<CurvePoint> movedPoints,
    Set<int> selected,
  ) {
    final result = <int>{};
    for (final originalIndex in selected) {
      if (originalIndex < 0 || originalIndex >= movedPoints.length) {
        continue;
      }
      result.add(_indexOfClosest(normalized, movedPoints[originalIndex]));
    }
    return result;
  }

  void _sanitizeSelection() {
    final length = _points.length;
    if (_activeIndex != null &&
        (_activeIndex! < 0 || _activeIndex! >= length)) {
      _activeIndex = null;
    }
    if (_selectedIndices.any((index) => index < 0 || index >= length)) {
      _selectedIndices = {
        for (final index in _selectedIndices)
          if (index >= 0 && index < length) index,
      };
    }
  }
}

bool _contextIsEditableText(widgets.BuildContext context) =>
    context.widget is widgets.EditableText;

double _coordinateStep(double range) => math.max(range.abs(), 1.0) * 0.002;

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

List<CurvePoint> _removeCurvePoints(List<CurvePoint> points, Set<int> indices) {
  final next = _normalizeCurvePoints(points).toList();
  if (next.length <= 2 || indices.isEmpty) {
    return next;
  }
  final removable =
      indices.where((index) => index > 0 && index < next.length - 1).toList()
        ..sort((a, b) => b.compareTo(a));
  for (final index in removable) {
    if (next.length <= 2) {
      break;
    }
    next.removeAt(index);
  }
  return _normalizeCurvePoints(next);
}

int? curveFieldNearestSegmentIndexForTesting({
  required List<CurvePoint> points,
  required Offset local,
  required Size size,
}) {
  return _nearestCurveSegmentIndex(points: points, local: local, size: size);
}

int? _nearestCurveSegmentIndex({
  required List<CurvePoint> points,
  required Offset local,
  required Size size,
}) {
  if (points.length < 2) {
    return null;
  }
  final plot = _curvePlotRect(size);
  final slopes = _curveSlopes(points);
  var nearestDistance = double.infinity;
  int? nearest;
  for (var i = 0; i < points.length - 1; i++) {
    final offsets = _segmentPolylineOffsets(points, i, plot, slopes: slopes);
    for (var j = 0; j < offsets.length - 1; j++) {
      final distance = _distanceToSegment(local, offsets[j], offsets[j + 1]);
      if (distance < nearestDistance) {
        nearestDistance = distance;
        nearest = i;
      }
    }
  }
  return nearestDistance <= _segmentHitRadius ? nearest : null;
}

List<double> _curveSlopes(List<CurvePoint> points) {
  final hasSmoothSegment = points
      .take(points.length - 1)
      .any((point) => point.interpolation == CurveInterpolation.smooth);
  return hasSmoothSegment ? _monotonicSlopes(points) : const <double>[];
}

CurvePoint _pointOnCurveSegment(
  List<CurvePoint> points,
  int index,
  double t, {
  List<double> slopes = const <double>[],
}) {
  final start = points[index];
  final end = points[index + 1];
  final interpolation = start.interpolation;
  final x = start.x + (end.x - start.x) * t;
  final y = interpolation == CurveInterpolation.smooth
      ? _hermite(
          t,
          start.y,
          end.y,
          slopes[index] * (end.x - start.x),
          slopes[index + 1] * (end.x - start.x),
        )
      : interpolation == CurveInterpolation.off
      ? start.y
      : start.y + (end.y - start.y) * _shapeCurveT(interpolation, t);
  return CurvePoint(x: x, y: y, interpolation: interpolation);
}

List<Offset> _segmentPolylineOffsets(
  List<CurvePoint> points,
  int index,
  Rect plot, {
  required List<double> slopes,
}) {
  final start = points[index];
  final end = points[index + 1];
  final startOffset = _pointOffset(start, plot);
  final endOffset = _pointOffset(end, plot);
  if (start.interpolation == CurveInterpolation.off) {
    return [startOffset, Offset(endOffset.dx, startOffset.dy), endOffset];
  }

  return [
    startOffset,
    for (var step = 1; step <= _curveSegmentSteps; step++)
      _pointOffset(
        _pointOnCurveSegment(
          points,
          index,
          step / _curveSegmentSteps,
          slopes: slopes,
        ),
        plot,
      ),
  ];
}

double _distanceToSegment(Offset point, Offset start, Offset end) {
  final segment = end - start;
  final lengthSquared = segment.dx * segment.dx + segment.dy * segment.dy;
  if (lengthSquared <= 0.0001) {
    return (point - start).distance;
  }
  final t =
      (((point.dx - start.dx) * segment.dx +
                  (point.dy - start.dy) * segment.dy) /
              lengthSquared)
          .clamp(0.0, 1.0);
  final projection = Offset(
    start.dx + segment.dx * t,
    start.dy + segment.dy * t,
  );
  return (point - projection).distance;
}

class _CurvePainter extends CustomPainter {
  const _CurvePainter({
    required this.points,
    required this.activeIndex,
    required this.hoverIndex,
    required this.hoverSegmentIndex,
    required this.selectedIndices,
    required this.selectionBox,
    required this.bounds,
    required this.colors,
  });

  final List<CurvePoint> points;
  final int? activeIndex;
  final int? hoverIndex;
  final int? hoverSegmentIndex;
  final Set<int> selectedIndices;
  final Rect? selectionBox;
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
    final hoverPointStroke = Paint()
      ..color = colors.foreground
      ..style = PaintingStyle.stroke
      ..strokeWidth = _pointStrokeWidth;
    final selectedPointStroke = Paint()
      ..color = colors.foreground
      ..style = PaintingStyle.stroke
      ..strokeWidth = _pointStrokeWidth;
    final selectionFill = Paint()
      ..color = colors.primary.scaleAlpha(0.10)
      ..style = PaintingStyle.fill;
    final selectionStroke = Paint()
      ..color = colors.primary.scaleAlpha(0.70)
      ..style = PaintingStyle.stroke
      ..strokeWidth = 1;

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
    _paintSegmentBadge(canvas, plot, _visibleSegmentBadgeIndex());

    final box = selectionBox;
    if (box != null && box.width.abs() > 2 && box.height.abs() > 2) {
      canvas.drawRect(box, selectionFill);
      canvas.drawRect(box, selectionStroke);
    }

    for (var i = 0; i < offsets.length; i++) {
      final isActive = i == activeIndex;
      final isHovered = i == hoverIndex;
      final isSelected = selectedIndices.contains(i);
      final radius = isActive || isHovered ? _activePointRadius : _pointRadius;
      canvas.drawCircle(
        offsets[i],
        radius,
        isActive || isSelected || isHovered ? activePointFill : pointFill,
      );
      canvas.drawCircle(
        offsets[i],
        radius,
        isHovered && !isActive
            ? hoverPointStroke
            : isSelected && !isActive
            ? selectedPointStroke
            : pointStroke,
      );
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
        oldDelegate.hoverIndex != hoverIndex ||
        oldDelegate.hoverSegmentIndex != hoverSegmentIndex ||
        oldDelegate.selectedIndices != selectedIndices ||
        oldDelegate.selectionBox != selectionBox ||
        oldDelegate.bounds != bounds ||
        oldDelegate.colors != colors;
  }

  int? _visibleSegmentBadgeIndex() {
    if (points.length < 2) {
      return null;
    }
    final hovered = hoverSegmentIndex;
    if (hovered != null && hovered >= 0 && hovered < points.length - 1) {
      return hovered;
    }
    final active = activeIndex;
    if (active == null) {
      return null;
    }
    if (active < points.length - 1) {
      return active;
    }
    if (active > 0) {
      return active - 1;
    }
    return null;
  }

  void _paintSegmentBadge(Canvas canvas, Rect plot, int? index) {
    if (index == null || index < 0 || index >= points.length - 1) {
      return;
    }
    final badgeFill = Paint()
      ..color = colors.editorControlSurfaceRaised.scaleAlpha(0.90)
      ..style = PaintingStyle.fill;
    final badgeStroke = Paint()
      ..color = colors.editorControlBorderStrong.scaleAlpha(0.75)
      ..style = PaintingStyle.stroke
      ..strokeWidth = 1;
    final style = TextStyle(
      color: colors.mutedForeground.scaleAlpha(0.92),
      fontSize: _badgeLabelFontSize,
      height: 1,
      fontWeight: FontWeight.w800,
    );
    final start = _pointOffset(points[index], plot);
    final end = _pointOffset(points[index + 1], plot);
    final label = _interpolationBadge(points[index].interpolation);
    final painter = _labelPainter(label, style)..layout();
    final center = Offset((start.dx + end.dx) / 2, (start.dy + end.dy) / 2);
    final rect = Rect.fromCenter(
      center: center,
      width: painter.width + 8,
      height: painter.height + 5,
    );
    final rrect = RRect.fromRectAndRadius(
      rect,
      const Radius.circular(AppDims.radiusSm),
    );
    canvas.drawRRect(rrect, badgeFill);
    canvas.drawRRect(rrect, badgeStroke);
    painter.paint(
      canvas,
      Offset(
        rect.left + (rect.width - painter.width) / 2,
        rect.top + (rect.height - painter.height) / 2,
      ),
    );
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

class _CurveCoordinateField extends StatefulWidget {
  const _CurveCoordinateField({
    required this.label,
    required this.value,
    required this.displayValue,
    required this.displayMin,
    required this.displayMax,
    required this.displayStep,
    required this.decimals,
    required this.enabled,
    required this.normalize,
    required this.onChanged,
    required this.onCommitted,
  });

  final String label;
  final double value;
  final double displayValue;
  final double displayMin;
  final double displayMax;
  final double displayStep;
  final int decimals;
  final bool enabled;
  final double Function(double value) normalize;
  final ValueChanged<double> onChanged;
  final ValueChanged<double> onCommitted;

  @override
  State<_CurveCoordinateField> createState() => _CurveCoordinateFieldState();
}

class _CurveCoordinateFieldState extends State<_CurveCoordinateField> {
  late final TextEditingController _controller;
  bool _focused = false;

  @override
  void initState() {
    super.initState();
    _controller = TextEditingController(text: _format(widget.displayValue));
  }

  @override
  void didUpdateWidget(covariant _CurveCoordinateField oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (!_focused && oldWidget.displayValue != widget.displayValue) {
      _syncText(widget.displayValue);
    }
  }

  @override
  void dispose() {
    _controller.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final style = TextStyle(
      color: widget.enabled ? colors.foreground : colors.mutedForeground,
      fontSize: 11,
      height: 1.1,
      fontWeight: FontWeight.w700,
    );
    return Row(
      mainAxisSize: MainAxisSize.min,
      children: [
        Text(
          widget.label,
          style: TextStyle(
            color: colors.mutedForeground,
            fontSize: 10,
            height: 1,
            fontWeight: FontWeight.w700,
          ),
        ),
        const SizedBox(width: 3),
        SizedBox(
          width: _coordinateInputWidth,
          height: 26,
          child: Focus(
            onFocusChange: (focused) {
              _focused = focused;
              if (!focused) {
                _commit();
              }
            },
            child: widget.enabled
                ? Listener(
                    onPointerUp: (_) => _commit(),
                    onPointerCancel: (_) => _syncText(widget.displayValue),
                    child: DragInputField(
                      controller: _controller,
                      min: math.min(widget.displayMin, widget.displayMax),
                      max: math.max(widget.displayMin, widget.displayMax),
                      step: widget.displayStep,
                      wholeNumbers: false,
                      decimalPlaces: widget.decimals,
                      keyboardType: const TextInputType.numberWithOptions(
                        decimal: true,
                        signed: true,
                      ),
                      inputFormatters: [
                        FilteringTextInputFormatter.allow(RegExp(r'[-0-9.]')),
                      ],
                      padding: const EdgeInsets.symmetric(
                        horizontal: 5,
                        vertical: 4,
                      ),
                      style: style,
                      textAlign: TextAlign.right,
                      onChanged: _handleTextChanged,
                      onSubmitted: (_) => _commit(),
                    ),
                  )
                : TextField(
                    controller: _controller,
                    enabled: false,
                    textAlign: TextAlign.right,
                    style: style,
                    padding: const EdgeInsets.symmetric(
                      horizontal: 5,
                      vertical: 4,
                    ),
                  ),
          ),
        ),
      ],
    );
  }

  void _handleTextChanged(String raw) {
    final parsed = _parse(raw);
    if (parsed != null) {
      widget.onChanged(widget.normalize(parsed));
    }
  }

  void _commit() {
    final parsed = _parse(_controller.text) ?? widget.displayValue;
    final displayMin = math.min(widget.displayMin, widget.displayMax);
    final displayMax = math.max(widget.displayMin, widget.displayMax);
    final display = parsed.clamp(displayMin, displayMax).toDouble();
    final next = widget.normalize(display);
    _syncText(display);
    widget.onCommitted(next);
  }

  double? _parse(String raw) {
    if (raw.trim().isEmpty || raw == '.') {
      return null;
    }
    return double.tryParse(raw);
  }

  void _syncText(double value) {
    final text = _format(value);
    if (_controller.text != text) {
      _controller.value = TextEditingValue(
        text: text,
        selection: TextSelection.collapsed(offset: text.length),
      );
    }
  }

  String _format(double value) => value.toStringAsFixed(widget.decimals);
}

String _interpolationBadge(CurveInterpolation interpolation) {
  switch (interpolation) {
    case CurveInterpolation.off:
      return 'OFF';
    case CurveInterpolation.linear:
      return 'LIN';
    case CurveInterpolation.smooth:
      return 'SM';
    case CurveInterpolation.easeIn:
      return 'IN';
    case CurveInterpolation.easeOut:
      return 'OUT';
    case CurveInterpolation.easeInOut:
      return 'IO';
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

  final slopes = _curveSlopes(points);

  for (var i = 0; i < points.length - 1; i++) {
    final offsets = _segmentPolylineOffsets(points, i, plot, slopes: slopes);
    for (final offset in offsets.skip(1)) {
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
