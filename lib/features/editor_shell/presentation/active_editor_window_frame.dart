import 'package:animation_app/features/editor_shell/application/active_editor_window_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_dock_models.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' hide Border;

class ActiveEditorWindowFrame extends ConsumerWidget {
  const ActiveEditorWindowFrame({
    required this.panelId,
    required this.child,
    super.key,
  });

  final EditorDockPanelId panelId;
  final Widget child;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final active = ref.watch(
      activeEditorWindowControllerProvider.select((value) => value == panelId),
    );
    final colors = ColorScheme.of(context);
    final borderColor = active
        ? colors.primary.withValues(alpha: 0.82)
        : const Color(0x00000000);
    return Listener(
      key: ValueKey('editor-window-hit-${panelId.name}'),
      behavior: HitTestBehavior.translucent,
      onPointerDown: (_) {
        ref
            .read(activeEditorWindowControllerProvider.notifier)
            .activate(panelId);
      },
      child: Container(
        key: ValueKey('editor-window-frame-${panelId.name}'),
        foregroundDecoration: BoxDecoration(
          border: Border.all(color: borderColor),
        ),
        child: child,
      ),
    );
  }
}
