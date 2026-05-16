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
    this.preferredSize = const Size(560, 640),
    this.minSize = const Size(360, 360),
    this.margin = const EdgeInsets.all(24),
    this.surfaceKey,
    this.titleBarKey,
    super.key,
  });

  final String title;
  final Widget child;
  final VoidCallback onClose;
  final Size preferredSize;
  final Size minSize;
  final EdgeInsets margin;
  final Key? surfaceKey;
  final Key? titleBarKey;

  @override
  State<FloatingEditorWindow> createState() => _FloatingEditorWindowState();
}

class _FloatingEditorWindowState extends State<FloatingEditorWindow> {
  static const double _titleBarHeight = 30;

  Offset? _offset;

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
              height: windowSize.height,
              child: _WindowSurface(
                key: widget.surfaceKey,
                titleBarKey: widget.titleBarKey,
                title: widget.title,
                titleBarHeight: _titleBarHeight,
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
    return Size(
      widget.preferredSize.width
          .clamp(widget.minSize.width, maxWidth)
          .toDouble(),
      widget.preferredSize.height
          .clamp(widget.minSize.height, maxHeight)
          .toDouble(),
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
}

class _WindowSurface extends StatelessWidget {
  const _WindowSurface({
    required this.title,
    required this.titleBarHeight,
    required this.onClose,
    required this.onDrag,
    required this.child,
    this.titleBarKey,
    super.key,
  });

  final String title;
  final Key? titleBarKey;
  final double titleBarHeight;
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
          Expanded(child: child),
        ],
      ),
    );
  }
}
