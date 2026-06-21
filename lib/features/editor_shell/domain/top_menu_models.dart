class TopMenuGroup {
  const TopMenuGroup({required this.label, required this.items});

  final String label;
  final List<TopMenuItem> items;
}

class TopMenuItem {
  const TopMenuItem({
    this.action,
    this.label,
    this.shortcut,
    this.children = const <TopMenuItem>[],
    this.enabled = true,
    this.divider = false,
  });

  final TopMenuActionId? action;
  final String? label;
  final String? shortcut;
  final List<TopMenuItem> children;
  final bool enabled;
  final bool divider;

  bool get hasChildren => children.isNotEmpty;
}

enum TopMenuActionId {
  undo,
  redo,
  recheckHardwareCapabilities,
  newProject,
  openProject,
  saveProject,
  saveProjectAs,
  importMediaFile,
  importMediaFolder,
  importMediaSequence,
  preferences,
  compositionSettings,
  newComposition,
  newLayer,
  newAdjustmentLayer,
  toggleToolsPanel,
  toggleViewportPanel,
  toggleTimelinePanel,
  togglePropertiesPanel,
  toggleMediaPanel,
  toggleEffectsPanel,
  resetLayout,
}

bool isTopMenuActionEnabled(
  TopMenuActionId action, {
  required bool engineInitialized,
  required bool projectReady,
  required bool hasActiveComposition,
  bool canUndo = false,
  bool canRedo = false,
  bool hardwareProbeBusy = false,
}) {
  switch (action) {
    case TopMenuActionId.undo:
      return canUndo;
    case TopMenuActionId.redo:
      return canRedo;
    case TopMenuActionId.recheckHardwareCapabilities:
      return engineInitialized && !hardwareProbeBusy;
    case TopMenuActionId.newProject:
    case TopMenuActionId.openProject:
      return engineInitialized;
    case TopMenuActionId.saveProject:
    case TopMenuActionId.saveProjectAs:
    case TopMenuActionId.importMediaFile:
    case TopMenuActionId.importMediaFolder:
    case TopMenuActionId.importMediaSequence:
    case TopMenuActionId.compositionSettings:
    case TopMenuActionId.newComposition:
      return engineInitialized && projectReady;
    case TopMenuActionId.preferences:
      return true;
    case TopMenuActionId.newLayer:
    case TopMenuActionId.newAdjustmentLayer:
      return engineInitialized && projectReady && hasActiveComposition;
    case TopMenuActionId.toggleToolsPanel:
    case TopMenuActionId.toggleViewportPanel:
    case TopMenuActionId.toggleTimelinePanel:
    case TopMenuActionId.togglePropertiesPanel:
    case TopMenuActionId.toggleMediaPanel:
    case TopMenuActionId.toggleEffectsPanel:
    case TopMenuActionId.resetLayout:
      return true;
  }
}

List<TopMenuGroup> buildTopMenuGroups({
  required bool engineInitialized,
  required bool projectReady,
  required bool hasActiveComposition,
  bool canUndo = false,
  bool canRedo = false,
  bool hardwareProbeBusy = false,
}) {
  return [
    TopMenuGroup(
      label: 'File',
      items: [
        TopMenuItem(
          action: TopMenuActionId.newProject,
          label: 'New Project...',
          shortcut: 'Ctrl+Shift+N',
          enabled: isTopMenuActionEnabled(
            TopMenuActionId.newProject,
            engineInitialized: engineInitialized,
            projectReady: projectReady,
            hasActiveComposition: hasActiveComposition,
          ),
        ),
        TopMenuItem(
          action: TopMenuActionId.openProject,
          label: 'Open...',
          shortcut: 'Ctrl+O',
          enabled: isTopMenuActionEnabled(
            TopMenuActionId.openProject,
            engineInitialized: engineInitialized,
            projectReady: projectReady,
            hasActiveComposition: hasActiveComposition,
          ),
        ),
        const TopMenuItem(divider: true),
        TopMenuItem(
          action: TopMenuActionId.saveProject,
          label: 'Save',
          shortcut: 'Ctrl+S',
          enabled: isTopMenuActionEnabled(
            TopMenuActionId.saveProject,
            engineInitialized: engineInitialized,
            projectReady: projectReady,
            hasActiveComposition: hasActiveComposition,
          ),
        ),
        TopMenuItem(
          action: TopMenuActionId.saveProjectAs,
          label: 'Save As...',
          shortcut: 'Ctrl+Shift+S',
          enabled: isTopMenuActionEnabled(
            TopMenuActionId.saveProjectAs,
            engineInitialized: engineInitialized,
            projectReady: projectReady,
            hasActiveComposition: hasActiveComposition,
          ),
        ),
        const TopMenuItem(divider: true),
        TopMenuItem(
          label: 'Import',
          enabled: engineInitialized && projectReady,
          children: [
            TopMenuItem(
              action: TopMenuActionId.importMediaFile,
              label: 'File...',
              enabled: isTopMenuActionEnabled(
                TopMenuActionId.importMediaFile,
                engineInitialized: engineInitialized,
                projectReady: projectReady,
                hasActiveComposition: hasActiveComposition,
              ),
            ),
            TopMenuItem(
              action: TopMenuActionId.importMediaFolder,
              label: 'Folder...',
              enabled: isTopMenuActionEnabled(
                TopMenuActionId.importMediaFolder,
                engineInitialized: engineInitialized,
                projectReady: projectReady,
                hasActiveComposition: hasActiveComposition,
              ),
            ),
            TopMenuItem(
              action: TopMenuActionId.importMediaSequence,
              label: 'Image Sequence...',
              enabled: isTopMenuActionEnabled(
                TopMenuActionId.importMediaSequence,
                engineInitialized: engineInitialized,
                projectReady: projectReady,
                hasActiveComposition: hasActiveComposition,
              ),
            ),
          ],
        ),
      ],
    ),
    TopMenuGroup(
      label: 'Edit',
      items: [
        TopMenuItem(
          action: TopMenuActionId.undo,
          label: 'Undo',
          shortcut: 'Ctrl+Z',
          enabled: isTopMenuActionEnabled(
            TopMenuActionId.undo,
            engineInitialized: engineInitialized,
            projectReady: projectReady,
            hasActiveComposition: hasActiveComposition,
            canUndo: canUndo,
            canRedo: canRedo,
          ),
        ),
        TopMenuItem(
          action: TopMenuActionId.redo,
          label: 'Redo',
          shortcut: 'Ctrl+Y',
          enabled: isTopMenuActionEnabled(
            TopMenuActionId.redo,
            engineInitialized: engineInitialized,
            projectReady: projectReady,
            hasActiveComposition: hasActiveComposition,
            canUndo: canUndo,
            canRedo: canRedo,
            hardwareProbeBusy: hardwareProbeBusy,
          ),
        ),
        const TopMenuItem(divider: true),
        TopMenuItem(
          action: TopMenuActionId.recheckHardwareCapabilities,
          label: 'Re-check Hardware Capabilities',
          enabled: isTopMenuActionEnabled(
            TopMenuActionId.recheckHardwareCapabilities,
            engineInitialized: engineInitialized,
            projectReady: projectReady,
            hasActiveComposition: hasActiveComposition,
            hardwareProbeBusy: hardwareProbeBusy,
          ),
        ),
        const TopMenuItem(divider: true),
        TopMenuItem(
          action: TopMenuActionId.preferences,
          label: 'Preferences...',
          enabled: isTopMenuActionEnabled(
            TopMenuActionId.preferences,
            engineInitialized: engineInitialized,
            projectReady: projectReady,
            hasActiveComposition: hasActiveComposition,
          ),
        ),
      ],
    ),
    TopMenuGroup(
      label: 'Composition',
      items: [
        TopMenuItem(
          action: TopMenuActionId.newComposition,
          label: 'New Composition',
          shortcut: 'Ctrl+N',
          enabled: isTopMenuActionEnabled(
            TopMenuActionId.newComposition,
            engineInitialized: engineInitialized,
            projectReady: projectReady,
            hasActiveComposition: hasActiveComposition,
          ),
        ),
        const TopMenuItem(divider: true),
        TopMenuItem(
          action: TopMenuActionId.compositionSettings,
          label: 'Composition Settings...',
          shortcut: 'Ctrl+Alt+K',
          enabled: isTopMenuActionEnabled(
            TopMenuActionId.compositionSettings,
            engineInitialized: engineInitialized,
            projectReady: projectReady,
            hasActiveComposition: hasActiveComposition,
          ),
        ),
      ],
    ),
    TopMenuGroup(
      label: 'Layer',
      items: [
        TopMenuItem(
          action: TopMenuActionId.newLayer,
          label: 'New Layer',
          shortcut: 'Ctrl+Alt+P',
          enabled: isTopMenuActionEnabled(
            TopMenuActionId.newLayer,
            engineInitialized: engineInitialized,
            projectReady: projectReady,
            hasActiveComposition: hasActiveComposition,
          ),
        ),
        TopMenuItem(
          action: TopMenuActionId.newAdjustmentLayer,
          label: 'New Adjustment Layer',
          shortcut: 'Ctrl+Alt+J',
          enabled: isTopMenuActionEnabled(
            TopMenuActionId.newAdjustmentLayer,
            engineInitialized: engineInitialized,
            projectReady: projectReady,
            hasActiveComposition: hasActiveComposition,
          ),
        ),
      ],
    ),
    TopMenuGroup(
      label: 'Windows',
      items: [
        TopMenuItem(
          action: TopMenuActionId.toggleToolsPanel,
          label: 'Tools',
          shortcut: 'Ctrl+Alt+1',
          enabled: isTopMenuActionEnabled(
            TopMenuActionId.toggleToolsPanel,
            engineInitialized: engineInitialized,
            projectReady: projectReady,
            hasActiveComposition: hasActiveComposition,
          ),
        ),
        TopMenuItem(
          action: TopMenuActionId.toggleViewportPanel,
          label: 'Viewport',
          shortcut: 'Ctrl+Alt+2',
          enabled: isTopMenuActionEnabled(
            TopMenuActionId.toggleViewportPanel,
            engineInitialized: engineInitialized,
            projectReady: projectReady,
            hasActiveComposition: hasActiveComposition,
          ),
        ),
        TopMenuItem(
          action: TopMenuActionId.toggleTimelinePanel,
          label: 'Timeline',
          shortcut: 'Ctrl+Alt+3',
          enabled: isTopMenuActionEnabled(
            TopMenuActionId.toggleTimelinePanel,
            engineInitialized: engineInitialized,
            projectReady: projectReady,
            hasActiveComposition: hasActiveComposition,
          ),
        ),
        TopMenuItem(
          action: TopMenuActionId.togglePropertiesPanel,
          label: 'Tool Properties',
          shortcut: 'Ctrl+Alt+4',
          enabled: isTopMenuActionEnabled(
            TopMenuActionId.togglePropertiesPanel,
            engineInitialized: engineInitialized,
            projectReady: projectReady,
            hasActiveComposition: hasActiveComposition,
          ),
        ),
        TopMenuItem(
          action: TopMenuActionId.toggleMediaPanel,
          label: 'Media',
          shortcut: 'Ctrl+Alt+5',
          enabled: isTopMenuActionEnabled(
            TopMenuActionId.toggleMediaPanel,
            engineInitialized: engineInitialized,
            projectReady: projectReady,
            hasActiveComposition: hasActiveComposition,
          ),
        ),
        TopMenuItem(
          action: TopMenuActionId.toggleEffectsPanel,
          label: 'Effects',
          shortcut: 'Ctrl+Alt+6',
          enabled: isTopMenuActionEnabled(
            TopMenuActionId.toggleEffectsPanel,
            engineInitialized: engineInitialized,
            projectReady: projectReady,
            hasActiveComposition: hasActiveComposition,
          ),
        ),
        TopMenuItem(divider: true),
        TopMenuItem(
          action: TopMenuActionId.resetLayout,
          label: 'Reset Layout',
          shortcut: 'Ctrl+Alt+0',
          enabled: isTopMenuActionEnabled(
            TopMenuActionId.resetLayout,
            engineInitialized: engineInitialized,
            projectReady: projectReady,
            hasActiveComposition: hasActiveComposition,
          ),
        ),
      ],
    ),
  ];
}
