import 'dart:async';

import 'package:animation_app/features/editor_shell/domain/editor_preferences_models.dart';
import 'package:animation_app/features/editor_shell/domain/editor_history_models.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

final editorHistoryControllerProvider =
    NotifierProvider<EditorHistoryController, EditorHistoryState>(
      EditorHistoryController.new,
    );

class EditorHistoryController extends Notifier<EditorHistoryState> {
  @override
  EditorHistoryState build() {
    ref.listen<bool>(
      engineServiceProvider.select((state) => state.initialized),
      (previous, next) {
        if (previous == true && !next) {
          clear();
        }
      },
    );
    return EditorHistoryState.initial(
      limit: EditorPreferences.defaultHistoryLimit,
    );
  }

  Future<void> perform(EditorHistoryCommand command) async {
    if (command.isNoop || state.busy) {
      command.dispose(ref);
      return;
    }
    if (state.replaying) {
      try {
        await command.redo(ref);
      } finally {
        command.dispose(ref);
      }
      return;
    }

    state = state.copyWith(busy: true, errorMessage: () => null);
    try {
      await command.redo(ref);
      final oldRedoStack = state.redoStack;
      _disposeCommands(oldRedoStack);
      state = state.copyWith(
        undoStack: _pushLimited(state.undoStack, command, disposeDropped: true),
        redoStack: const <EditorHistoryCommand>[],
        busy: false,
        errorMessage: () => null,
      );
    } catch (error) {
      command.dispose(ref);
      state = state.copyWith(
        busy: false,
        errorMessage: () => 'Command failed: $error',
      );
      rethrow;
    }
  }

  void recordApplied(EditorHistoryCommand command) {
    if (command.isNoop || state.busy || state.replaying) {
      command.dispose(ref);
      return;
    }
    final oldRedoStack = state.redoStack;
    _disposeCommands(oldRedoStack);
    state = state.copyWith(
      undoStack: _pushLimited(state.undoStack, command, disposeDropped: true),
      redoStack: const <EditorHistoryCommand>[],
      errorMessage: () => null,
    );
  }

  Future<void> undo() async {
    if (!state.canUndo) {
      return;
    }
    final undoStack = state.undoStack;
    final redoStack = state.redoStack;
    final command = state.undoStack.last;
    state = state.copyWith(
      busy: true,
      replaying: true,
      errorMessage: () => null,
    );
    try {
      await command.undo(ref);
      state = state.copyWith(
        undoStack: List<EditorHistoryCommand>.unmodifiable(
          undoStack.take(undoStack.length - 1),
        ),
        redoStack: List<EditorHistoryCommand>.unmodifiable([
          ...redoStack,
          command,
        ]),
        busy: false,
        replaying: false,
        errorMessage: () => null,
      );
    } catch (error) {
      state = state.copyWith(
        busy: false,
        replaying: false,
        errorMessage: () => 'Undo failed: $error',
      );
    }
  }

  Future<void> redo() async {
    if (!state.canRedo) {
      return;
    }
    final undoStack = state.undoStack;
    final redoStack = state.redoStack;
    final command = state.redoStack.last;
    state = state.copyWith(
      busy: true,
      replaying: true,
      errorMessage: () => null,
    );
    try {
      await command.redo(ref);
      state = state.copyWith(
        undoStack: _trimToLimit(
          [...undoStack, command],
          state.limit,
          disposeDropped: true,
        ),
        redoStack: List<EditorHistoryCommand>.unmodifiable(
          redoStack.take(redoStack.length - 1),
        ),
        busy: false,
        replaying: false,
        errorMessage: () => null,
      );
    } catch (error) {
      state = state.copyWith(
        busy: false,
        replaying: false,
        errorMessage: () => 'Redo failed: $error',
      );
    }
  }

  void clear() {
    if (state.undoStack.isEmpty &&
        state.redoStack.isEmpty &&
        state.errorMessage == null) {
      return;
    }
    _disposeCommands(state.undoStack);
    _disposeCommands(state.redoStack);
    state = state.copyWith(
      undoStack: const <EditorHistoryCommand>[],
      redoStack: const <EditorHistoryCommand>[],
      busy: false,
      replaying: false,
      errorMessage: () => null,
    );
  }

  void setLimit(int limit) {
    final bounded = _boundedLimit(limit);
    if (state.limit == bounded &&
        state.undoStack.length <= bounded &&
        state.redoStack.length <= bounded) {
      return;
    }
    state = state.copyWith(
      limit: bounded,
      undoStack: _trimToLimit(state.undoStack, bounded, disposeDropped: true),
      redoStack: _trimToLimit(state.redoStack, bounded, disposeDropped: true),
    );
  }

  List<EditorHistoryCommand> _pushLimited(
    List<EditorHistoryCommand> stack,
    EditorHistoryCommand command, {
    bool disposeDropped = false,
  }) {
    return _trimToLimit(
      [...stack, command],
      state.limit,
      disposeDropped: disposeDropped,
    );
  }

  List<EditorHistoryCommand> _trimToLimit(
    List<EditorHistoryCommand> stack,
    int limit, {
    bool disposeDropped = false,
  }) {
    final bounded = _boundedLimit(limit);
    if (stack.length <= bounded) {
      return List<EditorHistoryCommand>.unmodifiable(stack);
    }
    final dropCount = stack.length - bounded;
    if (disposeDropped) {
      _disposeCommands(stack.take(dropCount));
    }
    return List<EditorHistoryCommand>.unmodifiable(stack.skip(dropCount));
  }

  void _disposeCommands(Iterable<EditorHistoryCommand> commands) {
    for (final command in commands) {
      command.dispose(ref);
    }
  }

  int _boundedLimit(int limit) {
    return limit.clamp(
      EditorPreferences.minHistoryLimit,
      EditorPreferences.maxHistoryLimit,
    );
  }
}
