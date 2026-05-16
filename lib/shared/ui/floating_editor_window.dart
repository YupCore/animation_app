import 'dart:math' as math;

import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:flutter/material.dart' as m;
import 'package:shadcn_flutter/shadcn_flutter.dart';

class FloatingEditorWindow extends StatefulWidget {
  const FloatingEditorWindow({
    required this.title,
    required this.child,
    required this.onClose,
    this.titleIcon,
    this.preferredSize = const Size(560, 640),
    this.minSize = const Size(360, 360),
    this.margin = const EdgeInsets.all(24),
    this.shrinkWrapHeight = false,
    this.surfaceKey,
    this.titleBarKey,
    super.key,
  });

  final String title;
  final Widget child;
  final VoidCallback onClose;
  final Widget? titleIcon;
  final Size preferredSize;
  final Size minSize;
  final EdgeInsets margin;
  final bool shrinkWrapHeight;
  final Key? surfaceKey;
  final Key? titleBarKey;

  @override
  State<FloatingEditorWindow> createState() => _FloatingEditorWindowState();
}

class _FloatingEditorWindowState extends State<FloatingEditorWindow> {
  static const double _titleBarHeight = 30;

  Offset? _offset;
  Size? _measuredSize;

  @override
  Widget build(BuildContext context) {
    return LayoutBuilder(
      builder: (context, constraints) {
        final overlaySize = Size(constraints.maxWidth, constraints.maxHeight);
        final windowSize = _resolveSize(overlaySize);
        final offset = _clampOffset(
          _offset ?? _centeredOffset(overlaySize, windowSize),
          overlaySize,
          windowSize,
        );

        return Stack(
          children: [
            Positioned(
              left: offset.dx,
              top: offset.dy,
              width: windowSize.width,
              height: widget.shrinkWrapHeight ? null : windowSize.height,
              child: _MeasuredSize(
                onChanged: _onWindowSizeChanged,
                child: _WindowSurface(
                  key: widget.surfaceKey,
                  titleBarKey: widget.titleBarKey,
                  title: widget.title,
                  titleIcon: widget.titleIcon,
                  titleBarHeight: _titleBarHeight,
                  expand: !widget.shrinkWrapHeight,
                  onClose: widget.onClose,
                  onDrag: (delta) {
                    setState(() {
                      _offset = _clampOffset(
                        (_offset ?? offset) + delta,
                        overlaySize,
                        windowSize,
                      );
                    });
                  },
                  child: widget.child,
                ),
              ),
            ),
          ],
        );
      },
    );
  }

  Size _resolveSize(Size overlaySize) {
    final horizontalMargin = widget.margin.horizontal;
    final verticalMargin = widget.margin.vertical;
    final maxWidth = math.max(
      widget.minSize.width,
      overlaySize.width - horizontalMargin,
    );
    final maxHeight = math.max(
      widget.minSize.height,
      overlaySize.height - verticalMargin,
    );
    final height = widget.shrinkWrapHeight
        ? (_measuredSize?.height ?? widget.minSize.height)
        : widget.preferredSize.height;
    return Size(
      widget.preferredSize.width
          .clamp(widget.minSize.width, maxWidth)
          .toDouble(),
      height.clamp(widget.minSize.height, maxHeight).toDouble(),
    );
  }

  Offset _centeredOffset(Size overlaySize, Size windowSize) {
    return Offset(
      (overlaySize.width - windowSize.width) / 2,
      (overlaySize.height - windowSize.height) / 2,
    );
  }

  Offset _clampOffset(Offset offset, Size overlaySize, Size windowSize) {
    final minLeft = widget.margin.left;
    final minTop = widget.margin.top;
    final maxLeft = math.max(
      minLeft,
      overlaySize.width - widget.margin.right - windowSize.width,
    );
    final maxTop = math.max(
      minTop,
      overlaySize.height - widget.margin.bottom - windowSize.height,
    );
    return Offset(
      offset.dx.clamp(minLeft, maxLeft).toDouble(),
      offset.dy.clamp(minTop, maxTop).toDouble(),
    );
  }

  void _onWindowSizeChanged(Size size) {
    if (_measuredSize == size) {
      return;
    }
    setState(() {
      _measuredSize = size;
    });
  }
}

class _WindowSurface extends StatelessWidget {
  const _WindowSurface({
    required this.title,
    required this.titleIcon,
    required this.titleBarHeight,
    required this.expand,
    required this.onClose,
    required this.onDrag,
    required this.child,
    this.titleBarKey,
    super.key,
  });

  final String title;
  final Widget? titleIcon;
  final Key? titleBarKey;
  final double titleBarHeight;
  final bool expand;
  final VoidCallback onClose;
  final ValueChanged<Offset> onDrag;
  final Widget child;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return DecoratedBox(
      decoration: BoxDecoration(
        color: colors.panel,
        border: Border.all(color: colors.border),
        boxShadow: [
          BoxShadow(
            color: colors.background.withValues(alpha: 0.52),
            blurRadius: 28,
            offset: const Offset(0, 16),
          ),
        ],
      ),
      child: Column(
        mainAxisSize: expand ? MainAxisSize.max : MainAxisSize.min,
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          Listener(
            key: titleBarKey,
            behavior: HitTestBehavior.opaque,
            onPointerMove: (event) => onDrag(event.delta),
            child: Container(
              height: titleBarHeight,
              color: colors.editorControlSurface.withValues(alpha: 0.72),
              padding: const EdgeInsets.only(left: AppDims.panelPadMd),
              child: Row(
                children: [
                  if (titleIcon != null) ...[
                    SizedBox.square(dimension: 18, child: titleIcon),
                    const SizedBox(width: AppDims.gapMd),
                  ],
                  Expanded(
                    child: Text(
                      title,
                      overflow: TextOverflow.ellipsis,
                      style: TextStyle(
                        color: colors.foreground,
                        fontSize: 12,
                        fontWeight: FontWeight.w700,
                      ),
                    ),
                  ),
                  SizedBox.square(
                    dimension: titleBarHeight,
                    child: Button(
                      onPressed: onClose,
                      style: ButtonStyle(
                        variance: ButtonVariance.ghost.copyWith(
                          padding: (context, states, padding) =>
                              EdgeInsets.zero,
                        ),
                        density: ButtonDensity.icon,
                      ),
                      child: m.Icon(
                        m.Icons.close,
                        size: 16,
                        color: colors.foreground,
                      ),
                    ),
                  ),
                ],
              ),
            ),
          ),
          if (expand) Expanded(child: child) else child,
        ],
      ),
    );
  }
}

class _MeasuredSize extends StatefulWidget {
  const _MeasuredSize({required this.child, required this.onChanged});

  final Widget child;
  final ValueChanged<Size> onChanged;

  @override
  State<_MeasuredSize> createState() => _MeasuredSizeState();
}

class _MeasuredSizeState extends State<_MeasuredSize> {
  Size? _lastSize;

  @override
  Widget build(BuildContext context) {
    WidgetsBinding.instance.addPostFrameCallback((_) {
      if (!mounted) {
        return;
      }
      final size = context.size;
      if (size == null || size == _lastSize) {
        return;
      }
      _lastSize = size;
      widget.onChanged(size);
    });
    return widget.child;
  }
}
