import 'dart:async';

import 'package:animation_app/features/editor_shell/application/editor_history_controller.dart';
import 'package:animation_app/features/editor_shell/application/editor_preferences_store.dart';
import 'package:animation_app/features/editor_shell/domain/editor_preferences_models.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'editor_preferences_controller.g.dart';

@Riverpod(keepAlive: true)
class EditorPreferencesController extends _$EditorPreferencesController {
  @override
  Future<EditorPreferencesState> build() async {
    ref.listen<bool>(
      engineServiceProvider.select((state) => state.initialized),
      (previous, next) {
        if (!next) {
          return;
        }
        final current = _currentState()?.preferences;
        if (current != null) {
          _syncPreviewFrameDropPolicy(current.allowPreviewFrameDropping);
        }
      },
    );
    final preferences = await ref
        .watch(editorPreferencesStoreProvider)
        .loadPreferences();
    ref
        .read(editorHistoryControllerProvider.notifier)
        .setLimit(preferences.historyLimit);
    _syncPreviewFrameDropPolicy(preferences.allowPreviewFrameDropping);
    return EditorPreferencesState(preferences: preferences);
  }

  void openPreferencesWindow() {
    final current =
        _currentState() ??
        EditorPreferencesState(preferences: EditorPreferences.defaults());
    state = AsyncData(
      current.copyWith(
        preferencesWindowOpen: true,
        preferencesWindowRequestId: current.preferencesWindowRequestId + 1,
        errorMessage: () => null,
      ),
    );
  }

  void closePreferencesWindow() {
    final current = _currentState();
    if (current == null || current.busy) {
      return;
    }
    state = AsyncData(
      current.copyWith(preferencesWindowOpen: false, errorMessage: () => null),
    );
  }

  Future<void> savePreferences(
    EditorPreferences preferences, {
    bool closeWindow = true,
  }) async {
    final current =
        _currentState() ??
        EditorPreferencesState(preferences: EditorPreferences.defaults());
    state = AsyncData(current.copyWith(busy: true, errorMessage: () => null));
    try {
      await ref
          .read(editorPreferencesStoreProvider)
          .savePreferences(preferences);
      ref
          .read(editorHistoryControllerProvider.notifier)
          .setLimit(preferences.historyLimit);
      _syncPreviewFrameDropPolicy(preferences.allowPreviewFrameDropping);
      state = AsyncData(
        current.copyWith(
          preferences: preferences,
          preferencesWindowOpen: closeWindow
              ? false
              : current.preferencesWindowOpen,
          busy: false,
          errorMessage: () => null,
        ),
      );
    } catch (error) {
      state = AsyncData(
        current.copyWith(busy: false, errorMessage: () => error.toString()),
      );
      rethrow;
    }
  }

  Future<void> setPreviewFrameDroppingAllowed(bool allowFrameDropping) async {
    final current =
        _currentState() ??
        EditorPreferencesState(preferences: EditorPreferences.defaults());
    if (current.preferences.allowPreviewFrameDropping == allowFrameDropping) {
      _syncPreviewFrameDropPolicy(allowFrameDropping);
      return;
    }
    await savePreferences(
      current.preferences.copyWith(
        allowPreviewFrameDropping: allowFrameDropping,
      ),
      closeWindow: false,
    );
  }

  EditorPreferencesState? _currentState() {
    return state.when(
      data: (value) => value,
      error: (_, _) => null,
      loading: () => null,
    );
  }

  void _syncPreviewFrameDropPolicy(bool allowFrameDropping) {
    unawaited(
      ref
          .read(engineServiceProvider.notifier)
          .setPreviewFrameDropPolicy(allowFrameDrop: allowFrameDropping)
          .catchError((Object _) {}),
    );
  }
}

final editorPreferencesValueProvider = Provider<EditorPreferences>((ref) {
  return ref
      .watch(editorPreferencesControllerProvider)
      .when(
        data: (state) => state.preferences,
        error: (_, _) => EditorPreferences.defaults(),
        loading: () => EditorPreferences.defaults(),
      );
});
