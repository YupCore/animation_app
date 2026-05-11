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
  const DockedEditorShell({super.key});

  @override
  ConsumerState<DockedEditorShell> createState() => _DockedEditorShellState();
}

class _DockedEditorShellState extends ConsumerState<DockedEditorShell> {
  late DockingLayout _layout;
  EditorDockState? _lastDockState;
  String? _lastViewportTitle;
  bool _syncingRightTabs = false;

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
    _layout = buildDockingLayout(initialState, initialViewportTitle);
    _layout.addListener(_onLayoutChanged);
    _syncRightDockTabPresentation();
  }

  @override
  void dispose() {
    _layout.removeListener(_onLayoutChanged);
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final dockState = ref.watch(editorDockControllerProvider);
    final viewportWindowTitle = ref.watch(
      viewportPanelControllerProvider.select(
        (state) => state.activeComposition.title,
      ),
    );
    if (_lastDockState != dockState) {
      _layout.removeListener(_onLayoutChanged);
      _layout = buildDockingLayout(dockState, viewportWindowTitle);
      _layout.addListener(_onLayoutChanged);
      _lastDockState = dockState;
      _lastViewportTitle = viewportWindowTitle;
      _syncRightDockTabPresentation();
    } else if (_lastViewportTitle != viewportWindowTitle) {
      final viewportItem = _layout.findDockingItem(EditorDockPanelId.viewport);
      if (viewportItem != null && viewportItem.name != viewportWindowTitle) {
        viewportItem.name = viewportWindowTitle;
        _layout.rebuild();
      }
      _lastViewportTitle = viewportWindowTitle;
    }

    final colors = shadcn.ColorScheme.of(context);
    return MultiSplitViewTheme(
      data: MultiSplitViewThemeData(
        dividerThickness: AppDims.dividerAreaThickness,
        dividerHandleBuffer: AppDims.dividerInvisibleThickness,
        dividerPainter: DividerPainters.grooved1(
          backgroundColor: colors.background.withValues(alpha: 0.95),
          highlightedBackgroundColor: colors.background.withValues(alpha: 0.95),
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
          child: Docking(
            layout: _layout,
            antiAliasingWorkaround: true,
            onItemSelection: (_) => _syncRightDockTabPresentation(),
            onItemClose: _onItemClose,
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

  void _onLayoutChanged() {
    _syncRightDockTabPresentation();
  }

  void _syncRightDockTabPresentation() {
    if (_syncingRightTabs) {
      return;
    }
    _syncingRightTabs = true;
    try {
      var changed = false;
      for (final panelId in rightPanelIds) {
        final item = _layout.findDockingItem(panelId);
        if (item == null) {
          continue;
        }
        final grouped = _isGroupedRightItem(item);
        final expectedName = grouped ? '' : _rightPanelTitle(panelId);
        if (item.name != expectedName) {
          item.name = expectedName;
          changed = true;
        }
      }
      if (changed) {
        _layout.rebuild();
      }
    } finally {
      _syncingRightTabs = false;
    }
  }

  String _rightPanelTitle(EditorDockPanelId panelId) {
    switch (panelId) {
      case EditorDockPanelId.properties:
        return 'Properties';
      case EditorDockPanelId.media:
        return 'Media';
      case EditorDockPanelId.effects:
        return 'FX';
      default:
        return '';
    }
  }

  bool _isGroupedRightItem(DockingItem item) {
    final parent = item.parent;
    if (parent is! DockingTabs) {
      return false;
    }
    var rightCount = 0;
    parent.forEach((child) {
      if (child.id is EditorDockPanelId &&
          rightPanelIds.contains(child.id as EditorDockPanelId)) {
        rightCount++;
      }
    });
    return rightCount >= 2;
  }
}
