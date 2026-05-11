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

List<TopMenuGroup> buildTopMenuGroups({required bool engineInitialized}) {
  return [
    TopMenuGroup(
      label: 'File',
      items: [
        TopMenuItem(
          action: TopMenuActionId.openProject,
          label: 'Open...',
          enabled: engineInitialized,
        ),
        const TopMenuItem(divider: true),
        TopMenuItem(
          action: TopMenuActionId.saveProject,
          label: 'Save',
          shortcut: 'Ctrl+S',
          enabled: engineInitialized,
        ),
        TopMenuItem(
          action: TopMenuActionId.saveProjectAs,
          label: 'Save As...',
          shortcut: 'Ctrl+Shift+S',
          enabled: engineInitialized,
        ),
      ],
    ),
    const TopMenuGroup(
      label: 'Windows',
      items: [
        TopMenuItem(action: TopMenuActionId.toggleToolsPanel, label: 'Tools'),
        TopMenuItem(
          action: TopMenuActionId.toggleViewportPanel,
          label: 'Viewport',
        ),
        TopMenuItem(
          action: TopMenuActionId.toggleTimelinePanel,
          label: 'Timeline',
        ),
        TopMenuItem(
          action: TopMenuActionId.togglePropertiesPanel,
          label: 'Properties',
        ),
        TopMenuItem(action: TopMenuActionId.toggleMediaPanel, label: 'Media'),
        TopMenuItem(
          action: TopMenuActionId.toggleEffectsPanel,
          label: 'Effects',
        ),
        TopMenuItem(divider: true),
        TopMenuItem(action: TopMenuActionId.resetLayout, label: 'Reset Layout'),
      ],
    ),
  ];
}
