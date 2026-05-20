import 'dart:async';

import 'package:animation_app/features/editor_shell/application/active_editor_window_controller.dart';
import 'package:animation_app/features/editor_shell/application/hotkey_preferences_store.dart';
import 'package:animation_app/features/editor_shell/application/project_startup_controller.dart';
import 'package:animation_app/features/editor_shell/application/top_menu_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_dock_models.dart';
import 'package:animation_app/features/editor_shell/domain/hotkey_models.dart';
import 'package:animation_app/features/editor_shell/domain/top_menu_models.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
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

    final command = _commandFor(event);
    if (command == null) {
      return KeyEventResult.ignored;
    }
    if (event is KeyRepeatEvent && !_commandRepeats(command)) {
      return KeyEventResult.handled;
    }

    switch (command) {
      case HotkeyCommandId.quitEditor:
        unawaited(_ref.read(editorAppExitClientProvider).quitEditor());
      case HotkeyCommandId.saveProject:
        unawaited(
          _ref.read(topMenuControllerProvider).run(TopMenuActionId.saveProject),
        );
      case HotkeyCommandId.newComposition:
        _ref
            .read(projectStartupControllerProvider.notifier)
            .openCreateCompositionWindow();
      case HotkeyCommandId.projectSettings:
        unawaited(
          _ref
              .read(topMenuControllerProvider)
              .run(TopMenuActionId.projectSettings),
        );
      case HotkeyCommandId.newPaintLayer:
        unawaited(
          _ref.read(topMenuControllerProvider).run(TopMenuActionId.newLayer),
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
      case HotkeyCommandId.timelineDeleteLayer:
        if (!_timelineActive) {
          return KeyEventResult.ignored;
        }
        unawaited(
          _ref
              .read(timelinePanelControllerProvider.notifier)
              .deleteActiveLayer(),
        );
    }
    return KeyEventResult.handled;
  }

  bool get _timelineActive =>
      _ref.read(activeEditorWindowControllerProvider) ==
      EditorDockPanelId.timeline;

  HotkeyCommandId? _commandFor(KeyEvent event) {
    final bindings = _ref.read(editorHotkeyControllerProvider);
    for (final entry in bindings.entries) {
      if (entry.value.matches(event, HardwareKeyboard.instance)) {
        return entry.key;
      }
    }
    return null;
  }

  bool _commandRepeats(HotkeyCommandId command) {
    return switch (command) {
      HotkeyCommandId.timelineFrameLeft ||
      HotkeyCommandId.timelineFrameRight => true,
      _ => false,
    };
  }
}
