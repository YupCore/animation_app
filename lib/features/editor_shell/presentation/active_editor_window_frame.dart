import 'package:animation_app/features/editor_shell/application/active_editor_window_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_dock_models.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' hide Border;

class ActiveEditorWindowFrame extends ConsumerStatefulWidget {
  const ActiveEditorWindowFrame({
    required this.panelId,
    required this.child,
    super.key,
  });

  final EditorDockPanelId panelId;
  final Widget child;

  @override
  ConsumerState<ActiveEditorWindowFrame> createState() =>
      _ActiveEditorWindowFrameState();
}

class _ActiveEditorWindowFrameState
    extends ConsumerState<ActiveEditorWindowFrame> {
  late final FocusNode _focusNode;

  @override
  void initState() {
    super.initState();
    _focusNode = FocusNode(debugLabel: 'editor-window-${widget.panelId.name}');
  }

  @override
  void dispose() {
    _focusNode.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final active = ref.watch(
      activeEditorWindowControllerProvider.select(
        (value) => value == widget.panelId,
      ),
    );
    final colors = ColorScheme.of(context);
    final borderColor = active
        ? colors.primary.withValues(alpha: 0.82)
        : const Color(0x00000000);
    return Focus(
      focusNode: _focusNode,
      child: Listener(
        key: ValueKey('editor-window-hit-${widget.panelId.name}'),
        behavior: HitTestBehavior.translucent,
        onPointerDown: (_) {
          ref
              .read(activeEditorWindowControllerProvider.notifier)
              .activate(widget.panelId);
          _focusNode.requestFocus();
        },
        child: Container(
          key: ValueKey('editor-window-frame-${widget.panelId.name}'),
          foregroundDecoration: BoxDecoration(
            border: Border.all(color: borderColor),
          ),
          child: widget.child,
        ),
      ),
    );
  }
}
