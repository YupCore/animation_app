import 'dart:async';

import 'package:animation_app/features/editor_shell/application/active_editor_window_controller.dart';
import 'package:animation_app/features/editor_shell/application/editor_tool_coordinator.dart';
import 'package:animation_app/features/editor_shell/application/hotkey_preferences_store.dart';
import 'package:animation_app/features/editor_shell/application/project_startup_controller.dart';
import 'package:animation_app/features/editor_shell/application/top_menu_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_dock_models.dart';
import 'package:animation_app/features/editor_shell/domain/hotkey_models.dart';
import 'package:animation_app/features/editor_shell/domain/top_menu_models.dart';
import 'package:animation_app/features/right_panel/application/right_panel_brush_controller.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/toolbar/application/toolbar_controller.dart';
import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/features/viewport/domain/viewport_transform_tool.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

final hotkeyPreferencesStoreProvider = Provider<HotkeyPreferencesStore>(
  (ref) => const HotkeyPreferencesStore(),
);

final editorAppExitClientProvider = Provider<EditorAppExitClient>(
  (ref) => const SystemEditorAppExitClient(),
);

final editorHotkeyControllerProvider =
    NotifierProvider<
      EditorHotkeyController,
      Map<HotkeyCommandId, HotkeyBinding>
    >(EditorHotkeyController.new);

final editorHotkeyDispatcherProvider = Provider<EditorHotkeyDispatcher>(
  EditorHotkeyDispatcher.new,
);

abstract class EditorAppExitClient {
  const EditorAppExitClient();

  Future<void> quitEditor();
}

class SystemEditorAppExitClient extends EditorAppExitClient {
  const SystemEditorAppExitClient();

  @override
  Future<void> quitEditor() => SystemNavigator.pop();
}

class EditorHotkeyController
    extends Notifier<Map<HotkeyCommandId, HotkeyBinding>> {
  bool _loaded = false;

  @override
  Map<HotkeyCommandId, HotkeyBinding> build() => defaultHotkeyBindings;

  Future<void> loadOverrides() async {
    if (_loaded) {
      return;
    }
    _loaded = true;
    final overrides = await ref
        .read(hotkeyPreferencesStoreProvider)
        .loadOverrides();
    if (overrides.isEmpty) {
      return;
    }
    state = mergeHotkeyBindings(overrides);
  }
}

class EditorHotkeyDispatcher {
  const EditorHotkeyDispatcher(this._ref);

  final Ref _ref;

  KeyEventResult handle(KeyEvent event) {
    if (event is! KeyDownEvent && event is! KeyRepeatEvent) {
      return KeyEventResult.ignored;
    }
    if (editorPrimaryFocusIsTextInput()) {
      return KeyEventResult.ignored;
    }

    var matched = false;
    for (final command in _commandsFor(event)) {
      matched = true;
      if (event is KeyRepeatEvent && !_commandRepeats(command)) {
        return KeyEventResult.handled;
      }
      final result = _dispatch(command);
      if (result == KeyEventResult.handled) {
        return result;
      }
    }
    return matched ? KeyEventResult.handled : KeyEventResult.ignored;
  }

  KeyEventResult _dispatch(HotkeyCommandId command) {
    switch (command) {
      case HotkeyCommandId.undo:
        unawaited(
          _ref.read(topMenuControllerProvider).run(TopMenuActionId.undo),
        );
      case HotkeyCommandId.redo:
        unawaited(
          _ref.read(topMenuControllerProvider).run(TopMenuActionId.redo),
        );
      case HotkeyCommandId.quitEditor:
        unawaited(_ref.read(editorAppExitClientProvider).quitEditor());
      case HotkeyCommandId.newProject:
        unawaited(
          _ref.read(topMenuControllerProvider).run(TopMenuActionId.newProject),
        );
      case HotkeyCommandId.openProject:
        unawaited(
          _ref.read(topMenuControllerProvider).run(TopMenuActionId.openProject),
        );
      case HotkeyCommandId.saveProject:
        unawaited(
          _ref.read(topMenuControllerProvider).run(TopMenuActionId.saveProject),
        );
      case HotkeyCommandId.saveProjectAs:
        unawaited(
          _ref
              .read(topMenuControllerProvider)
              .run(TopMenuActionId.saveProjectAs),
        );
      case HotkeyCommandId.newComposition:
        _ref
            .read(projectStartupControllerProvider.notifier)
            .openCreateCompositionWindow();
      case HotkeyCommandId.compositionSettings:
        unawaited(
          _ref
              .read(topMenuControllerProvider)
              .run(TopMenuActionId.compositionSettings),
        );
      case HotkeyCommandId.newPaintLayer:
        unawaited(
          _ref.read(topMenuControllerProvider).run(TopMenuActionId.newLayer),
        );
      case HotkeyCommandId.timelineTogglePlayback:
        if (!_timelineActive && !_viewportActive) {
          return KeyEventResult.ignored;
        }
        _ref.read(timelinePanelControllerProvider.notifier).togglePlayback();
      case HotkeyCommandId.timelineRevealAnimatedProperties:
        if (!_timelineActive) {
          return KeyEventResult.ignored;
        }
        _ref
            .read(timelinePanelControllerProvider.notifier)
            .revealAnimatedPropertiesForActiveLayer();
      case HotkeyCommandId.timelinePreviousKeyframe:
        if (!_timelineActive) {
          return KeyEventResult.ignored;
        }
        unawaited(
          _ref
              .read(timelinePanelControllerProvider.notifier)
              .jumpToPreviousKeyframe(),
        );
      case HotkeyCommandId.timelineNextKeyframe:
        if (!_timelineActive) {
          return KeyEventResult.ignored;
        }
        unawaited(
          _ref
              .read(timelinePanelControllerProvider.notifier)
              .jumpToNextKeyframe(),
        );
      case HotkeyCommandId.selectToolSelection:
        unawaited(_selectTool(ToolId.cursor));
      case HotkeyCommandId.selectToolTransform:
        unawaited(_selectTool(ToolId.transform));
      case HotkeyCommandId.selectToolCrop:
        unawaited(_selectTool(ToolId.crop));
      case HotkeyCommandId.selectToolBrush:
        unawaited(_selectTool(ToolId.brush));
      case HotkeyCommandId.selectToolPen:
        if (_transformToolActive) {
          return KeyEventResult.ignored;
        }
        unawaited(_selectTool(ToolId.penTool));
      case HotkeyCommandId.selectToolEraser:
        unawaited(_selectTool(ToolId.eraser));
      case HotkeyCommandId.selectToolColorPicker:
        unawaited(_selectTool(ToolId.colorPicker));
      case HotkeyCommandId.selectToolPaintBucket:
        unawaited(_selectTool(ToolId.paintBucket));
      case HotkeyCommandId.selectToolShape:
        unawaited(_selectTool(ToolId.shapeRect));
      case HotkeyCommandId.selectToolText:
        unawaited(_selectTool(ToolId.textLetter));
      case HotkeyCommandId.selectToolLasso:
        unawaited(_selectTool(ToolId.lasso));
      case HotkeyCommandId.selectToolHand:
        unawaited(_selectTool(ToolId.handMovingRight));
      case HotkeyCommandId.selectToolZoom:
        unawaited(_selectTool(ToolId.magnifyingGlass));
      case HotkeyCommandId.transformModeRect:
        if (!_transformToolActive) {
          return KeyEventResult.ignored;
        }
        _ref
            .read(viewportPanelControllerProvider.notifier)
            .setTransformMode(ViewportTransformMode.rect);
      case HotkeyCommandId.transformModeTranslate:
        if (!_transformToolActive) {
          return KeyEventResult.ignored;
        }
        _ref
            .read(viewportPanelControllerProvider.notifier)
            .setTransformMode(ViewportTransformMode.translate);
      case HotkeyCommandId.transformModeRotate:
        if (!_transformToolActive) {
          return KeyEventResult.ignored;
        }
        _ref
            .read(viewportPanelControllerProvider.notifier)
            .setTransformMode(ViewportTransformMode.rotate);
      case HotkeyCommandId.transformModeScale:
        if (!_transformToolActive) {
          return KeyEventResult.ignored;
        }
        _ref
            .read(viewportPanelControllerProvider.notifier)
            .setTransformMode(ViewportTransformMode.scale);
      case HotkeyCommandId.transformBoundsSource:
        if (!_transformToolActive) {
          return KeyEventResult.ignored;
        }
        _ref
            .read(viewportPanelControllerProvider.notifier)
            .setTransformBoundsPolicy(
              ViewportTransformBoundsPolicy.sourceBounds,
            );
      case HotkeyCommandId.transformBoundsContent:
        if (!_transformToolActive) {
          return KeyEventResult.ignored;
        }
        _ref
            .read(viewportPanelControllerProvider.notifier)
            .setTransformBoundsPolicy(
              ViewportTransformBoundsPolicy.contentBounds,
            );
      case HotkeyCommandId.transformModeCycle:
        if (!_transformToolActive) {
          return KeyEventResult.ignored;
        }
        _ref
            .read(viewportPanelControllerProvider.notifier)
            .cycleTransformMode();
      case HotkeyCommandId.transformPivotCompensationToggle:
        if (!_transformToolActive) {
          return KeyEventResult.ignored;
        }
        _ref
            .read(viewportPanelControllerProvider.notifier)
            .toggleTransformPivotCompensation();
      case HotkeyCommandId.viewportZoomFit:
        if (!_viewportActive) {
          return KeyEventResult.ignored;
        }
        _ref.read(viewportPanelControllerProvider.notifier).resetView();
      case HotkeyCommandId.viewportZoomActualSize:
        if (!_viewportActive) {
          return KeyEventResult.ignored;
        }
        _ref.read(viewportPanelControllerProvider.notifier).setActualSize();
      case HotkeyCommandId.viewportZoomIn:
        if (!_viewportActive) {
          return KeyEventResult.ignored;
        }
        _ref
            .read(viewportPanelControllerProvider.notifier)
            .zoomAtViewportCenter(1.18);
      case HotkeyCommandId.viewportZoomOut:
        if (!_viewportActive) {
          return KeyEventResult.ignored;
        }
        _ref
            .read(viewportPanelControllerProvider.notifier)
            .zoomAtViewportCenter(1 / 1.18);
      case HotkeyCommandId.brushSizeDown:
        if (!_viewportActive) {
          return KeyEventResult.ignored;
        }
        unawaited(
          _ref.read(rightPanelBrushControllerProvider.notifier).stepSize(-1),
        );
      case HotkeyCommandId.brushSizeUp:
        if (!_viewportActive) {
          return KeyEventResult.ignored;
        }
        unawaited(
          _ref.read(rightPanelBrushControllerProvider.notifier).stepSize(1),
        );
      case HotkeyCommandId.brushHardnessDown:
        if (!_viewportActive) {
          return KeyEventResult.ignored;
        }
        unawaited(
          _ref
              .read(rightPanelBrushControllerProvider.notifier)
              .stepHardness(-1),
        );
      case HotkeyCommandId.brushHardnessUp:
        if (!_viewportActive) {
          return KeyEventResult.ignored;
        }
        unawaited(
          _ref.read(rightPanelBrushControllerProvider.notifier).stepHardness(1),
        );
      case HotkeyCommandId.brushOpacityDown:
        if (!_viewportActive) {
          return KeyEventResult.ignored;
        }
        unawaited(
          _ref.read(rightPanelBrushControllerProvider.notifier).stepOpacity(-1),
        );
      case HotkeyCommandId.brushOpacityUp:
        if (!_viewportActive) {
          return KeyEventResult.ignored;
        }
        unawaited(
          _ref.read(rightPanelBrushControllerProvider.notifier).stepOpacity(1),
        );
      case HotkeyCommandId.timelineFrameLeft:
        if (!_timelineActive) {
          return KeyEventResult.ignored;
        }
        unawaited(
          _ref
              .read(timelinePanelControllerProvider.notifier)
              .stepActiveFrame(-1),
        );
      case HotkeyCommandId.timelineFrameRight:
        if (!_timelineActive) {
          return KeyEventResult.ignored;
        }
        unawaited(
          _ref
              .read(timelinePanelControllerProvider.notifier)
              .stepActiveFrame(1),
        );
      case HotkeyCommandId.timelineLayerUp:
        if (!_timelineActive) {
          return KeyEventResult.ignored;
        }
        unawaited(
          _ref
              .read(timelinePanelControllerProvider.notifier)
              .moveActiveLayerVisual(-1),
        );
      case HotkeyCommandId.timelineLayerDown:
        if (!_timelineActive) {
          return KeyEventResult.ignored;
        }
        unawaited(
          _ref
              .read(timelinePanelControllerProvider.notifier)
              .moveActiveLayerVisual(1),
        );
      case HotkeyCommandId.timelineCreateBlankCel:
        if (!_timelineActive) {
          return KeyEventResult.ignored;
        }
        unawaited(
          _ref
              .read(timelinePanelControllerProvider.notifier)
              .createBlankFrameAtActiveFrame(),
        );
      case HotkeyCommandId.timelineCopyCels:
        if (!_timelineActive) {
          return KeyEventResult.ignored;
        }
        unawaited(
          _ref
              .read(timelinePanelControllerProvider.notifier)
              .copySelectedCels(),
        );
      case HotkeyCommandId.timelinePasteCels:
        if (!_timelineActive) {
          return KeyEventResult.ignored;
        }
        unawaited(
          _ref
              .read(timelinePanelControllerProvider.notifier)
              .pasteCelsAtActiveFrame(),
        );
      case HotkeyCommandId.timelineDeleteSelection:
        if (!_timelineActive) {
          return KeyEventResult.ignored;
        }
        unawaited(
          _ref.read(timelinePanelControllerProvider.notifier).deleteSelection(),
        );
      case HotkeyCommandId.timelineToggleLayerVisibility:
        unawaited(
          _ref
              .read(timelinePanelControllerProvider.notifier)
              .toggleActiveLayerVisibility(),
        );
      case HotkeyCommandId.timelinePrecomposeSelected:
        if (!_timelineActive) {
          return KeyEventResult.ignored;
        }
        _ref
            .read(timelinePanelControllerProvider.notifier)
            .openPrecomposeDialog();
      case HotkeyCommandId.toggleToolsPanel:
        unawaited(
          _ref
              .read(topMenuControllerProvider)
              .run(TopMenuActionId.toggleToolsPanel),
        );
      case HotkeyCommandId.toggleViewportPanel:
        unawaited(
          _ref
              .read(topMenuControllerProvider)
              .run(TopMenuActionId.toggleViewportPanel),
        );
      case HotkeyCommandId.toggleTimelinePanel:
        unawaited(
          _ref
              .read(topMenuControllerProvider)
              .run(TopMenuActionId.toggleTimelinePanel),
        );
      case HotkeyCommandId.togglePropertiesPanel:
        unawaited(
          _ref
              .read(topMenuControllerProvider)
              .run(TopMenuActionId.togglePropertiesPanel),
        );
      case HotkeyCommandId.toggleMediaPanel:
        unawaited(
          _ref
              .read(topMenuControllerProvider)
              .run(TopMenuActionId.toggleMediaPanel),
        );
      case HotkeyCommandId.toggleEffectsPanel:
        unawaited(
          _ref
              .read(topMenuControllerProvider)
              .run(TopMenuActionId.toggleEffectsPanel),
        );
      case HotkeyCommandId.resetLayout:
        unawaited(
          _ref.read(topMenuControllerProvider).run(TopMenuActionId.resetLayout),
        );
      case HotkeyCommandId.reloadShaders:
        unawaited(
          _ref.read(engineServiceProvider.notifier).reloadShaders(),
        );
    }
    return KeyEventResult.handled;
  }

  bool get _timelineActive =>
      _ref.read(activeEditorWindowControllerProvider) ==
      EditorDockPanelId.timeline;

  bool get _viewportActive =>
      _ref.read(activeEditorWindowControllerProvider) ==
      EditorDockPanelId.viewport;

  bool get _transformToolActive {
    if (!_viewportActive) {
      return false;
    }
    return _ref.read(
      toolbarControllerProvider.select(
        (state) => state.selectedTool == ToolId.transform,
      ),
    );
  }

  Future<void> _selectTool(ToolId tool) {
    return _ref.read(editorToolCoordinatorProvider).selectTool(tool);
  }

  Iterable<HotkeyCommandId> _commandsFor(KeyEvent event) sync* {
    final bindings = _ref.read(editorHotkeyControllerProvider);
    for (final entry in bindings.entries) {
      if (entry.value.matches(event, HardwareKeyboard.instance)) {
        yield entry.key;
      }
    }
  }

  bool _commandRepeats(HotkeyCommandId command) {
    return switch (command) {
      HotkeyCommandId.timelineFrameLeft ||
      HotkeyCommandId.timelineFrameRight ||
      HotkeyCommandId.viewportZoomIn ||
      HotkeyCommandId.viewportZoomOut ||
      HotkeyCommandId.brushSizeDown ||
      HotkeyCommandId.brushSizeUp ||
      HotkeyCommandId.brushHardnessDown ||
      HotkeyCommandId.brushHardnessUp ||
      HotkeyCommandId.brushOpacityDown ||
      HotkeyCommandId.brushOpacityUp => true,
      _ => false,
    };
  }
}

bool editorPrimaryFocusIsTextInput() {
  final context = FocusManager.instance.primaryFocus?.context;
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
  if (foundEditableAncestor) {
    return true;
  }

  return false;
}

bool _contextIsEditableText(BuildContext context) =>
    context.widget is EditableText;
