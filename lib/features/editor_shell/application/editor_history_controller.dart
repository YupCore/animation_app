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
      return;
    }
    if (state.replaying) {
      await command.redo(ref);
      return;
    }

    state = state.copyWith(busy: true, errorMessage: () => null);
    try {
      await command.redo(ref);
      state = state.copyWith(
        undoStack: _pushLimited(state.undoStack, command),
        redoStack: const <EditorHistoryCommand>[],
        busy: false,
        errorMessage: () => null,
      );
    } catch (error) {
      state = state.copyWith(
        busy: false,
        errorMessage: () => 'Command failed: $error',
      );
      rethrow;
    }
  }

  void recordApplied(EditorHistoryCommand command) {
    if (command.isNoop || state.busy || state.replaying) {
      return;
    }
    state = state.copyWith(
      undoStack: _pushLimited(state.undoStack, command),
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
        undoStack: _trimToLimit([...undoStack, command], state.limit),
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
      undoStack: _trimToLimit(state.undoStack, bounded),
      redoStack: _trimToLimit(state.redoStack, bounded),
    );
  }

  List<EditorHistoryCommand> _pushLimited(
    List<EditorHistoryCommand> stack,
    EditorHistoryCommand command,
  ) {
    return _trimToLimit([...stack, command], state.limit);
  }

  List<EditorHistoryCommand> _trimToLimit(
    List<EditorHistoryCommand> stack,
    int limit,
  ) {
    final bounded = _boundedLimit(limit);
    if (stack.length <= bounded) {
      return List<EditorHistoryCommand>.unmodifiable(stack);
    }
    return List<EditorHistoryCommand>.unmodifiable(
      stack.skip(stack.length - bounded),
    );
  }

  int _boundedLimit(int limit) {
    return limit.clamp(
      EditorPreferences.minHistoryLimit,
      EditorPreferences.maxHistoryLimit,
    );
  }
}
