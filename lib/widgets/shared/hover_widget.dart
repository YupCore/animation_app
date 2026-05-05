import 'package:flutter/material.dart';

/// Wraps any widget with hover-state tracking and an optional tap handler.
/// Eliminates the StatefulWidget + MouseRegion + bool _hovered boilerplate.
class HoverWidget extends StatefulWidget {
  final Widget Function(BuildContext context, bool hovered) builder;
  final VoidCallback? onClick;

  const HoverWidget({required this.builder, this.onClick, super.key});

  @override
  State<HoverWidget> createState() => _HoverWidgetState();
}

class _HoverWidgetState extends State<HoverWidget> {
  bool _hovered = false;

  @override
  Widget build(BuildContext context) {
    return MouseRegion(
      onEnter: (_) => setState(() => _hovered = true),
      onExit: (_) => setState(() => _hovered = false),
      cursor: SystemMouseCursors.click,
      child: GestureDetector(
        onTap: widget.onClick,
        child: widget.builder(context, _hovered),
      ),
    );
  }
}
