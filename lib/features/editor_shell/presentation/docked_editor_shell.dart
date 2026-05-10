import 'package:animation_app/features/editor_shell/application/editor_dock_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_dock_models.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/features/editor_shell/presentation/docked_editor_layout.dart';
import 'package:animation_app/features/editor_shell/presentation/docked_editor_theme.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:docking/docking.dart';
import 'package:flutter/material.dart' as m;
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' as shadcn;

class DockedEditorShell extends ConsumerStatefulWidget {
  const DockedEditorShell({super.key, this.scale = 1.0});

  final double scale;

  @override
  ConsumerState<DockedEditorShell> createState() => _DockedEditorShellState();
}

class _DockedEditorShellState extends ConsumerState<DockedEditorShell> {
  late DockingLayout _layout;
  EditorDockState? _lastDockState;
  String? _lastViewportTitle;
  double? _lastScale;
  Size? _lastWindowSize;

  @override
  void initState() {
    super.initState();
    final initialState = ref.read(editorDockControllerProvider);
    final initialViewportTitle = ref.read(
      viewportPanelControllerProvider.select(
        (state) => state.activeComposition.title,
      ),
    );
    _lastDockState = initialState;
    _lastViewportTitle = initialViewportTitle;
    _lastScale = widget.scale;
    _layout = buildDockingLayout(initialState, initialViewportTitle, widget.scale);
  }

  @override
  Widget build(BuildContext context) {
    final dockState = ref.watch(editorDockControllerProvider);
    final viewportWindowTitle = ref.watch(
      viewportPanelControllerProvider.select(
        (state) => state.activeComposition.title,
      ),
    );
    final windowSize = MediaQuery.sizeOf(context);
    if (_lastDockState != dockState ||
        _lastViewportTitle != viewportWindowTitle ||
        _lastScale != widget.scale ||
        _lastWindowSize != windowSize) {
      _layout = buildDockingLayout(dockState, viewportWindowTitle, widget.scale);
      _lastDockState = dockState;
      _lastViewportTitle = viewportWindowTitle;
      _lastScale = widget.scale;
      _lastWindowSize = windowSize;
    }

    final colors = shadcn.ColorScheme.of(context);
    return MultiSplitViewTheme(
      data: MultiSplitViewThemeData(
        dividerThickness: AppDims.dividerAreaThickness,
        dividerHandleBuffer: AppDims.dividerInvisibleThickness,
        dividerPainter: DividerPainters.centerLine(
          color: colors.background.withValues(alpha: 0.95),
          highlightedColor: colors.toolHovered,
          thickness: AppDims.dividerThickness,
          highlightedThickness: AppDims.dividerHighlightThickness,
        ),
      ),
      child: TabbedViewTheme(
        data: buildTabbedTheme(colors),
        child: DockingTheme(
          data: DockingThemeData(
            maximizeIcon: IconProvider.data(m.Icons.open_in_full_rounded),
            restoreIcon: IconProvider.data(m.Icons.close_fullscreen_rounded),
          ),
          child: Docking(layout: _layout, antiAliasingWorkaround: true),
        ),
      ),
    );
  }
}
