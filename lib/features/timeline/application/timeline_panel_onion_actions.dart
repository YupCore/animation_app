part of 'timeline_panel_controller.dart';

// Extension methods on a Riverpod Notifier subclass are semantically the same
// as instance methods, but the analyzer still treats them as external and
// reports the protected/visibleForTesting members. The warnings are noise
// here; the extension can only be applied to TimelinePanelController.
// ignore_for_file: invalid_use_of_protected_member, invalid_use_of_visible_for_testing_member

extension TimelinePanelOnionActions on TimelinePanelController {
  // Called by onion settings window opener (timeline area / right panel). Keep provider facade stable.
  void openOnionSkinSettingsWindow() {
    state = state.copyWith(
      onionSettingsOpen: true,
      onionSettingsRequestId: state.onionSettingsRequestId + 1,
      errorMessage: () => null,
    );
  }

  // Called by onion settings window. Keep provider facade stable.
  void closeOnionSkinSettingsWindow() {
    if (!state.onionSettingsOpen) {
      return;
    }
    state = state.copyWith(onionSettingsOpen: false);
  }

  // Called by onion settings window. Keep provider facade stable.
  Future<void> setOnionSkinEnabled(bool enabled) {
    return _setOnionSkinSettings(enabled: enabled);
  }

  // Called by onion settings window. Keep provider facade stable.
  Future<void> setOnionSkinPreviousCount(int previousCount) {
    return _setOnionSkinSettings(previousCount: previousCount);
  }

  // Called by onion settings window. Keep provider facade stable.
  Future<void> setOnionSkinNextCount(int nextCount) {
    return _setOnionSkinSettings(nextCount: nextCount);
  }

  // Called by onion settings window. Keep provider facade stable.
  Future<void> setOnionSkinSampling(EngineOnionSkinSampling sampling) {
    return _setOnionSkinSettings(sampling: sampling);
  }

  // Called by onion settings window apply. Keep provider facade stable.
  Future<void> applyOnionSkinSettings(
    EngineOnionSkinSettingsSnapshot settings,
  ) {
    return _setOnionSkinSettings(
      enabled: settings.enabled,
      previousCount: settings.previousCount,
      nextCount: settings.nextCount,
      colorMode: settings.colorMode,
      opacityLevelsEnabled: settings.opacityLevelsEnabled,
      opacityStart: settings.opacityStart,
      opacityStep: settings.opacityStep,
      previousTintRgba: settings.previousTintRgba,
      nextTintRgba: settings.nextTintRgba,
      sampling: settings.sampling,
    );
  }

  Future<void> _setOnionSkinSettings({
    bool? enabled,
    int? previousCount,
    int? nextCount,
    EngineOnionSkinColorMode? colorMode,
    bool? opacityLevelsEnabled,
    double? opacityStart,
    double? opacityStep,
    List<double>? previousTintRgba,
    List<double>? nextTintRgba,
    EngineOnionSkinSampling? sampling,
  }) async {
    final compositionId = state.activeCompositionId;
    if (compositionId == null || compositionId <= 0) {
      return;
    }
    final current = state.onionSkin;
    final next = resolveTimelineOnionSkinSettings(
      current: current,
      enabled: enabled,
      previousCount: previousCount,
      nextCount: nextCount,
      colorMode: colorMode,
      opacityLevelsEnabled: opacityLevelsEnabled,
      opacityStart: opacityStart,
      opacityStep: opacityStep,
      previousTintRgba: previousTintRgba,
      nextTintRgba: nextTintRgba,
      sampling: sampling,
    );
    await ref
        .read(editorHistoryControllerProvider.notifier)
        .perform(
          ValueChangeHistoryCommand<EngineOnionSkinSettingsSnapshot>(
            label: 'Onion Skin Settings',
            before: current,
            after: next,
            apply: (ref, value) => ref
                .read(timelinePanelControllerProvider.notifier)
                .applyOnionSkinSettingsSnapshot(
                  compositionId: compositionId,
                  settings: value,
                ),
          ),
        );
  }

  Future<void> applyOnionSkinSettingsSnapshot({
    required int compositionId,
    required EngineOnionSkinSettingsSnapshot settings,
  }) async {
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .setOnionSkinSettings(
            compositionId: compositionId,
            enabled: settings.enabled,
            previousCount: settings.previousCount,
            nextCount: settings.nextCount,
            colorMode: settings.colorMode,
            opacityLevelsEnabled: settings.opacityLevelsEnabled,
            opacityStart: settings.opacityStart,
            opacityStep: settings.opacityStep,
            previousTintRgba: settings.previousTintRgba,
            nextTintRgba: settings.nextTintRgba,
            sampling: settings.sampling,
          );
    } catch (error) {
      state = state.copyWith(
        errorMessage: () => 'Onion skin command failed: $error',
      );
      return;
    }

    state = state.copyWith(onionSkin: settings, errorMessage: () => null);

    try {
      await _refreshTimelineOnly(compositionId);
    } catch (error) {
      state = state.copyWith(
        errorMessage: () =>
            'Timeline refresh failed after onion skin command: $error',
      );
    }
  }
}
