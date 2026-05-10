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
  newComposition,
  openProject,
  saveProject,
  saveProjectAs,
  exportProject,
  undo,
  redo,
  cut,
  copy,
  paste,
  layerNew,
  layerDuplicate,
  layerDelete,
  layerMergeDown,
  selectionSelectAll,
  selectionDeselectAll,
  selectionInvert,
  effectBlur,
  effectGlow,
  effectColorCorrection,
  helpDocs,
  helpAbout,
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
      TopMenuItem(
        action: TopMenuActionId.newComposition,
        label: 'New Composition',
        enabled: false,
      ),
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
      TopMenuItem(divider: true),
      TopMenuItem(
        action: TopMenuActionId.exportProject,
        label: 'Export',
        enabled: false,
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
        enabled: false,
      ),
      TopMenuItem(
        action: TopMenuActionId.redo,
        label: 'Redo',
        shortcut: 'Ctrl+Y',
        enabled: false,
      ),
      TopMenuItem(divider: true),
      TopMenuItem(
        action: TopMenuActionId.cut,
        label: 'Cut',
        shortcut: 'Ctrl+X',
        enabled: false,
      ),
      TopMenuItem(
        action: TopMenuActionId.copy,
        label: 'Copy',
        shortcut: 'Ctrl+C',
        enabled: false,
      ),
      TopMenuItem(
        action: TopMenuActionId.paste,
        label: 'Paste',
        shortcut: 'Ctrl+V',
        enabled: false,
      ),
    ],
  ),
  TopMenuGroup(
    label: 'Layer',
    items: [
      TopMenuItem(
        action: TopMenuActionId.layerNew,
        label: 'New Layer',
        enabled: false,
      ),
      TopMenuItem(
        action: TopMenuActionId.layerDuplicate,
        label: 'Duplicate Layer',
        enabled: false,
      ),
      TopMenuItem(
        action: TopMenuActionId.layerDelete,
        label: 'Delete Layer',
        enabled: false,
      ),
      TopMenuItem(divider: true),
      TopMenuItem(
        action: TopMenuActionId.layerMergeDown,
        label: 'Merge Down',
        enabled: false,
      ),
    ],
  ),
  TopMenuGroup(
    label: 'Selection',
    items: [
      TopMenuItem(
        action: TopMenuActionId.selectionSelectAll,
        label: 'Select All',
        shortcut: 'Ctrl+A',
        enabled: false,
      ),
      TopMenuItem(
        action: TopMenuActionId.selectionDeselectAll,
        label: 'Deselect All',
        shortcut: 'Ctrl+D',
        enabled: false,
      ),
      TopMenuItem(
        action: TopMenuActionId.selectionInvert,
        label: 'Invert Selection',
        enabled: false,
      ),
    ],
  ),
  TopMenuGroup(
    label: 'Effects',
    items: [
      TopMenuItem(
        action: TopMenuActionId.effectBlur,
        label: 'Blur',
        enabled: false,
      ),
      TopMenuItem(
        action: TopMenuActionId.effectGlow,
        label: 'Glow',
        enabled: false,
      ),
      TopMenuItem(
        action: TopMenuActionId.effectColorCorrection,
        label: 'Color Correction',
        enabled: false,
      ),
    ],
  ),
  TopMenuGroup(
    label: 'Help',
    items: [
      TopMenuItem(
        action: TopMenuActionId.helpDocs,
        label: 'Documentation',
        enabled: false,
      ),
      TopMenuItem(
        action: TopMenuActionId.helpAbout,
        label: 'About',
        enabled: false,
      ),
    ],
  ),
];
