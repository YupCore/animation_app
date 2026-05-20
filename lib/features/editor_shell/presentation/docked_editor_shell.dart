import 'dart:async';

import 'package:animation_app/features/editor_shell/application/active_editor_window_controller.dart';
import 'package:animation_app/features/editor_shell/application/editor_dock_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_dock_models.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/features/viewport/domain/viewport_panel_state.dart';
import 'package:animation_app/features/editor_shell/presentation/docked_editor_layout.dart';
import 'package:animation_app/features/editor_shell/presentation/docked_editor_theme.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:docking/docking.dart';
import 'package:flutter/material.dart' as m;
import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' as shadcn;

class DockedEditorShell extends ConsumerStatefulWidget {
  const DockedEditorShell({super.key});

  @override
  ConsumerState<DockedEditorShell> createState() => _DockedEditorShellState();
}

class _DockedEditorShellState extends ConsumerState<DockedEditorShell> {
  late DockingLayout _layout;
  EditorDockState? _lastDockState;
  String? _lastViewportSignature;

  @override
  void initState() {
    super.initState();
    final initialState = ref.read(editorDockControllerProvider);
    final initialViewportState = ref.read(viewportPanelControllerProvider);
    _lastDockState = initialState;
    _lastViewportSignature = _viewportDockSignature(initialViewportState);
    _layout = buildDockingLayout(initialState, initialViewportState);
  }

  @override
  void dispose() {
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final dockState = ref.watch(editorDockControllerProvider);
    final viewportSignature = ref.watch(
      viewportPanelControllerProvider.select(_viewportDockSignature),
    );
    if (_lastDockState != dockState ||
        _lastViewportSignature != viewportSignature) {
      _layout = buildDockingLayout(
        dockState,
        ref.read(viewportPanelControllerProvider),
      );
      _lastDockState = dockState;
      _lastViewportSignature = viewportSignature;
    }

    final colors = shadcn.ColorScheme.of(context);
    return Listener(
      key: const ValueKey('docked-editor-hit-surface'),
      behavior: HitTestBehavior.opaque,
      child: MultiSplitViewTheme(
        data: MultiSplitViewThemeData(
          dividerThickness: AppDims.dividerAreaThickness,
          dividerHandleBuffer: AppDims.dividerInvisibleThickness,
          dividerPainter: DividerPainters.grooved1(
            backgroundColor: colors.background.withValues(alpha: 0.95),
            highlightedBackgroundColor: colors.background.withValues(
              alpha: 0.95,
            ),
            color: colors.background.withValues(alpha: 0.95),
            highlightedColor: colors.toolHovered,
            thickness: AppDims.dividerThickness,
            highlightedThickness: AppDims.dividerHighlightThickness,
            size: 44,
          ),
        ),
        child: TabbedViewTheme(
          data: buildTabbedTheme(colors),
          child: DockingTheme(
            data: DockingThemeData(
              maximizeIcon: IconProvider.data(m.Icons.open_in_full_rounded),
              restoreIcon: IconProvider.data(m.Icons.close_fullscreen_rounded),
            ),
            child: Focus(
              autofocus: true,
              onKeyEvent: _onKeyEvent,
              child: Docking(
                layout: _layout,
                antiAliasingWorkaround: true,
                onItemClose: _onItemClose,
              ),
            ),
          ),
        ),
      ),
    );
  }

  void _onItemClose(DockingItem item) {
    final id = item.id;
    if (id is EditorDockPanelId) {
      ref
          .read(editorDockControllerProvider.notifier)
          .setPanelVisible(id, false);
    }
  }

  KeyEventResult _onKeyEvent(FocusNode node, KeyEvent event) {
    if (event is! KeyDownEvent ||
        event.logicalKey != LogicalKeyboardKey.delete) {
      return KeyEventResult.ignored;
    }
    if (_primaryFocusIsEditableText()) {
      return KeyEventResult.ignored;
    }
    final activeWindow = ref.read(activeEditorWindowControllerProvider);
    if (activeWindow != EditorDockPanelId.timeline) {
      return KeyEventResult.ignored;
    }
    unawaited(
      ref.read(timelinePanelControllerProvider.notifier).deleteActiveLayer(),
    );
    return KeyEventResult.handled;
  }
}

bool _primaryFocusIsEditableText() {
  final context = FocusManager.instance.primaryFocus?.context;
  if (context == null) {
    return false;
  }
  if (context.widget is EditableText) {
    return true;
  }
  var found = false;
  void visit(Element element) {
    if (found) {
      return;
    }
    if (element.widget is EditableText) {
      found = true;
      return;
    }
    element.visitChildElements(visit);
  }

  context.visitChildElements(visit);
  return found;
}

String _viewportDockSignature(ViewportPanelState state) {
  return '${state.activeCompositionId}:${state.activeCompositionTitle}';
}
