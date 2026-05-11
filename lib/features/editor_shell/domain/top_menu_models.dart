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

const List<TopMenuGroup> topMenuGroups = [
  TopMenuGroup(
    label: 'File',
    items: [
      TopMenuItem(action: TopMenuActionId.openProject, label: 'Open...'),
      TopMenuItem(divider: true),
      TopMenuItem(
        action: TopMenuActionId.saveProject,
        label: 'Save',
        shortcut: 'Ctrl+S',
      ),
      TopMenuItem(
        action: TopMenuActionId.saveProjectAs,
        label: 'Save As...',
        shortcut: 'Ctrl+Shift+S',
      ),
    ],
  ),
];
