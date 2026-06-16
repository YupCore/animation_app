import 'dart:io';

import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/app_tooltip.dart';
import 'package:flutter/material.dart' as m;
import 'package:shadcn_flutter/shadcn_flutter.dart';

class EffectsBrowser extends StatefulWidget {
  const EffectsBrowser({
    super.key,
    required this.packages,
    required this.enabled,
    required this.recentPackageIds,
    required this.appliedEffectCounts,
    required this.onAdd,
    required this.onClose,
  });

  final List<EngineEffectPackageInfo> packages;
  final bool enabled;
  final List<String> recentPackageIds;
  final Map<String, int> appliedEffectCounts;
  final ValueChanged<EngineEffectPackageInfo> onAdd;
  final VoidCallback onClose;

  @override
  State<EffectsBrowser> createState() => _EffectsBrowserState();
}

class _EffectsBrowserState extends State<EffectsBrowser> {
  String _query = '';
  String? _selectedCategory;
  bool _recentOnly = false;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final categories = _categories(widget.packages);
    final filteredPackages = _filteredPackages(categories);
    return DecoratedBox(
      key: const ValueKey('effects-browser-overlay'),
      decoration: BoxDecoration(
        color: colors.background,
        border: Border.all(color: colors.primary),
        borderRadius: BorderRadius.circular(8),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          _EffectsBrowserHeader(onClose: widget.onClose),
          Padding(
            padding: const EdgeInsets.fromLTRB(
              AppDims.gapLg,
              AppDims.gapLg,
              AppDims.gapLg,
              AppDims.gapMd,
            ),
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.stretch,
              children: [
                TextField(
                  key: const ValueKey('effects-browser-search'),
                  placeholder: const Text('Search effects...'),
                  onChanged: (value) => setState(() => _query = value),
                ),
              ],
            ),
          ),
          Divider(color: colors.border),
          Expanded(
            child: Row(
              crossAxisAlignment: CrossAxisAlignment.stretch,
              children: [
                SizedBox(
                  width: 128,
                  child: _CategoryRail(
                    categories: categories,
                    recentSelected: _recentOnly,
                    selectedCategory: _selectedCategory,
                    onRecentSelected: () => setState(() {
                      _recentOnly = true;
                      _selectedCategory = null;
                    }),
                    onSelected: (category) => setState(() {
                      _recentOnly = false;
                      _selectedCategory = category;
                    }),
                  ),
                ),
                VerticalDivider(width: 1, thickness: 1, color: colors.border),
                Expanded(
                  child: filteredPackages.isEmpty
                      ? Center(
                          child: Text(
                            _recentOnly
                                ? 'No recent effects match'
                                : 'No effects found',
                          ).small.muted,
                        )
                      : ListView.separated(
                          padding: const EdgeInsets.all(AppDims.gapLg),
                          itemCount: filteredPackages.length,
                          separatorBuilder: (_, _) =>
                              const SizedBox(height: AppDims.gapSm),
                          itemBuilder: (context, index) {
                            final package = filteredPackages[index];
                            return _EffectBrowserCard(
                              package: package,
                              enabled: widget.enabled,
                              appliedCount:
                                  widget.appliedEffectCounts[package.id] ?? 0,
                              onTap: () {},
                              onAdd: () => widget.onAdd(package),
                            );
                          },
                        ),
                ),
              ],
            ),
          ),
        ],
      ),
    );
  }

  List<String> _categories(List<EngineEffectPackageInfo> packages) {
    final unique = <String>{};
    for (final package in packages) {
      final category = _normalizedCategory(package);
      if (category != null) {
        unique.add(category);
      }
    }
    final categories = unique.toList()..sort();
    return categories;
  }

  List<EngineEffectPackageInfo> _filteredPackages(List<String> categories) {
    final query = _query.trim().toLowerCase();
    final recentIds = widget.recentPackageIds.toSet();
    final categorySet = categories.toSet();
    final selectedCategory = categorySet.contains(_selectedCategory)
        ? _selectedCategory
        : null;
    return [
      for (final package in widget.packages)
        if (_matches(package, query) &&
            (!_recentOnly || recentIds.contains(package.id)) &&
            (selectedCategory == null ||
                _normalizedCategory(package) == selectedCategory))
          package,
    ];
  }

  bool _matches(EngineEffectPackageInfo package, String query) {
    if (query.isEmpty) {
      return true;
    }
    final haystack = [
      package.name,
      package.id,
      package.category ?? '',
      package.description ?? '',
      ...package.tags,
    ].join(' ').toLowerCase();
    return haystack.contains(query);
  }
}

class _EffectsBrowserHeader extends StatelessWidget {
  const _EffectsBrowserHeader({required this.onClose});

  final VoidCallback onClose;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Container(
      padding: const EdgeInsets.symmetric(
        horizontal: AppDims.panelPadLg,
        vertical: AppDims.gapLg,
      ),
      decoration: BoxDecoration(
        border: Border(bottom: BorderSide(color: colors.border)),
      ),
      child: Row(
        children: [
          const Text('Add Effect').small.semiBold(),
          const Spacer(),
          IconButton.ghost(
            key: const ValueKey('effects-browser-close'),
            onPressed: onClose,
            icon: const Icon(m.Icons.close, size: 16),
          ),
        ],
      ),
    );
  }
}

class _CategoryRail extends StatelessWidget {
  const _CategoryRail({
    required this.categories,
    required this.recentSelected,
    required this.selectedCategory,
    required this.onRecentSelected,
    required this.onSelected,
  });

  final List<String> categories;
  final bool recentSelected;
  final String? selectedCategory;
  final VoidCallback onRecentSelected;
  final ValueChanged<String?> onSelected;

  @override
  Widget build(BuildContext context) {
    return ListView(
      padding: const EdgeInsets.all(AppDims.gapLg),
      children: [
        _CategoryRailButton(
          buttonKey: const ValueKey('effects-browser-category-all'),
          label: 'All',
          selected: selectedCategory == null,
          onPressed: () => onSelected(null),
        ),
        Padding(
          padding: const EdgeInsets.only(top: 2),
          child: _CategoryRailButton(
            buttonKey: const ValueKey('effects-browser-category-recent'),
            label: 'Recent',
            selected: recentSelected,
            onPressed: onRecentSelected,
          ),
        ),
        for (final category in categories)
          Padding(
            padding: const EdgeInsets.only(top: 2),
            child: _CategoryRailButton(
              buttonKey: ValueKey('effects-browser-category-$category'),
              label: _displayCategory(category),
              selected: selectedCategory == category,
              onPressed: () => onSelected(category),
            ),
          ),
      ],
    );
  }
}

class _CategoryRailButton extends StatelessWidget {
  const _CategoryRailButton({
    this.buttonKey,
    required this.label,
    required this.selected,
    required this.onPressed,
  });

  final Key? buttonKey;
  final String label;
  final bool selected;
  final VoidCallback onPressed;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Button(
      key: buttonKey,
      onPressed: onPressed,
      style: ButtonStyle(
        variance: ButtonVariance.ghost.copyWith(
          decoration: (context, states, decoration) => BoxDecoration(
            color: selected
                ? colors.editorControlSurfaceRaised
                : Colors.transparent,
            borderRadius: BorderRadius.circular(AppDims.radius),
          ),
          padding: (context, states, padding) =>
              const EdgeInsets.symmetric(horizontal: 7, vertical: 5),
        ),
      ),
      child: Align(
        alignment: Alignment.centerLeft,
        child: Text(
          label,
          style: TextStyle(
            color: selected ? colors.foreground : colors.mutedForeground,
            fontSize: 10,
            fontWeight: selected ? FontWeight.w500 : FontWeight.w400,
          ),
        ),
      ),
    );
  }
}

class _EffectBrowserCard extends StatelessWidget {
  const _EffectBrowserCard({
    required this.package,
    required this.enabled,
    required this.appliedCount,
    required this.onTap,
    required this.onAdd,
  });

  final EngineEffectPackageInfo package;
  final bool enabled;
  final int appliedCount;
  final VoidCallback onTap;
  final VoidCallback onAdd;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final addButton = _EffectAddButton(
      packageId: package.id,
      enabled: enabled,
      appliedCount: appliedCount,
      onAdd: onAdd,
    );
    return GestureDetector(
      key: ValueKey('effects-browser-card-${package.id}'),
      behavior: HitTestBehavior.opaque,
      onTap: onTap,
      child: Container(
        padding: const EdgeInsets.all(AppDims.gapLg),
        decoration: BoxDecoration(
          color: colors.editorControlSurfaceRaised,
          borderRadius: BorderRadius.circular(6),
          border: Border.all(color: Colors.transparent),
        ),
        child: Row(
          children: [
            _EffectBrowserThumbnail(package: package),
            const SizedBox(width: AppDims.gapLg),
            Expanded(
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  Text(package.name).small.semiBold(),
                  const SizedBox(height: 2),
                  Text(_browserSubtitle(package)).xSmall.muted,
                ],
              ),
            ),
            const SizedBox(width: AppDims.gapLg),
            addButton,
          ],
        ),
      ),
    );
  }
}

class _EffectAddButton extends StatelessWidget {
  const _EffectAddButton({
    required this.packageId,
    required this.enabled,
    required this.appliedCount,
    required this.onAdd,
  });

  final String packageId;
  final bool enabled;
  final int appliedCount;
  final VoidCallback onAdd;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final button = SizedBox(
      width: 30,
      height: 24,
      child: Button(
        key: ValueKey('effects-browser-add-$packageId'),
        enabled: enabled,
        onPressed: onAdd,
        style: ButtonStyle(
          variance: ButtonVariance.ghost.copyWith(
            decoration: (context, states, decoration) => BoxDecoration(
              color: enabled
                  ? colors.foreground
                  : colors.foreground.withValues(alpha: 0.42),
              borderRadius: BorderRadius.circular(3),
            ),
            padding: (context, states, padding) => EdgeInsets.zero,
          ),
        ),
        child: Center(
          child: Text(
            '+',
            style: TextStyle(
              color: colors.background,
              fontSize: 13,
              fontWeight: FontWeight.w700,
              height: 1,
            ),
          ),
        ),
      ),
    );
    final badgeCount = appliedCount;
    if (badgeCount <= 0) {
      return button;
    }
    final message =
        'This effect is already applied $badgeCount '
        '${badgeCount == 1 ? 'time' : 'times'} to this layer';
    return AppTooltip(
      message: message,
      child: Stack(
        clipBehavior: Clip.none,
        children: [
          button,
          Positioned(
            top: -4,
            left: -4,
            child: Container(
              constraints: const BoxConstraints(minWidth: 14, minHeight: 14),
              alignment: Alignment.center,
              decoration: BoxDecoration(
                color: colors.primary,
                borderRadius: BorderRadius.circular(999),
                border: Border.all(color: colors.background),
              ),
              child: Center(
                child: Text(
                  '$badgeCount',
                  textAlign: TextAlign.center,
                  style: TextStyle(
                    color: colors.primaryForeground,
                    fontSize: 9,
                    fontWeight: FontWeight.w700,
                    height: 1,
                  ),
                ),
              ),
            ),
          ),
        ],
      ),
    );
  }
}

class _EffectBrowserThumbnail extends StatelessWidget {
  const _EffectBrowserThumbnail({required this.package});

  final EngineEffectPackageInfo package;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final thumbnailRef = package.thumbnailRef;
    final file = thumbnailRef == null ? null : File(thumbnailRef);
    final hasThumbnail = file != null && file.existsSync();
    return ClipRRect(
      borderRadius: BorderRadius.circular(5),
      child: DecoratedBox(
        decoration: BoxDecoration(
          color: colors.editorControlSurface,
          border: Border.all(color: colors.editorControlBorder),
        ),
        child: SizedBox(
          width: 28,
          height: 28,
          child: hasThumbnail
              ? Image.file(file, fit: BoxFit.cover)
              : Center(
                  child: Text(package.name.characters.first).xSmall.semiBold(),
                ),
        ),
      ),
    );
  }
}

String _browserSubtitle(EngineEffectPackageInfo package) {
  final parts = <String>[];
  final category = _normalizedCategory(package);
  if (category != null) {
    parts.add(category);
  }
  if (package.tags.isNotEmpty) {
    parts.add(package.tags.first);
  }
  return parts.isEmpty ? package.id : parts.join(' · ');
}

String? _normalizedCategory(EngineEffectPackageInfo package) {
  final category = package.category?.trim().toLowerCase();
  if (category == null || category.isEmpty) {
    return null;
  }
  return category;
}

String _displayCategory(String category) {
  return category
      .split(RegExp(r'[_\s/&-]+'))
      .where((part) => part.isNotEmpty)
      .map((part) => '${part[0].toUpperCase()}${part.substring(1)}')
      .join(' ');
}
