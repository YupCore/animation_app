import 'package:animation_app/features/editor_shell/application/editor_history_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_history_models.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';

void main() {
  test('perform undo redo and new edit maintain stacks', () async {
    final container = ProviderContainer();
    addTearDown(container.dispose);
    final values = <String>[];

    EditorHistoryCommand command(String label) {
      return CallbackHistoryCommand(
        label: label,
        undo: (_) => values.add('undo $label'),
        redo: (_) => values.add('redo $label'),
      );
    }

    final history = container.read(editorHistoryControllerProvider.notifier);
    await history.perform(command('A'));
    await history.perform(command('B'));

    expect(container.read(editorHistoryControllerProvider).undoLabel, 'B');
    expect(values, <String>['redo A', 'redo B']);

    await history.undo();
    expect(container.read(editorHistoryControllerProvider).undoLabel, 'A');
    expect(container.read(editorHistoryControllerProvider).redoLabel, 'B');

    await history.redo();
    expect(container.read(editorHistoryControllerProvider).undoLabel, 'B');
    expect(container.read(editorHistoryControllerProvider).redoStack, isEmpty);

    await history.undo();
    history.recordApplied(command('C'));
    expect(container.read(editorHistoryControllerProvider).undoLabel, 'C');
    expect(container.read(editorHistoryControllerProvider).redoStack, isEmpty);
  });

  test('limit trims oldest commands', () {
    final container = ProviderContainer();
    addTearDown(container.dispose);
    final history = container.read(editorHistoryControllerProvider.notifier);
    history.setLimit(2);

    for (final label in <String>['A', 'B', 'C']) {
      history.recordApplied(
        CallbackHistoryCommand(label: label, undo: (_) {}, redo: (_) {}),
      );
    }

    final state = container.read(editorHistoryControllerProvider);
    expect(state.undoStack.map((command) => command.label), <String>['B', 'C']);
  });

  test('replay guard prevents nested history recording', () async {
    final container = ProviderContainer();
    addTearDown(container.dispose);
    final history = container.read(editorHistoryControllerProvider.notifier);

    history.recordApplied(
      CallbackHistoryCommand(
        label: 'Outer',
        undo: (_) {
          history.recordApplied(
            CallbackHistoryCommand(label: 'Nested', undo: (_) {}, redo: (_) {}),
          );
        },
        redo: (_) {},
      ),
    );

    await history.undo();

    final state = container.read(editorHistoryControllerProvider);
    expect(state.undoStack, isEmpty);
    expect(state.redoStack.single.label, 'Outer');
  });

  test('failed undo preserves original stack', () async {
    final container = ProviderContainer();
    addTearDown(container.dispose);
    final history = container.read(editorHistoryControllerProvider.notifier);
    history.recordApplied(
      CallbackHistoryCommand(
        label: 'Broken',
        undo: (_) => throw StateError('nope'),
        redo: (_) {},
      ),
    );

    await history.undo();

    final state = container.read(editorHistoryControllerProvider);
    expect(state.undoLabel, 'Broken');
    expect(state.redoStack, isEmpty);
    expect(state.errorMessage, contains('Undo failed'));
  });
}
