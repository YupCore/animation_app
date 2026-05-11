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
    this.enabled = true,
    this.divider = false,
  });

  final TopMenuActionId? action;
  final String? label;
  final String? shortcut;
  final bool enabled;
  final bool divider;
}

enum TopMenuActionId {
  openProject,
  saveProject,
  saveProjectAs,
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
}) {
  switch (action) {
    case TopMenuActionId.openProject:
    case TopMenuActionId.saveProject:
    case TopMenuActionId.saveProjectAs:
      return engineInitialized;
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

List<TopMenuGroup> buildTopMenuGroups({required bool engineInitialized}) {
  return [
    TopMenuGroup(
      label: 'File',
      items: [
        TopMenuItem(
          action: TopMenuActionId.openProject,
          label: 'Open...',
          enabled: isTopMenuActionEnabled(
            TopMenuActionId.openProject,
            engineInitialized: engineInitialized,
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
          ),
        ),
        TopMenuItem(
          action: TopMenuActionId.saveProjectAs,
          label: 'Save As...',
          shortcut: 'Ctrl+Shift+S',
          enabled: isTopMenuActionEnabled(
            TopMenuActionId.saveProjectAs,
            engineInitialized: engineInitialized,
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
          enabled: isTopMenuActionEnabled(
            TopMenuActionId.toggleToolsPanel,
            engineInitialized: engineInitialized,
          ),
        ),
        TopMenuItem(
          action: TopMenuActionId.toggleViewportPanel,
          label: 'Viewport',
          enabled: isTopMenuActionEnabled(
            TopMenuActionId.toggleViewportPanel,
            engineInitialized: engineInitialized,
          ),
        ),
        TopMenuItem(
          action: TopMenuActionId.toggleTimelinePanel,
          label: 'Timeline',
          enabled: isTopMenuActionEnabled(
            TopMenuActionId.toggleTimelinePanel,
            engineInitialized: engineInitialized,
          ),
        ),
        TopMenuItem(
          action: TopMenuActionId.togglePropertiesPanel,
          label: 'Properties',
          enabled: isTopMenuActionEnabled(
            TopMenuActionId.togglePropertiesPanel,
            engineInitialized: engineInitialized,
          ),
        ),
        TopMenuItem(
          action: TopMenuActionId.toggleMediaPanel,
          label: 'Media',
          enabled: isTopMenuActionEnabled(
            TopMenuActionId.toggleMediaPanel,
            engineInitialized: engineInitialized,
          ),
        ),
        TopMenuItem(
          action: TopMenuActionId.toggleEffectsPanel,
          label: 'Effects',
          enabled: isTopMenuActionEnabled(
            TopMenuActionId.toggleEffectsPanel,
            engineInitialized: engineInitialized,
          ),
        ),
        TopMenuItem(divider: true),
        TopMenuItem(
          action: TopMenuActionId.resetLayout,
          label: 'Reset Layout',
          enabled: isTopMenuActionEnabled(
            TopMenuActionId.resetLayout,
            engineInitialized: engineInitialized,
          ),
        ),
      ],
    ),
  ];
}
