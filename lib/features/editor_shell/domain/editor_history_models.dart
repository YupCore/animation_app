import 'dart:async';

import 'package:flutter_riverpod/flutter_riverpod.dart';

typedef EditorHistoryAction = FutureOr<void> Function(Ref ref);
typedef EditorHistoryDisposeAction = void Function(Ref ref);
typedef EditorHistoryValueApply<T> = FutureOr<void> Function(Ref ref, T value);

abstract class EditorHistoryCommand {
  const EditorHistoryCommand();

  String get label;

  bool get isNoop => false;

  FutureOr<void> undo(Ref ref);

  FutureOr<void> redo(Ref ref);

  void dispose(Ref ref) {}
}

class CallbackHistoryCommand extends EditorHistoryCommand {
  const CallbackHistoryCommand({
    required this.label,
    required EditorHistoryAction undo,
    required EditorHistoryAction redo,
    EditorHistoryDisposeAction? dispose,
    bool isNoop = false,
  }) : _undo = undo,
       _redo = redo,
       _dispose = dispose,
       _isNoop = isNoop;

  @override
  final String label;
  final EditorHistoryAction _undo;
  final EditorHistoryAction _redo;
  final EditorHistoryDisposeAction? _dispose;
  final bool _isNoop;

  @override
  bool get isNoop => _isNoop;

  @override
  FutureOr<void> undo(Ref ref) => _undo(ref);

  @override
  FutureOr<void> redo(Ref ref) => _redo(ref);

  @override
  void dispose(Ref ref) => _dispose?.call(ref);
}

class ValueChangeHistoryCommand<T> extends EditorHistoryCommand {
  const ValueChangeHistoryCommand({
    required this.label,
    required this.before,
    required this.after,
    required EditorHistoryValueApply<T> apply,
  }) : _apply = apply;

  @override
  final String label;
  final T before;
  final T after;
  final EditorHistoryValueApply<T> _apply;

  @override
  bool get isNoop => before == after;

  @override
  FutureOr<void> undo(Ref ref) => _apply(ref, before);

  @override
  FutureOr<void> redo(Ref ref) => _apply(ref, after);
}

class CompositeHistoryCommand extends EditorHistoryCommand {
  const CompositeHistoryCommand({required this.label, required this.commands});

  @override
  final String label;
  final List<EditorHistoryCommand> commands;

  @override
  bool get isNoop => commands.every((command) => command.isNoop);

  @override
  Future<void> undo(Ref ref) async {
    for (final command in commands.reversed) {
      if (!command.isNoop) {
        await command.undo(ref);
      }
    }
  }

  @override
  Future<void> redo(Ref ref) async {
    for (final command in commands) {
      if (!command.isNoop) {
        await command.redo(ref);
      }
    }
  }

  @override
  void dispose(Ref ref) {
    for (final command in commands) {
      command.dispose(ref);
    }
  }
}

class EditorHistoryState {
  const EditorHistoryState({
    required this.undoStack,
    required this.redoStack,
    required this.limit,
    this.busy = false,
    this.replaying = false,
    this.errorMessage,
  });

  factory EditorHistoryState.initial({required int limit}) =>
      EditorHistoryState(
        undoStack: const <EditorHistoryCommand>[],
        redoStack: const <EditorHistoryCommand>[],
        limit: limit,
      );

  final List<EditorHistoryCommand> undoStack;
  final List<EditorHistoryCommand> redoStack;
  final int limit;
  final bool busy;
  final bool replaying;
  final String? errorMessage;

  bool get canUndo => !busy && undoStack.isNotEmpty;
  bool get canRedo => !busy && redoStack.isNotEmpty;
  String? get undoLabel => undoStack.isEmpty ? null : undoStack.last.label;
  String? get redoLabel => redoStack.isEmpty ? null : redoStack.last.label;

  EditorHistoryState copyWith({
    List<EditorHistoryCommand>? undoStack,
    List<EditorHistoryCommand>? redoStack,
    int? limit,
    bool? busy,
    bool? replaying,
    String? Function()? errorMessage,
  }) {
    return EditorHistoryState(
      undoStack: undoStack ?? this.undoStack,
      redoStack: redoStack ?? this.redoStack,
      limit: limit ?? this.limit,
      busy: busy ?? this.busy,
      replaying: replaying ?? this.replaying,
      errorMessage: errorMessage != null ? errorMessage() : this.errorMessage,
    );
  }
}
