import 'dart:async';

import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart' as widgets;
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' hide IconButton;

class TimelineLayerRangeBlock extends ConsumerStatefulWidget {
  const TimelineLayerRangeBlock({
    required this.layer,
    required this.layerStart,
    required this.layerEnd,
    required this.durationFrames,
    required this.pixelsPerFrame,
    required this.active,
    required this.bodyInteractive,
    this.bodyMovable = false,
    this.maxStartFrame,
    this.minEndFrame,
    this.showBody = true,
    this.showHandles = true,
    this.labelColor,
    super.key,
  });

  final EngineLayerSnapshot layer;
  final int layerStart;
  final int layerEnd;
  final int durationFrames;
  final double pixelsPerFrame;
  final bool active;
  final bool bodyInteractive;
  final bool bodyMovable;
  final int? maxStartFrame;
  final int? minEndFrame;
  final bool showBody;
  final bool showHandles;
  final Color? labelColor;

  @override
  ConsumerState<TimelineLayerRangeBlock> createState() =>
      TimelineLayerRangeBlockState();
}

class TimelineLayerRangeBlockState
    extends ConsumerState<TimelineLayerRangeBlock> {
  bool _startHandleHovered = false;
  bool _endHandleHovered = false;
  _RangeHandleSide? _activeHandle;
  int? _draftStart;
  int? _draftEnd;
  int _dragStartFrame = 0;
  int _dragEndFrame = 0;
  double _dragDeltaX = 0;
  int _moveFrameDelta = 0;

  int get _visualStart => _draftStart ?? widget.layerStart;
  int get _visualEnd => _draftEnd ?? widget.layerEnd;
  int get _previewFrameOffset =>
      _activeHandle == null && widget.bodyMovable ? _moveFrameDelta : 0;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final width = ((_visualEnd - _visualStart) * widget.pixelsPerFrame)
        .clamp(3.0, double.infinity)
        .toDouble();
    final borderColor = widget.active
        ? colors.primary.withValues(alpha: 0.58)
        : colors.border.withValues(alpha: 0.68);
    final body = Stack(
      clipBehavior: Clip.none,
      children: [
        if (widget.showBody) Positioned.fill(child: _buildBody(borderColor)),
        if (widget.showHandles)
          _RangeResizeHandles(
            startHandleKey: ValueKey(
              'timeline-layer-range-start-${widget.layer.id}',
            ),
            endHandleKey: ValueKey(
              'timeline-layer-range-end-${widget.layer.id}',
            ),
            width: width,
            startVisible:
                _startHandleHovered || _activeHandle == _RangeHandleSide.start,
            endVisible:
                _endHandleHovered || _activeHandle == _RangeHandleSide.end,
            onStartHoverChanged: (hovered) =>
                setState(() => _startHandleHovered = hovered),
            onEndHoverChanged: (hovered) =>
                setState(() => _endHandleHovered = hovered),
            onStartDragStart: () => _beginRangeDrag(_RangeHandleSide.start),
            onStartDragUpdate: _updateStartDrag,
            onEndDragStart: () => _beginRangeDrag(_RangeHandleSide.end),
            onEndDragUpdate: _updateEndDrag,
            onDragEnd: _commitRangeDrag,
          ),
        if (_draftStart != null || _draftEnd != null)
          Positioned(
            left: 6,
            top: -24,
            child: _RangeDragReadout(
              startFrame: _visualStart,
              endFrameExclusive: _visualEnd,
            ),
          ),
      ],
    );

    return Positioned(
      left:
          AppDims.timelineFrameStartGutter +
          (_visualStart + _previewFrameOffset) * widget.pixelsPerFrame,
      top: 1,
      width: width,
      height: AppDims.timelineTrackRowHeight - 2,
      child: body,
    );
  }

  void _beginRangeDrag(_RangeHandleSide handle) {
    _dragStartFrame = widget.layerStart;
    _dragEndFrame = widget.layerEnd;
    _dragDeltaX = 0;
    _moveFrameDelta = 0;
    setState(() {
      _activeHandle = handle;
      _draftStart = widget.layerStart;
      _draftEnd = widget.layerEnd;
    });
  }

  void _updateStartDrag(double dx) {
    _dragDeltaX += dx;
    final deltaFrames = (_dragDeltaX / widget.pixelsPerFrame).round();
    final maxStartFrame = widget.maxStartFrame ?? _dragEndFrame - 1;
    final nextStart = (_dragStartFrame + deltaFrames)
        .clamp(0, maxStartFrame.clamp(0, _dragEndFrame - 1))
        .toInt();
    if (nextStart == _draftStart) {
      return;
    }
    setState(() => _draftStart = nextStart);
  }

  void _updateEndDrag(double dx) {
    _dragDeltaX += dx;
    final deltaFrames = (_dragDeltaX / widget.pixelsPerFrame).round();
    final minEndFrame = widget.minEndFrame ?? _dragStartFrame + 1;
    final nextEnd = (_dragEndFrame + deltaFrames)
        .clamp(
          minEndFrame.clamp(_dragStartFrame + 1, widget.durationFrames),
          widget.durationFrames,
        )
        .toInt();
    if (nextEnd == _draftEnd) {
      return;
    }
    setState(() => _draftEnd = nextEnd);
  }

  void _commitRangeDrag() {
    final start = _visualStart;
    final end = _visualEnd;
    setState(() {
      _activeHandle = null;
      _draftStart = null;
      _draftEnd = null;
      _moveFrameDelta = 0;
    });
    if (start == widget.layerStart && end == widget.layerEnd) {
      return;
    }
    unawaited(
      ref
          .read(timelinePanelControllerProvider.notifier)
          .setLayerFrameRange(
            widget.layer,
            startFrame: start,
            endFrameExclusive: end,
          ),
    );
  }

  void _setFrameFromLocalX(double localX) {
    final frame =
        (_visualStart +
                _previewFrameOffset +
                (localX / widget.pixelsPerFrame).floor())
            .clamp(0, widget.durationFrames - 1)
            .toInt();
    unawaited(
      ref.read(timelinePanelControllerProvider.notifier).setActiveFrame(frame),
    );
  }

  void _beginMoveDrag() {
    _dragStartFrame = widget.layerStart;
    _dragEndFrame = widget.layerEnd;
    _dragDeltaX = 0;
    _moveFrameDelta = 0;
  }

  void _updateMoveDrag(double dx) {
    _dragDeltaX += dx;
    final deltaFrames = (_dragDeltaX / widget.pixelsPerFrame).round();
    final minDelta = -_dragStartFrame;
    final maxDelta = widget.durationFrames - _dragEndFrame;
    final boundedDelta = deltaFrames.clamp(minDelta, maxDelta).toInt();
    if (boundedDelta == _moveFrameDelta) {
      return;
    }
    setState(() => _moveFrameDelta = boundedDelta);
  }

  void _commitMoveDrag() {
    final frameDelta = _moveFrameDelta;
    _cancelMoveDrag();
    if (frameDelta == 0) {
      return;
    }
    unawaited(
      ref
          .read(timelinePanelControllerProvider.notifier)
          .setLayerFrameRange(
            widget.layer,
            startFrame: widget.layerStart + frameDelta,
            endFrameExclusive: widget.layerEnd + frameDelta,
          ),
    );
  }

  void _cancelMoveDrag() {
    if (_moveFrameDelta == 0) {
      return;
    }
    setState(() => _moveFrameDelta = 0);
  }

  Widget _buildBody(Color borderColor) {
    final decoration = _LayerRangeDecoration(
      active: widget.active,
      borderColor: borderColor,
      labelColor: widget.labelColor,
    );
    if (!widget.bodyInteractive) {
      return IgnorePointer(child: decoration);
    }
    if (!widget.bodyMovable) {
      return GestureDetector(
        behavior: HitTestBehavior.opaque,
        onTapDown: (details) => _setFrameFromLocalX(details.localPosition.dx),
        child: decoration,
      );
    }
    return widgets.Listener(
      behavior: HitTestBehavior.opaque,
      onPointerDown: (event) {
        _setFrameFromLocalX(event.localPosition.dx);
        _beginMoveDrag();
      },
      onPointerMove: (event) {
        if (event.buttons != 0) {
          _updateMoveDrag(event.delta.dx);
        }
      },
      onPointerUp: (_) => _commitMoveDrag(),
      onPointerCancel: (_) => _cancelMoveDrag(),
      child: decoration,
    );
  }
}

class _RangeResizeHandles extends StatelessWidget {
  const _RangeResizeHandles({
    required this.startHandleKey,
    required this.endHandleKey,
    required this.width,
    required this.startVisible,
    required this.endVisible,
    required this.onStartHoverChanged,
    required this.onEndHoverChanged,
    required this.onStartDragStart,
    required this.onStartDragUpdate,
    required this.onEndDragStart,
    required this.onEndDragUpdate,
    required this.onDragEnd,
  });

  static const double _maxHandleWidth = 20;

  final Key startHandleKey;
  final Key endHandleKey;
  final double width;
  final bool startVisible;
  final bool endVisible;
  final ValueChanged<bool> onStartHoverChanged;
  final ValueChanged<bool> onEndHoverChanged;
  final VoidCallback onStartDragStart;
  final ValueChanged<double> onStartDragUpdate;
  final VoidCallback onEndDragStart;
  final ValueChanged<double> onEndDragUpdate;
  final VoidCallback onDragEnd;

  @override
  Widget build(BuildContext context) {
    final safeWidth = width <= 0 ? 1.0 : width;
    final splitHandleWidth = safeWidth / 2;
    final edgeHandleWidth = safeWidth <= _maxHandleWidth * 2
        ? splitHandleWidth
        : _maxHandleWidth;
    return Positioned.fill(
      child: Stack(
        children: [
          _RangeHandleHitZone(
            handleKey: startHandleKey,
            alignment: Alignment.centerLeft,
            width: edgeHandleWidth,
            visible: startVisible,
            onHoverChanged: onStartHoverChanged,
            onDragStart: onStartDragStart,
            onDragUpdate: onStartDragUpdate,
            onDragEnd: onDragEnd,
          ),
          _RangeHandleHitZone(
            handleKey: endHandleKey,
            alignment: Alignment.centerRight,
            width: edgeHandleWidth,
            visible: endVisible,
            onHoverChanged: onEndHoverChanged,
            onDragStart: onEndDragStart,
            onDragUpdate: onEndDragUpdate,
            onDragEnd: onDragEnd,
          ),
        ],
      ),
    );
  }
}

class _RangeHandleHitZone extends StatelessWidget {
  const _RangeHandleHitZone({
    required this.handleKey,
    required this.alignment,
    required this.width,
    required this.visible,
    required this.onHoverChanged,
    required this.onDragStart,
    required this.onDragUpdate,
    required this.onDragEnd,
  });

  final Key handleKey;
  final Alignment alignment;
  final double width;
  final bool visible;
  final ValueChanged<bool> onHoverChanged;
  final VoidCallback onDragStart;
  final ValueChanged<double> onDragUpdate;
  final VoidCallback onDragEnd;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final startAligned = alignment == Alignment.centerLeft;
    return Positioned(
      key: handleKey,
      left: startAligned ? 0 : null,
      right: startAligned ? null : 0,
      top: 0,
      bottom: 0,
      width: width,
      child: MouseRegion(
        cursor: SystemMouseCursors.resizeLeftRight,
        onEnter: (_) => onHoverChanged(true),
        onExit: (_) => onHoverChanged(false),
        child: widgets.Listener(
          behavior: HitTestBehavior.opaque,
          onPointerDown: (_) => onDragStart(),
          onPointerMove: (event) => onDragUpdate(event.delta.dx),
          onPointerUp: (_) => onDragEnd(),
          onPointerCancel: (_) => onDragEnd(),
          child: Align(
            alignment: startAligned
                ? Alignment.centerLeft
                : Alignment.centerRight,
            child: SizedBox(
              width: visible ? 4 : 3,
              height: AppDims.timelineTrackRowHeight - 3,
              child: ColoredBox(
                color: colors.primary.withValues(alpha: visible ? 0.9 : 0.58),
              ),
            ),
          ),
        ),
      ),
    );
  }
}

class _LayerRangeDecoration extends StatelessWidget {
  const _LayerRangeDecoration({
    required this.active,
    required this.borderColor,
    this.labelColor,
  });

  final bool active;
  final Color borderColor;
  final Color? labelColor;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final fillColor = labelColor == null
        ? active
              ? colors.primary.withValues(alpha: 0.08)
              : colors.trackItem.withValues(alpha: 0.08)
        : Color.lerp(
            labelColor!.withValues(alpha: active ? 0.42 : 0.34),
            colors.trackItem,
            0.28,
          )!;
    return DecoratedBox(
      decoration: BoxDecoration(
        color: fillColor,
        border: Border.all(
          color:
              labelColor?.withValues(alpha: active ? 0.82 : 0.64) ??
              borderColor,
          width: 1.2,
        ),
        borderRadius: BorderRadius.circular(AppDims.radiusSm),
      ),
    );
  }
}

class _RangeDragReadout extends StatelessWidget {
  const _RangeDragReadout({
    required this.startFrame,
    required this.endFrameExclusive,
  });

  final int startFrame;
  final int endFrameExclusive;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final duration = endFrameExclusive - startFrame;
    return DecoratedBox(
      decoration: BoxDecoration(
        color: colors.tooltipBackground,
        borderRadius: BorderRadius.circular(AppDims.radiusSm),
        border: Border.all(color: colors.border),
      ),
      child: Padding(
        padding: const EdgeInsets.symmetric(horizontal: 6, vertical: 3),
        child: Text(
          'Start ${startFrame + 1}  End $endFrameExclusive  Duration $duration',
        ).xSmall.foreground,
      ),
    );
  }
}

class TimelineExposureBlock extends ConsumerStatefulWidget {
  const TimelineExposureBlock({
    required this.exposure,
    required this.celLabel,
    required this.layerStart,
    required this.layerEnd,
    required this.pixelsPerFrame,
    required this.visualStart,
    required this.visualLength,
    required this.onScrubFrame,
    this.minStartFrame,
    this.maxEndFrame,
    this.selected = false,
    this.editable = true,
    this.labelColor,
    super.key,
  });

  final EngineExposureSpanSnapshot exposure;
  final String? celLabel;
  final int layerStart;
  final int layerEnd;
  final double pixelsPerFrame;
  final int visualStart;
  final int visualLength;
  final ValueChanged<int> onScrubFrame;
  final int? minStartFrame;
  final int? maxEndFrame;
  final bool selected;
  final bool editable;
  final Color? labelColor;

  @override
  ConsumerState<TimelineExposureBlock> createState() =>
      TimelineExposureBlockState();
}

class TimelineExposureBlockState extends ConsumerState<TimelineExposureBlock> {
  bool _startHandleHovered = false;
  bool _endHandleHovered = false;
  _RangeHandleSide? _activeHandle;
  int? _draftStart;
  int? _draftEnd;
  int _moveFrameDelta = 0;
  int _moveLayerDelta = 0;
  int _dragStartFrame = 0;
  int _dragEndFrame = 0;
  double _dragDeltaX = 0;
  double _moveDeltaY = 0;

  int get _visualStart => _draftStart ?? widget.visualStart;
  int get _visualEnd => _draftEnd ?? widget.visualStart + widget.visualLength;
  int get _visualLength => _visualEnd - _visualStart;
  int get _previewFrameOffset => _activeHandle == null ? _moveFrameDelta : 0;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final blockColor = widget.exposure.isBlank
        ? (widget.labelColor ?? colors.timeline).withValues(alpha: 0.55)
        : Color.lerp(
            widget.labelColor ?? colors.primary,
            colors.foreground,
            widget.labelColor == null ? 0.28 : 0.18,
          )!;
    final blockRect = timelineExposureBlockRect(
      visualStart: _visualStart,
      visualLength: _visualLength,
      pixelsPerFrame: widget.pixelsPerFrame,
      previewFrameOffset: _previewFrameOffset,
    );
    return Positioned(
      left: blockRect.left,
      top: blockRect.top,
      width: blockRect.width,
      height: blockRect.height,
      child: MouseRegion(
        child: Stack(
          clipBehavior: Clip.none,
          children: [
            Positioned.fill(
              child: GestureDetector(
                behavior: HitTestBehavior.opaque,
                onTapDown: (details) {
                  unawaited(
                    ref
                        .read(timelinePanelControllerProvider.notifier)
                        .selectCel(
                          widget.exposure,
                          toggle: _isControlPressed(),
                          range: _isShiftPressed(),
                        ),
                  );
                  widget.onScrubFrame(
                    _visualStart +
                        (details.localPosition.dx / widget.pixelsPerFrame)
                            .floor(),
                  );
                },
                onPanStart: widget.editable ? (_) => _beginMoveDrag() : null,
                onPanUpdate: widget.editable
                    ? (details) =>
                          _updateMoveDrag(details.delta.dx, details.delta.dy)
                    : null,
                onPanEnd: widget.editable ? (_) => _commitMoveDrag() : null,
                onPanCancel: widget.editable ? _cancelMoveDrag : null,
                child: DecoratedBox(
                  decoration: BoxDecoration(
                    color: blockColor.withValues(
                      alpha: widget.exposure.isBlank ? 0.36 : 0.72,
                    ),
                    border: Border.all(
                      width: widget.selected ? 2 : 1,
                      color: widget.selected
                          ? colors.foreground
                          : widget.exposure.isBlank
                          ? colors.border.withValues(alpha: 0.7)
                          : (widget.labelColor ?? colors.primary).withValues(
                              alpha: 0.78,
                            ),
                    ),
                    borderRadius: BorderRadius.circular(AppDims.radiusSm),
                  ),
                  child: _visualLength >= 4 && !widget.exposure.isBlank
                      ? Align(
                          alignment: Alignment.centerLeft,
                          child: Padding(
                            padding: const EdgeInsets.only(left: 9, right: 5),
                            child: Text(
                              widget.celLabel ?? '',
                            ).xSmall.foreground,
                          ),
                        )
                      : null,
                ),
              ),
            ),
            if (widget.editable)
              _RangeResizeHandles(
                startHandleKey: ValueKey(
                  'timeline-exposure-start-${widget.exposure.layerId}-${widget.exposure.start}',
                ),
                endHandleKey: ValueKey(
                  'timeline-exposure-end-${widget.exposure.layerId}-${widget.exposure.start}',
                ),
                width: blockRect.width,
                startVisible:
                    _startHandleHovered ||
                    _activeHandle == _RangeHandleSide.start,
                endVisible:
                    _endHandleHovered || _activeHandle == _RangeHandleSide.end,
                onStartHoverChanged: (hovered) =>
                    setState(() => _startHandleHovered = hovered),
                onEndHoverChanged: (hovered) =>
                    setState(() => _endHandleHovered = hovered),
                onStartDragStart: () =>
                    _beginExposureDrag(_RangeHandleSide.start),
                onStartDragUpdate: _updateStartDrag,
                onEndDragStart: () => _beginExposureDrag(_RangeHandleSide.end),
                onEndDragUpdate: _updateEndDrag,
                onDragEnd: _commitExposureDrag,
              ),
            if (_draftStart != null || _draftEnd != null)
              Positioned(
                left: 6,
                top: -24,
                child: _RangeDragReadout(
                  startFrame: _visualStart,
                  endFrameExclusive: _visualEnd,
                ),
              ),
          ],
        ),
      ),
    );
  }

  void _beginExposureDrag(_RangeHandleSide handle) {
    _dragStartFrame = widget.visualStart;
    _dragEndFrame = widget.visualStart + widget.visualLength;
    _dragDeltaX = 0;
    setState(() {
      _activeHandle = handle;
      _draftStart = _dragStartFrame;
      _draftEnd = _dragEndFrame;
    });
  }

  void _beginMoveDrag() {
    _dragDeltaX = 0;
    _moveDeltaY = 0;
    _moveFrameDelta = 0;
    _moveLayerDelta = 0;
  }

  void _updateMoveDrag(double dx, double dy) {
    _dragDeltaX += dx;
    _moveDeltaY += dy;
    final frameDelta = (_dragDeltaX / widget.pixelsPerFrame).round();
    final layerDelta = (_moveDeltaY / AppDims.timelineTrackRowHeight).round();
    if (frameDelta == _moveFrameDelta && layerDelta == _moveLayerDelta) {
      return;
    }
    setState(() {
      _moveFrameDelta = frameDelta;
      _moveLayerDelta = layerDelta;
    });
  }

  void _commitMoveDrag() {
    final frameDelta = _moveFrameDelta;
    final layerDelta = _moveLayerDelta;
    _cancelMoveDrag();
    if (frameDelta == 0 && layerDelta == 0) {
      return;
    }
    unawaited(
      ref
          .read(timelinePanelControllerProvider.notifier)
          .moveSelectedCelsBy(
            anchorExposure: widget.exposure,
            frameDelta: frameDelta,
            layerDelta: layerDelta,
          ),
    );
  }

  void _cancelMoveDrag() {
    if (_moveFrameDelta == 0 && _moveLayerDelta == 0) {
      return;
    }
    setState(() {
      _moveFrameDelta = 0;
      _moveLayerDelta = 0;
      _moveDeltaY = 0;
    });
  }

  void _updateStartDrag(double dx) {
    _dragDeltaX += dx;
    final deltaFrames = (_dragDeltaX / widget.pixelsPerFrame).round();
    final minStartFrame = widget.minStartFrame ?? widget.layerStart;
    final nextStart = (_dragStartFrame + deltaFrames)
        .clamp(minStartFrame, _dragEndFrame - 1)
        .toInt();
    if (nextStart == _draftStart) {
      return;
    }
    setState(() => _draftStart = nextStart);
  }

  void _updateEndDrag(double dx) {
    _dragDeltaX += dx;
    final deltaFrames = (_dragDeltaX / widget.pixelsPerFrame).round();
    final maxEndFrame = widget.maxEndFrame ?? widget.layerEnd;
    final nextEnd = (_dragEndFrame + deltaFrames)
        .clamp(_dragStartFrame + 1, maxEndFrame)
        .toInt();
    if (nextEnd == _draftEnd) {
      return;
    }
    setState(() => _draftEnd = nextEnd);
  }

  void _commitExposureDrag() {
    final start = _visualStart;
    final end = _visualEnd;
    setState(() {
      _activeHandle = null;
      _draftStart = null;
      _draftEnd = null;
    });
    if (start == widget.visualStart &&
        end == widget.visualStart + widget.visualLength) {
      return;
    }
    unawaited(
      ref
          .read(timelinePanelControllerProvider.notifier)
          .resizeRasterExposureFrameRange(
            exposure: widget.exposure,
            startFrame: start,
            endFrameExclusive: end,
          ),
    );
  }
}

Rect timelineExposureBlockRect({
  required int visualStart,
  required int visualLength,
  required double pixelsPerFrame,
  int previewFrameOffset = 0,
}) {
  return Rect.fromLTWH(
    AppDims.timelineFrameStartGutter +
        (visualStart + previewFrameOffset) * pixelsPerFrame,
    2,
    (visualLength * pixelsPerFrame).clamp(3.0, double.infinity).toDouble(),
    AppDims.timelineTrackRowHeight - 4,
  );
}

enum _RangeHandleSide { start, end }

bool _isShiftPressed() {
  final keys = HardwareKeyboard.instance.logicalKeysPressed;
  return keys.contains(LogicalKeyboardKey.shiftLeft) ||
      keys.contains(LogicalKeyboardKey.shiftRight);
}

bool _isControlPressed() {
  final keys = HardwareKeyboard.instance.logicalKeysPressed;
  return keys.contains(LogicalKeyboardKey.controlLeft) ||
      keys.contains(LogicalKeyboardKey.controlRight);
}
