import 'dart:io';

import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class EffectsBrowser extends StatefulWidget {
  const EffectsBrowser({
    super.key,
    required this.packages,
    required this.enabled,
    required this.onAdd,
  });

  final List<EngineEffectPackageInfo> packages;
  final bool enabled;
  final ValueChanged<EngineEffectPackageInfo> onAdd;

  @override
  State<EffectsBrowser> createState() => _EffectsBrowserState();
}

class _EffectsBrowserState extends State<EffectsBrowser> {
  String _query = '';

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final query = _query.trim().toLowerCase();
    final packages = [
      for (final package in widget.packages)
        if (_matches(package, query)) package,
    ];
    return DecoratedBox(
      decoration: BoxDecoration(
        color: colors.card,
        border: Border(bottom: BorderSide(color: colors.border)),
      ),
      child: Padding(
        padding: const EdgeInsets.all(AppDims.panelPad),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          children: [
            TextField(
              placeholder: const Text('Search effects'),
              onChanged: (value) => setState(() => _query = value),
            ),
            const SizedBox(height: AppDims.gapMd),
            SizedBox(
              height: 148,
              child: packages.isEmpty
                  ? Center(child: const Text('No effects found').small.muted)
                  : ListView.separated(
                      itemCount: packages.length,
                      separatorBuilder: (_, _) =>
                          const SizedBox(height: AppDims.gapSm),
                      itemBuilder: (context, index) {
                        final package = packages[index];
                        return _EffectBrowserRow(
                          package: package,
                          enabled: widget.enabled,
                          onAdd: () => widget.onAdd(package),
                        );
                      },
                    ),
            ),
          ],
        ),
      ),
    );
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

class _EffectBrowserRow extends StatelessWidget {
  const _EffectBrowserRow({
    required this.package,
    required this.enabled,
    required this.onAdd,
  });

  final EngineEffectPackageInfo package;
  final bool enabled;
  final VoidCallback onAdd;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final thumbnailRef = package.thumbnailRef;
    final file = thumbnailRef == null ? null : File(thumbnailRef);
    final hasThumbnail = file != null && file.existsSync();
    return Row(
      children: [
        ClipRRect(
          borderRadius: BorderRadius.circular(5),
          child: DecoratedBox(
            decoration: BoxDecoration(
              color: colors.muted.withValues(alpha: 0.35),
              border: Border.all(color: colors.border),
            ),
            child: SizedBox(
              width: 28,
              height: 28,
              child: hasThumbnail
                  ? Image.file(file, fit: BoxFit.cover)
                  : Center(child: Text(package.name.characters.first)),
            ),
          ),
        ),
        const SizedBox(width: AppDims.gapSm),
        Expanded(
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              Text(package.name).small,
              Text(package.category ?? package.id).xSmall.muted,
            ],
          ),
        ),
        Button.outline(
          enabled: enabled,
          onPressed: onAdd,
          child: const Text('Add'),
        ),
      ],
    );
  }
}
