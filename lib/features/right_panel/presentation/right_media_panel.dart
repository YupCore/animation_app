import 'dart:async';

import 'package:animation_app/features/editor_shell/application/editor_project_session_controller.dart';
import 'package:animation_app/features/editor_shell/presentation/composition_settings_form.dart';
import 'package:animation_app/features/right_panel/application/media_panel_controller.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/shared/engine/engine_frame_library.dart';
import 'package:animation_app/shared/engine/engine_frame_library_provider.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_project_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/app_tooltip.dart';
import 'package:animation_app/shared/ui/floating_confirmation_window.dart';
import 'package:flutter/rendering.dart' as rendering;
import 'package:flutter/services.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:path/path.dart' as p;
import 'package:shadcn_flutter/shadcn_flutter.dart';

const _compositionSettingsRegionGroupId = 'media-composition-settings';

enum _MediaImportPlacement { mediaLayer, paintCels }

class RightMediaPanel extends ConsumerWidget {
  const RightMediaPanel({super.key});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    final snapshot = ref.watch(
      engineServiceProvider.select((state) => state.projectSnapshot),
    );
    return ColoredBox(
      color: colors.panel,
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          const _MediaHeader(),
          Expanded(
            child: snapshot == null
                ? Center(child: const Text('No open project').small.muted)
                : _MediaBrowser(snapshot: snapshot),
          ),
        ],
      ),
    );
  }
}

class _MediaHeader extends ConsumerWidget {
  const _MediaHeader();

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    final state = ref.watch(mediaBrowserControllerProvider);
    final importState = ref.watch(mediaImportControllerProvider);
    final library = ref
        .watch(projectFrameLibraryProvider)
        .maybeWhen(data: (value) => value, orElse: () => null);
    final canGoUp = state.location != MediaBrowserLocationKind.root;
    final unusedCount = library?.unusedFrames.length ?? 0;
    final showClearUnused =
        state.location != MediaBrowserLocationKind.root && unusedCount > 0;
    final importError = importState.lastErrorMessage;
    return Container(
      height: AppDims.editorTabBarHeight,
      padding: const EdgeInsets.symmetric(horizontal: AppDims.panelPadLg),
      decoration: BoxDecoration(
        color: colors.tracksHeader,
        border: Border(bottom: BorderSide(color: colors.border)),
      ),
      child: Row(
        children: [
          _MediaUpButton(enabled: canGoUp),
          const SizedBox(width: AppDims.gapSm),
          Expanded(
            child: _MediaBreadcrumb(
              state: state,
              library: library,
              importError: importError,
            ),
          ),
          const SizedBox(width: AppDims.gapMd),
          if (showClearUnused) ...[
            _ClearUnusedFramesButton(unusedCount: unusedCount),
            const SizedBox(width: AppDims.gapMd),
          ],
          _ImportMediaButton(
            icon: Icons.movie_creation_outlined,
            tooltip: 'Import Video Or Image',
            label: 'File',
            enabled: !importState.isImporting,
            busy: importState.importingKind == MediaImportKind.file,
            onPressed: () => _runImportFile(context, ref),
          ),
          const SizedBox(width: AppDims.gapSm),
          _ImportMediaButton(
            icon: Icons.folder_open_rounded,
            tooltip: 'Import Media Folder',
            label: 'Folder',
            enabled: !importState.isImporting,
            busy: importState.importingKind == MediaImportKind.folder,
            onPressed: () => _runImportFolder(context, ref),
          ),
          const SizedBox(width: AppDims.gapMd),
          SizedBox(
            width: 82,
            height: 18,
            child: _MediaItemSizeSlider(value: state.itemSize),
          ),
        ],
      ),
    );
  }

  void _runImportFile(BuildContext context, WidgetRef ref) {
    unawaited(_runImportFileWithChoice(context, ref));
  }

  void _runImportFolder(BuildContext context, WidgetRef ref) {
    unawaited(_runImportFolderWithChoice(context, ref));
  }

  Future<void> _runImportFileWithChoice(
    BuildContext context,
    WidgetRef ref,
  ) async {
    final picker = ref.read(mediaFilePickerClientProvider);
    final path = await picker.pickMediaFile();
    if (path == null || path.trim().isEmpty) {
      return;
    }
    if (_isLikelyVideoFile(path)) {
      await ref
          .read(mediaImportControllerProvider.notifier)
          .importMediaFile(explicitPath: path);
      return;
    }
    if (!context.mounted) {
      return;
    }
    final placement = await _showImportPlacementDialog(
      context,
      title: 'Import Image',
      paintLabel: 'Paint Cels',
    );
    if (placement == null) {
      return;
    }
    if (placement == _MediaImportPlacement.paintCels) {
      await ref
          .read(mediaImportControllerProvider.notifier)
          .importStillAsPaintLayer(explicitPath: path);
      return;
    }
    await ref
        .read(mediaImportControllerProvider.notifier)
        .importMediaFile(explicitPath: path);
  }

  Future<void> _runImportFolderWithChoice(
    BuildContext context,
    WidgetRef ref,
  ) async {
    final picker = ref.read(mediaFilePickerClientProvider);
    final path = await picker.pickMediaFolder();
    if (path == null || path.trim().isEmpty) {
      return;
    }
    if (!context.mounted) {
      return;
    }
    final placement = await _showImportPlacementDialog(
      context,
      title: 'Import Sequence Folder',
      paintLabel: 'Paint Cels',
    );
    if (placement == null) {
      return;
    }
    if (placement == _MediaImportPlacement.paintCels) {
      await ref
          .read(mediaImportControllerProvider.notifier)
          .importSequenceFolderAsPaintLayer(explicitPath: path);
      return;
    }
    await ref
        .read(mediaImportControllerProvider.notifier)
        .importMediaFolder(explicitPath: path);
  }

  bool _isLikelyVideoFile(String path) {
    final extension = p.extension(path).replaceFirst('.', '').toLowerCase();
    return switch (extension) {
      'mp4' || 'mov' || 'avi' || 'mkv' || 'webm' || 'wmv' || 'm4v' ||
      'mpg' || 'mpeg' || 'mts' || 'm2ts' || 'flv' || 'ogv' => true,
      _ => false,
    };
  }

  Future<_MediaImportPlacement?> _showImportPlacementDialog(
    BuildContext context, {
    required String title,
    required String paintLabel,
  }) {
    return showDialog<_MediaImportPlacement>(
      context: context,
      builder: (context) => AlertDialog(
        title: Text(title),
        content: const Text('Choose how to import this source.'),
        actions: [
          Button.outline(
            onPressed: () => Navigator.pop(context, null),
            child: const Text('Cancel').xSmall,
          ),
          Button.outline(
            onPressed: () => Navigator.pop(
              context,
              _MediaImportPlacement.mediaLayer,
            ),
            child: const Text('Media Layer').xSmall,
          ),
          Button.primary(
            onPressed: () => Navigator.pop(
              context,
              _MediaImportPlacement.paintCels,
            ),
            child: Text(paintLabel).xSmall,
          ),
        ],
      ),
    );
  }
}

class _MediaUpButton extends ConsumerWidget {
  const _MediaUpButton({required this.enabled});

  final bool enabled;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    return AppTooltip(
      message: 'Up One Level',
      child: GestureDetector(
        key: const ValueKey('media-browser-up'),
        behavior: HitTestBehavior.opaque,
        onTap: enabled
            ? () => ref.read(mediaBrowserControllerProvider.notifier).goUp()
            : null,
        child: SizedBox.square(
          dimension: 22,
          child: DecoratedBox(
            decoration: BoxDecoration(
              color: enabled
                  ? colors.editorControlSurfaceRaised
                  : colors.editorControlSurface.withValues(alpha: 0.42),
              border: Border.all(
                color: enabled
                    ? colors.editorControlBorder
                    : colors.border.withValues(alpha: 0.62),
              ),
              borderRadius: BorderRadius.circular(AppDims.radiusSm),
            ),
            child: Icon(
              Icons.arrow_back_rounded,
              size: 14,
              color: enabled
                  ? colors.foreground
                  : colors.mutedForeground.withValues(alpha: 0.5),
            ),
          ),
        ),
      ),
    );
  }
}

class _MediaBreadcrumb extends ConsumerWidget {
  const _MediaBreadcrumb({
    required this.state,
    required this.library,
    required this.importError,
  });

  final MediaBrowserState state;
  final EngineFrameLibrarySnapshot? library;
  final String? importError;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final segments = _breadcrumbSegments(state, library);
    final importState = ref.watch(mediaImportControllerProvider);
    final colors = ColorScheme.of(context);
    final showError = importError != null;
    return Row(
      children: [
        Expanded(
          child: SingleChildScrollView(
            scrollDirection: Axis.horizontal,
            child: Row(
              children: [
                for (var index = 0; index < segments.length; index++) ...[
                  if (index > 0) const _MediaBreadcrumbSeparator(),
                  _MediaBreadcrumbSegmentTile(segment: segments[index]),
                ],
              ],
            ),
          ),
        ),
        if (importState.isImporting) ...[
          const SizedBox(width: AppDims.gapSm),
          SizedBox.square(
            dimension: 12,
            child: CircularProgressIndicator(
              strokeWidth: 1.6,
              color: colors.primary,
            ),
          ),
          const SizedBox(width: 6),
          Text(
            'Importing…',
            style: TextStyle(color: colors.mutedForeground, fontSize: 12),
          ),
        ] else if (showError) ...[
          const SizedBox(width: AppDims.gapSm),
          AppTooltip(
            message: importError!,
            child: GestureDetector(
              key: const ValueKey('media-import-error-dismiss'),
              behavior: HitTestBehavior.opaque,
              onTap: () => ref
                  .read(mediaImportControllerProvider.notifier)
                  .clearLastError(),
              child: Icon(
                Icons.error_outline_rounded,
                size: 14,
                color: colors.destructive,
              ),
            ),
          ),
        ],
      ],
    );
  }
}

class _MediaBreadcrumbSegmentTile extends ConsumerWidget {
  const _MediaBreadcrumbSegmentTile({required this.segment});

  final _MediaBreadcrumbSegment segment;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    final textColor = segment.location == null
        ? colors.foreground
        : colors.primary.withValues(alpha: 0.9);
    final text = Text(
      segment.label,
      overflow: TextOverflow.ellipsis,
      style: TextStyle(color: textColor, fontSize: 12),
    );
    if (segment.location == null) {
      return ConstrainedBox(
        constraints: const BoxConstraints(maxWidth: 180),
        child: text,
      );
    }
    return MouseRegion(
      cursor: SystemMouseCursors.click,
      child: GestureDetector(
        key: ValueKey('media-breadcrumb-${segment.key}'),
        behavior: HitTestBehavior.opaque,
        onTap: () => _openBreadcrumbSegment(ref, segment.location!),
        child: Padding(
          padding: const EdgeInsets.symmetric(vertical: 3),
          child: ConstrainedBox(
            constraints: const BoxConstraints(maxWidth: 180),
            child: text,
          ),
        ),
      ),
    );
  }
}

class _MediaBreadcrumbSeparator extends StatelessWidget {
  const _MediaBreadcrumbSeparator();

  @override
  Widget build(BuildContext context) {
    return Padding(
      padding: const EdgeInsets.symmetric(horizontal: 5),
      child: Text(
        '/',
        style: TextStyle(
          color: ColorScheme.of(context).mutedForeground,
          fontSize: 12,
        ),
      ),
    );
  }
}

class _ClearUnusedFramesButton extends ConsumerWidget {
  const _ClearUnusedFramesButton({required this.unusedCount});

  final int unusedCount;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    return AppTooltip(
      message: 'Clear unused frames',
      child: GestureDetector(
        key: const ValueKey('media-clear-unused-frames'),
        behavior: HitTestBehavior.opaque,
        onTap: () => _confirmClearUnusedFrames(context, ref, unusedCount),
        child: SizedBox(
          width: 122,
          height: 22,
          child: DecoratedBox(
            decoration: BoxDecoration(
              color: colors.destructive.withValues(alpha: 0.18),
              border: Border.all(
                color: colors.destructive.withValues(alpha: 0.72),
              ),
              borderRadius: BorderRadius.circular(AppDims.radiusSm),
            ),
            child: Row(
              mainAxisAlignment: MainAxisAlignment.center,
              children: [
                Icon(
                  Icons.delete_sweep_rounded,
                  size: 14,
                  color: colors.destructive,
                ),
                const SizedBox(width: 5),
                Flexible(
                  child: Text(
                    'Clear Unused',
                    overflow: TextOverflow.ellipsis,
                    style: TextStyle(
                      color: colors.destructive,
                      fontSize: 12,
                      fontWeight: FontWeight.w600,
                    ),
                  ),
                ),
              ],
            ),
          ),
        ),
      ),
    );
  }
}

void _confirmClearUnusedFrames(
  BuildContext context,
  WidgetRef ref,
  int unusedCount,
) {
  unawaited(
    showFloatingConfirmationWindow(
      context: context,
      title: 'Clear unused frames',
      message:
          'Delete $unusedCount unused frame${unusedCount == 1 ? '' : 's'} from the frame library?',
      confirmLabel: 'OK',
      destructive: true,
      onConfirm: () async {
        await ref
            .read(engineServiceProvider.notifier)
            .deleteUnusedRasterPayloads();
        ref.invalidate(projectFrameLibraryProvider);
      },
    ),
  );
}

class _MediaBrowser extends ConsumerWidget {
  const _MediaBrowser({required this.snapshot});

  final EngineProjectSnapshot snapshot;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final browserState = ref.watch(mediaBrowserControllerProvider);
    final library = ref
        .watch(projectFrameLibraryProvider)
        .maybeWhen(data: (value) => value, orElse: () => null);
    final itemSize = browserState.itemSize;
    final slivers = switch (browserState.location) {
      MediaBrowserLocationKind.root => _rootSlivers(
        snapshot,
        importCount: snapshot.importedMedia.length,
        missingCount: snapshot.missingMediaLayers.length,
        itemSize: itemSize,
      ),
      MediaBrowserLocationKind.paintLayerFramesRoot => _paintFramesSlivers(
        library ?? EngineFrameLibrarySnapshot.empty,
        itemSize: itemSize,
      ),
      MediaBrowserLocationKind.sharedFrames => _frameSlivers(
        library?.sharedFrames ?? const [],
        itemSize: itemSize,
      ),
      MediaBrowserLocationKind.unusedFrames => _frameSlivers(
        library?.unusedFrames ?? const [],
        itemSize: itemSize,
      ),
      MediaBrowserLocationKind.layerFrames => _frameSlivers(
        _layerFolderFrames(library, browserState),
        itemSize: itemSize,
      ),
      MediaBrowserLocationKind.importedMediaRoot => _importedMediaSlivers(
        snapshot.importedMedia,
        itemSize: itemSize,
      ),
      MediaBrowserLocationKind.missingMedia => _missingMediaSlivers(
        snapshot,
        itemSize: itemSize,
      ),
    };

    return CustomScrollView(
      slivers: [
        SliverPadding(
          padding: const EdgeInsets.all(AppDims.panelPadLg),
          sliver: SliverGrid(
            gridDelegate: _FixedMediaGridDelegate(
              itemSize: itemSize,
              labelExtent: 44,
              crossAxisSpacing: AppDims.gapLg,
              mainAxisSpacing: AppDims.gapLg,
            ),
            delegate: SliverChildListDelegate.fixed(slivers),
          ),
        ),
        const SliverFillRemaining(
          hasScrollBody: false,
          child: _CompositionEmptyArea(),
        ),
      ],
    );
  }

  List<Widget> _rootSlivers(
    EngineProjectSnapshot snapshot, {
    required int importCount,
    required int missingCount,
    required double itemSize,
  }) {
    return [
      _FolderTile(
        key: const ValueKey('media-folder-imported'),
        label: 'Imported Media',
        itemSize: itemSize,
        badgeText: importCount > 0 ? importCount.toString() : null,
        accent: true,
        onOpen: (ref) => ref
            .read(mediaBrowserControllerProvider.notifier)
            .openImportedMedia(),
      ),
      _FolderTile(
        key: const ValueKey('media-folder-missing'),
        label: 'Missing Media',
        itemSize: itemSize,
        badgeText: missingCount > 0 ? missingCount.toString() : null,
        accent: missingCount > 0,
        onOpen: (ref) => ref
            .read(mediaBrowserControllerProvider.notifier)
            .openMissingMedia(),
      ),
      _FolderTile(
        key: const ValueKey('media-frame-folder-paint-layer-frames'),
        label: 'Paint Layer Frames',
        itemSize: itemSize,
        onOpen: (ref) => ref
            .read(mediaBrowserControllerProvider.notifier)
            .openPaintLayerFrames(),
      ),
      for (final composition in snapshot.compositions)
        _CompositionTile(
          key: ValueKey('media-composition-${composition.id}'),
          composition: composition,
          isDefault: composition.id == snapshot.defaultCompositionId,
          isActive: composition.id == snapshot.activeCompositionId,
          itemSize: itemSize,
        ),
    ];
  }

  List<Widget> _paintFramesSlivers(
    EngineFrameLibrarySnapshot library, {
    required double itemSize,
  }) {
    return [
      _FolderTile(
        key: const ValueKey('media-frame-folder-shared'),
        label: 'Shared',
        itemSize: itemSize,
        badgeText: library.sharedFrames.length.toString(),
        onOpen: (ref) => ref
            .read(mediaBrowserControllerProvider.notifier)
            .openSharedFrames(),
      ),
      _FolderTile(
        key: const ValueKey('media-frame-folder-unused'),
        label: 'Unused',
        itemSize: itemSize,
        badgeText: library.unusedFrames.length.toString(),
        onOpen: (ref) => ref
            .read(mediaBrowserControllerProvider.notifier)
            .openUnusedFrames(),
      ),
      for (final folder in library.layerFolders)
        _FolderTile(
          key: ValueKey('media-frame-folder-layer-${folder.layerId}'),
          label: folder.displayName,
          subtitle: folder.compositionName,
          itemSize: itemSize,
          badgeText: folder.frames.length.toString(),
          onOpen: (ref) => ref
              .read(mediaBrowserControllerProvider.notifier)
              .openLayerFrames(
                compositionId: folder.compositionId,
                layerId: folder.layerId,
              ),
        ),
    ];
  }

  List<Widget> _frameSlivers(
    List<EngineFrameLibraryFrame> frames, {
    required double itemSize,
  }) {
    return [
      for (final frame in frames)
        _FrameTile(
          key: ValueKey('media-frame-tile-${frame.payloadId}'),
          frame: frame,
          itemSize: itemSize,
        ),
    ];
  }

  List<Widget> _importedMediaSlivers(
    List<EngineImportedMediaSource> imported, {
    required double itemSize,
  }) {
    if (imported.isEmpty) {
      return const [];
    }
    return [
      for (final entry in imported)
        _ImportedMediaTile(
          key: ValueKey('media-import-tile-${entry.primaryUri}'),
          imported: entry,
          itemSize: itemSize,
        ),
    ];
  }

  List<Widget> _missingMediaSlivers(
    EngineProjectSnapshot snapshot, {
    required double itemSize,
  }) {
    final missingLayers = _missingMediaLayers(snapshot);
    return [
      for (final summary in missingLayers)
        _MissingMediaTile(
          key: ValueKey(
            'media-missing-tile-${summary.compositionId}-${summary.layerId}',
          ),
          summary: summary,
          itemSize: itemSize,
        ),
    ];
  }

  List<EngineFrameLibraryFrame> _layerFolderFrames(
    EngineFrameLibrarySnapshot? library,
    MediaBrowserState state,
  ) {
    if (library == null) {
      return const [];
    }
    for (final folder in library.layerFolders) {
      if (folder.compositionId == state.compositionId &&
          folder.layerId == state.layerId) {
        return folder.frames;
      }
    }
    return const [];
  }
}

class _MissingMediaSummary {
  const _MissingMediaSummary({
    required this.compositionId,
    required this.layerId,
    required this.compositionName,
    required this.layerName,
    required this.sourceUri,
  });

  final int compositionId;
  final int layerId;
  final String compositionName;
  final String layerName;
  final String sourceUri;
}

List<_MissingMediaSummary> _missingMediaLayers(EngineProjectSnapshot snapshot) {
  final out = <_MissingMediaSummary>[];
  for (final layer in snapshot.missingMediaLayers) {
    final composition = snapshot.compositions.firstWhere(
      (entry) => entry.id == layer.compositionId,
      orElse: () => snapshot.compositions.first,
    );
    out.add(
      _MissingMediaSummary(
        compositionId: layer.compositionId,
        layerId: layer.layerId,
        compositionName: composition.name,
        layerName: layer.layerName,
        sourceUri: layer.sourceUri,
      ),
    );
  }
  return out;
}

class _CompositionEmptyArea extends ConsumerWidget {
  const _CompositionEmptyArea();

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    return ContextMenu(
      items: [
        MenuButton(
          onPressed: (context) {
            ref.read(mediaPanelControllerProvider).createComposition();
          },
          child: const Text('New Composition'),
        ),
      ],
      child: GestureDetector(
        key: const ValueKey('media-composition-empty-area'),
        behavior: HitTestBehavior.opaque,
        onDoubleTap: () {
          ref.read(mediaPanelControllerProvider).createComposition();
        },
        child: ColoredBox(color: colors.panel),
      ),
    );
  }
}

class _FixedMediaGridDelegate extends rendering.SliverGridDelegate {
  const _FixedMediaGridDelegate({
    required this.itemSize,
    required this.labelExtent,
    required this.crossAxisSpacing,
    required this.mainAxisSpacing,
  });

  final double itemSize;
  final double labelExtent;
  final double crossAxisSpacing;
  final double mainAxisSpacing;

  @override
  rendering.SliverGridLayout getLayout(
    rendering.SliverConstraints constraints,
  ) {
    final crossAxisCount =
        ((constraints.crossAxisExtent + crossAxisSpacing) /
                (itemSize + crossAxisSpacing))
            .floor()
            .clamp(1, 1000000);
    return rendering.SliverGridRegularTileLayout(
      crossAxisCount: crossAxisCount,
      mainAxisStride: itemSize + labelExtent + mainAxisSpacing,
      crossAxisStride: itemSize + crossAxisSpacing,
      childMainAxisExtent: itemSize + labelExtent,
      childCrossAxisExtent: itemSize,
      reverseCrossAxis: rendering.axisDirectionIsReversed(
        constraints.crossAxisDirection,
      ),
    );
  }

  @override
  bool shouldRelayout(covariant _FixedMediaGridDelegate oldDelegate) {
    return itemSize != oldDelegate.itemSize ||
        labelExtent != oldDelegate.labelExtent ||
        crossAxisSpacing != oldDelegate.crossAxisSpacing ||
        mainAxisSpacing != oldDelegate.mainAxisSpacing;
  }
}

class _FolderTile extends ConsumerWidget {
  const _FolderTile({
    super.key,
    required this.label,
    required this.itemSize,
    required this.onOpen,
    this.subtitle,
    this.badgeText,
    this.accent = false,
  });

  final String label;
  final String? subtitle;
  final String? badgeText;
  final double itemSize;
  final bool accent;
  final void Function(WidgetRef ref) onOpen;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    final iconColor = accent
        ? colors.primary
        : colors.primary.withValues(alpha: 0.86);
    return GestureDetector(
      behavior: HitTestBehavior.opaque,
      onDoubleTap: () => onOpen(ref),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          SizedBox.square(
            dimension: itemSize,
            child: DecoratedBox(
              decoration: BoxDecoration(
                color: colors.card,
                border: Border.all(color: colors.border),
                borderRadius: BorderRadius.circular(AppDims.radiusSm),
              ),
              child: Stack(
                children: [
                  Center(
                    child: Icon(
                      Icons.folder_rounded,
                      size: (itemSize * 0.44).clamp(28, 64),
                      color: iconColor,
                    ),
                  ),
                  if (badgeText != null)
                    Positioned(
                      right: 6,
                      bottom: 5,
                      child: Text(badgeText!).xSmall.muted,
                    ),
                ],
              ),
            ),
          ),
          const SizedBox(height: 5),
          Text(
            label,
            textAlign: TextAlign.center,
            overflow: TextOverflow.ellipsis,
          ).xSmall.singleLine.ellipsis.foreground,
          if (subtitle != null)
            Text(
              subtitle!,
              textAlign: TextAlign.center,
              overflow: TextOverflow.ellipsis,
            ).xSmall.singleLine.ellipsis.muted,
        ],
      ),
    );
  }
}

class _FrameTile extends ConsumerWidget {
  const _FrameTile({super.key, required this.frame, required this.itemSize});

  final EngineFrameLibraryFrame frame;
  final double itemSize;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final visual = _FrameTileBody(frame: frame, itemSize: itemSize);
    return ContextMenu(
      items: [
        MenuButton(
          onPressed: (context) {
            unawaited(
              ref
                  .read(timelinePanelControllerProvider.notifier)
                  .createFrameReferenceAtActiveFrame(frame.payloadId),
            );
          },
          child: const Text('Place At Active Frame'),
        ),
        MenuButton(
          onPressed: (context) => _openDeleteFrameWarning(context, ref),
          child: const Text('Delete...'),
        ),
      ],
      child: Draggable<EngineFrameLibraryFrame>(
        key: ValueKey('media-frame-drag-${frame.payloadId}'),
        data: frame,
        feedback: _FrameDragFeedback(frame: frame),
        childWhenDragging: Opacity(opacity: 0.42, child: visual),
        child: visual,
      ),
    );
  }

  void _openDeleteFrameWarning(BuildContext context, WidgetRef ref) {
    unawaited(
      showFloatingConfirmationWindow(
        context: context,
        title: 'Delete frame',
        message: 'Delete frame ${frame.displayName}?',
        confirmLabel: 'OK',
        destructive: true,
        details: _DeleteFrameDetails(frame: frame),
        onConfirm: () async {
          await ref
              .read(engineServiceProvider.notifier)
              .deleteRasterPayloadReferences(payloadId: frame.payloadId);
          ref.invalidate(projectFrameLibraryProvider);
          await ref
              .read(timelinePanelControllerProvider.notifier)
              .refreshActiveCompositionLayers();
        },
      ),
    );
  }
}

class _DeleteFrameDetails extends StatelessWidget {
  const _DeleteFrameDetails({required this.frame});

  final EngineFrameLibraryFrame frame;

  @override
  Widget build(BuildContext context) {
    final references = frame.references;
    final layerCount = references
        .map((reference) => reference.layerKey)
        .toSet()
        .length;
    if (references.isEmpty) {
      return const Text(
        'This frame is not used anywhere. It will be permanently removed from the library.',
      ).xSmall.muted;
    }
    return Column(
      mainAxisSize: MainAxisSize.min,
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        Text(
          'This frame is used ${references.length} time${references.length == 1 ? '' : 's'} '
          'across $layerCount layer${layerCount == 1 ? '' : 's'}. All references will be '
          'removed and later cels in each affected layer will move into the deleted slots.',
        ).xSmall.muted,
        const SizedBox(height: AppDims.gapMd),
        ConstrainedBox(
          constraints: const BoxConstraints(maxHeight: 120),
          child: SingleChildScrollView(
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.stretch,
              children: [
                for (final reference in references.take(10))
                  Padding(
                    padding: const EdgeInsets.only(bottom: 3),
                    child: Text(
                      '${reference.compositionName} / ${reference.layerName}  '
                      '${reference.startFrame}-${reference.endExclusive - 1}',
                      overflow: TextOverflow.ellipsis,
                    ).xSmall.singleLine.ellipsis.foreground,
                  ),
                if (references.length > 10)
                  Text('+${references.length - 10} more').xSmall.muted,
              ],
            ),
          ),
        ),
      ],
    );
  }
}

class _FrameTileBody extends ConsumerWidget {
  const _FrameTileBody({required this.frame, required this.itemSize});

  final EngineFrameLibraryFrame frame;
  final double itemSize;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    final thumbnailSize = _thumbnailPixelSize(context, itemSize);
    final contentEpoch = ref
        .watch(rasterThumbnailContentEpochProvider)
        .maybeWhen(data: (value) => value, orElse: () => 0);
    final thumbnail = ref.watch(
      rasterPayloadThumbnailProvider(
        RasterPayloadThumbnailProviderKey(
          payloadId: frame.payloadId,
          outputSize: thumbnailSize,
          contentEpoch: contentEpoch,
        ),
      ),
    );
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        SizedBox.square(
          key: ValueKey('media-frame-preview-${frame.payloadId}'),
          dimension: itemSize,
          child: DecoratedBox(
            decoration: BoxDecoration(
              color: colors.card,
              border: Border.all(color: colors.border),
              borderRadius: BorderRadius.circular(AppDims.radiusSm),
            ),
            child: ClipRRect(
              borderRadius: BorderRadius.circular(AppDims.radiusSm),
              child: Stack(
                children: [
                  Positioned.fill(
                    child: thumbnail.maybeWhen(
                      data: (handle) => Texture(
                        textureId: handle.textureId,
                        filterQuality: FilterQuality.medium,
                      ),
                      orElse: () => Center(
                        child: Icon(
                          Icons.image_rounded,
                          size: (itemSize * 0.36).clamp(24, 52),
                          color: colors.mutedForeground,
                        ),
                      ),
                    ),
                  ),
                  if (frame.isUnused)
                    Positioned(
                      right: 5,
                      top: 5,
                      child: AppTooltip(
                        message: 'This frame is unreferenced anywhere.',
                        child: Icon(
                          Icons.warning_amber_rounded,
                          size: 16,
                          color: colors.destructive,
                        ),
                      ),
                    ),
                ],
              ),
            ),
          ),
        ),
        const SizedBox(height: 5),
        Text(
          frame.displayName,
          textAlign: TextAlign.center,
        ).xSmall.singleLine.ellipsis.foreground,
      ],
    );
  }
}

class _ImportedMediaTile extends ConsumerWidget {
  const _ImportedMediaTile({
    super.key,
    required this.imported,
    required this.itemSize,
  });

  final EngineImportedMediaSource imported;
  final double itemSize;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final icon = _iconForSource(imported.sourceType);
    final kindLabel = _labelForSource(imported.sourceType);
    final durationLabel = _formatDurationLabel(imported);
    final dimensionLabel = imported.width > 0 && imported.height > 0
        ? '${imported.width}×${imported.height}'
        : '?';
    final dragPayload = MediaDragPayload(imported: imported);
    return ContextMenu(
      items: [
        MenuButton(
          onPressed: (context) => _createMediaLayer(ref, imported),
          child: const Text('Place At Active Frame'),
        ),
        MenuButton(
          onPressed: (context) => _showSourcePath(ref, imported),
          child: const Text('Show Source Path'),
        ),
      ],
      child: _MediaDragWrapper(
        key: ValueKey('media-import-drag-${imported.primaryUri}'),
        dragPayload: dragPayload,
        displayName: imported.displayName,
        visual: _ImportedMediaTileBody(
          imported: imported,
          itemSize: itemSize,
          icon: icon,
          kindLabel: kindLabel,
          durationLabel: durationLabel,
          dimensionLabel: dimensionLabel,
        ),
      ),
    );
  }

  void _createMediaLayer(WidgetRef ref, EngineImportedMediaSource imported) {
    unawaited(
      ref
          .read(mediaImportControllerProvider.notifier)
          .createMediaLayerForImported(imported: imported),
    );
  }

  void _showSourcePath(WidgetRef ref, EngineImportedMediaSource imported) {
    ref.read(mediaImportControllerProvider.notifier).clearLastError();
    // Surfacing the path on the controller is a no-op right now but keeps the
    // surface consistent for future "copy path" affordances.
    final path = imported.primaryUri;
    if (path.isEmpty) {
      return;
    }
    debugPrint('[MediaPanel] imported source $path');
  }

  static IconData _iconForSource(EngineMediaSourceType sourceType) {
    return switch (sourceType) {
      EngineMediaSourceType.staticImage => Icons.image_rounded,
      EngineMediaSourceType.imageSequence => Icons.collections_rounded,
      EngineMediaSourceType.video => Icons.movie_creation_outlined,
    };
  }

  static String _labelForSource(EngineMediaSourceType sourceType) {
    return switch (sourceType) {
      EngineMediaSourceType.staticImage => 'Image',
      EngineMediaSourceType.imageSequence => 'Sequence',
      EngineMediaSourceType.video => 'Video',
    };
  }

  static String _formatDurationLabel(EngineImportedMediaSource imported) {
    final fps = imported.sourceFpsDenominator == 0
        ? 0.0
        : imported.sourceFpsNumerator / imported.sourceFpsDenominator;
    if (fps <= 0) {
      return imported.sourceType == EngineMediaSourceType.staticImage
          ? 'Still'
          : '${imported.durationFrames}f';
    }
    final seconds = imported.durationFrames / fps;
    if (seconds >= 60) {
      final minutes = seconds ~/ 60;
      final remaining = (seconds - minutes * 60).round();
      return '${minutes}m ${remaining.toString().padLeft(2, '0')}s';
    }
    return '${seconds.toStringAsFixed(seconds >= 10 ? 0 : 1)}s';
  }
}

class _MediaDragWrapper extends StatelessWidget {
  const _MediaDragWrapper({
    super.key,
    required this.dragPayload,
    required this.displayName,
    required this.visual,
  });

  final MediaDragPayload dragPayload;
  final String displayName;
  final Widget visual;

  @override
  Widget build(BuildContext context) {
    return Draggable<MediaDragPayload>(
      data: dragPayload,
      feedback: _ImportedDragFeedback(displayName: displayName),
      childWhenDragging: Opacity(opacity: 0.42, child: visual),
      child: visual,
    );
  }
}

class _ImportedMediaTileBody extends StatelessWidget {
  const _ImportedMediaTileBody({
    required this.imported,
    required this.itemSize,
    required this.icon,
    required this.kindLabel,
    required this.durationLabel,
    required this.dimensionLabel,
  });

  final EngineImportedMediaSource imported;
  final double itemSize;
  final IconData icon;
  final String kindLabel;
  final String durationLabel;
  final String dimensionLabel;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        SizedBox.square(
          key: ValueKey('media-import-preview-${imported.primaryUri}'),
          dimension: itemSize,
          child: DecoratedBox(
            decoration: BoxDecoration(
              color: colors.card,
              border: Border.all(color: colors.border),
              borderRadius: BorderRadius.circular(AppDims.radiusSm),
            ),
            child: ClipRRect(
              borderRadius: BorderRadius.circular(AppDims.radiusSm),
              child: Stack(
                children: [
                  Center(
                    child: Icon(
                      icon,
                      size: (itemSize * 0.42).clamp(26, 60),
                      color: colors.primary,
                    ),
                  ),
                  Positioned(
                    left: 5,
                    top: 5,
                    child: Container(
                      padding: const EdgeInsets.symmetric(
                        horizontal: 5,
                        vertical: 1,
                      ),
                      decoration: BoxDecoration(
                        color: colors.background.withValues(alpha: 0.78),
                        borderRadius: BorderRadius.circular(AppDims.radiusSm),
                      ),
                      child: Text(kindLabel).xSmall.foreground,
                    ),
                  ),
                  Positioned(
                    right: 5,
                    bottom: 5,
                    child: Text(
                      '$durationLabel · $dimensionLabel',
                    ).xSmall.muted,
                  ),
                ],
              ),
            ),
          ),
        ),
        const SizedBox(height: 5),
        Text(
          imported.displayName,
          textAlign: TextAlign.center,
          overflow: TextOverflow.ellipsis,
        ).xSmall.singleLine.ellipsis.foreground,
      ],
    );
  }
}

class _ImportedDragFeedback extends StatelessWidget {
  const _ImportedDragFeedback({required this.displayName});

  final String displayName;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return _DragFeedbackShell(
      borderColor: colors.primary.withValues(alpha: 0.7),
      child: Text(
        displayName,
        overflow: TextOverflow.ellipsis,
      ).small.singleLine.ellipsis.foreground,
    );
  }
}

class _MissingMediaTile extends ConsumerWidget {
  const _MissingMediaTile({
    super.key,
    required this.summary,
    required this.itemSize,
  });

  final _MissingMediaSummary summary;
  final double itemSize;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    return AppTooltip(
      message: summary.sourceUri,
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          SizedBox.square(
            key: ValueKey('media-missing-tile-${summary.compositionId}'),
            dimension: itemSize,
            child: DecoratedBox(
              decoration: BoxDecoration(
                color: colors.destructive.withValues(alpha: 0.10),
                border: Border.all(
                  color: colors.destructive.withValues(alpha: 0.7),
                ),
                borderRadius: BorderRadius.circular(AppDims.radiusSm),
              ),
              child: ClipRRect(
                borderRadius: BorderRadius.circular(AppDims.radiusSm),
                child: Stack(
                  children: [
                    Center(
                      child: Icon(
                        Icons.broken_image_rounded,
                        size: (itemSize * 0.42).clamp(26, 60),
                        color: colors.destructive,
                      ),
                    ),
                    Positioned(
                      left: 5,
                      top: 5,
                      child: Container(
                        padding: const EdgeInsets.symmetric(
                          horizontal: 5,
                          vertical: 1,
                        ),
                        decoration: BoxDecoration(
                          color: colors.background.withValues(alpha: 0.78),
                          borderRadius: BorderRadius.circular(AppDims.radiusSm),
                        ),
                        child: const Text('Missing').xSmall.foreground,
                      ),
                    ),
                  ],
                ),
              ),
            ),
          ),
          const SizedBox(height: 5),
          Text(
            summary.layerName,
            textAlign: TextAlign.center,
            overflow: TextOverflow.ellipsis,
          ).xSmall.singleLine.ellipsis.foreground,
          Text(
            summary.compositionName,
            textAlign: TextAlign.center,
            overflow: TextOverflow.ellipsis,
          ).xSmall.singleLine.ellipsis.muted,
          Text(
            summary.sourceUri,
            textAlign: TextAlign.center,
            overflow: TextOverflow.ellipsis,
          ).xSmall.singleLine.ellipsis.muted,
        ],
      ),
    );
  }
}

class MediaDragPayload {
  const MediaDragPayload({required this.imported});

  final EngineImportedMediaSource imported;
}

class _ImportMediaButton extends StatelessWidget {
  const _ImportMediaButton({
    required this.icon,
    required this.tooltip,
    required this.label,
    required this.enabled,
    required this.busy,
    required this.onPressed,
  });

  final IconData icon;
  final String tooltip;
  final String label;
  final bool enabled;
  final bool busy;
  final VoidCallback onPressed;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return AppTooltip(
      message: tooltip,
      child: GestureDetector(
        key: ValueKey('media-import-button-$label'),
        behavior: HitTestBehavior.opaque,
        onTap: enabled ? onPressed : null,
        child: Container(
          width: 60,
          height: 22,
          padding: const EdgeInsets.symmetric(horizontal: 4),
          decoration: BoxDecoration(
            color: enabled
                ? colors.editorControlSurfaceRaised
                : colors.editorControlSurface.withValues(alpha: 0.42),
            border: Border.all(
              color: enabled
                  ? colors.editorControlBorder
                  : colors.border.withValues(alpha: 0.62),
            ),
            borderRadius: BorderRadius.circular(AppDims.radiusSm),
          ),
          child: Row(
            mainAxisAlignment: MainAxisAlignment.center,
            children: [
              if (busy)
                SizedBox.square(
                  dimension: 10,
                  child: CircularProgressIndicator(
                    strokeWidth: 1.4,
                    color: colors.primary,
                  ),
                )
              else
                Icon(icon, size: 12, color: colors.foreground),
              const SizedBox(width: 4),
              Text(
                label,
                overflow: TextOverflow.ellipsis,
                style: TextStyle(
                  color: enabled ? colors.foreground : colors.mutedForeground,
                  fontSize: 11,
                  fontWeight: FontWeight.w600,
                ),
              ),
            ],
          ),
        ),
      ),
    );
  }
}

class _CompositionTile extends ConsumerStatefulWidget {
  const _CompositionTile({
    super.key,
    required this.composition,
    required this.isDefault,
    required this.isActive,
    required this.itemSize,
  });

  final EngineCompositionSnapshot composition;
  final bool isDefault;
  final bool isActive;
  final double itemSize;

  @override
  ConsumerState<_CompositionTile> createState() => _CompositionTileState();
}

class _CompositionTileState extends ConsumerState<_CompositionTile> {
  bool _hovered = false;
  bool _editingName = false;
  bool _committingName = false;
  late final TextEditingController _nameController;
  late final FocusNode _nameFocusNode;

  @override
  void initState() {
    super.initState();
    _nameController = TextEditingController(text: widget.composition.name);
    _nameFocusNode = FocusNode(
      debugLabel: 'media-composition-name-${widget.composition.id}',
    );
  }

  @override
  void didUpdateWidget(covariant _CompositionTile oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (!_editingName &&
        oldWidget.composition.name != widget.composition.name) {
      _nameController.text = widget.composition.name;
    }
  }

  @override
  void dispose() {
    _nameController.dispose();
    _nameFocusNode.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final visualTile = MouseRegion(
      onEnter: (_) => setState(() => _hovered = true),
      onExit: (_) => setState(() => _hovered = false),
      child: GestureDetector(
        key: ValueKey('media-composition-row-${widget.composition.id}'),
        behavior: HitTestBehavior.opaque,
        onDoubleTap: () {
          unawaited(
            ref
                .read(mediaPanelControllerProvider)
                .openComposition(widget.composition.id),
          );
        },
        child: _buildTile(context),
      ),
    );
    final tile =
        _compositionIsDraggable(widget.composition, isDefault: widget.isDefault)
        ? Draggable<EngineCompositionSnapshot>(
            key: ValueKey('media-composition-drag-${widget.composition.id}'),
            data: widget.composition,
            feedback: _CompositionDragFeedback(composition: widget.composition),
            childWhenDragging: Opacity(opacity: 0.42, child: visualTile),
            child: visualTile,
          )
        : visualTile;

    return ContextMenu(
      items: [
        MenuButton(
          onPressed: (context) {
            unawaited(
              ref
                  .read(mediaPanelControllerProvider)
                  .openComposition(widget.composition.id),
            );
          },
          child: const Text('Open'),
        ),
        MenuButton(
          onPressed: (context) => _startInlineRename(),
          child: const Text('Rename'),
        ),
        MenuButton(
          onPressed: (context) => _openCompositionSettings(),
          child: const Text('Composition Settings...'),
        ),
        MenuButton(
          onPressed: (context) {
            ref
                .read(mediaPanelControllerProvider)
                .openExportForComposition(widget.composition.id);
          },
          child: const Text('Export...'),
        ),
        MenuButton(
          enabled: !widget.isDefault,
          onPressed: !widget.isDefault
              ? (context) {
                  unawaited(
                    ref
                        .read(mediaPanelControllerProvider)
                        .setDefaultComposition(widget.composition.id),
                  );
                }
              : null,
          child: const Text('Set As Render Root'),
        ),
        MenuButton(
          enabled: !widget.isDefault,
          onPressed: !widget.isDefault
              ? (context) {
                  unawaited(
                    ref
                        .read(mediaPanelControllerProvider)
                        .deleteComposition(widget.composition.id),
                  );
                }
              : null,
          child: const Text('Delete'),
        ),
      ],
      child: tile,
    );
  }

  Widget _buildTile(BuildContext context) {
    final colors = ColorScheme.of(context);
    final background = widget.isActive
        ? Color.lerp(colors.panel, colors.primary, 0.22)!
        : _hovered
        ? Color.lerp(colors.panel, colors.foreground, 0.06)!
        : colors.card;
    return Column(
      key: widget.isActive
          ? ValueKey('media-composition-active-${widget.composition.id}')
          : null,
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        SizedBox.square(
          dimension: widget.itemSize,
          child: DecoratedBox(
            decoration: BoxDecoration(
              color: background,
              border: Border.all(color: colors.border),
              borderRadius: BorderRadius.circular(AppDims.radiusSm),
            ),
            child: Stack(
              children: [
                Positioned.fill(
                  child: ClipRRect(
                    borderRadius: BorderRadius.circular(AppDims.radiusSm),
                    child: Center(
                      child: Icon(
                        Icons.layers_rounded,
                        size: (widget.itemSize * 0.38).clamp(26, 56),
                        color: widget.isActive
                            ? colors.foreground
                            : colors.mutedForeground,
                      ),
                    ),
                  ),
                ),
                if (widget.isDefault)
                  Positioned(
                    key: ValueKey(
                      'media-composition-root-${widget.composition.id}',
                    ),
                    right: 5,
                    bottom: 5,
                    child: Text('ROOT').xSmall.foreground,
                  ),
              ],
            ),
          ),
        ),
        const SizedBox(height: 5),
        _editingName
            ? _CompositionRenameField(
                compositionId: widget.composition.id,
                controller: _nameController,
                focusNode: _nameFocusNode,
                onCancel: _cancelInlineRename,
                onCommit: _commitInlineRename,
              )
            : Text(
                widget.composition.name,
                textAlign: TextAlign.center,
                overflow: TextOverflow.ellipsis,
              ).xSmall.singleLine.ellipsis.foreground,
        Text(
          '${_formatDuration(widget.composition)}  ${_formatFps(widget.composition)}',
          textAlign: TextAlign.center,
          overflow: TextOverflow.ellipsis,
        ).xSmall.singleLine.ellipsis.muted,
      ],
    );
  }

  void _startInlineRename() {
    if (!_editingName) {
      setState(() => _editingName = true);
    }
    _nameController.value = TextEditingValue(
      text: widget.composition.name,
      selection: TextSelection(
        baseOffset: 0,
        extentOffset: widget.composition.name.length,
      ),
    );
    WidgetsBinding.instance.addPostFrameCallback((_) {
      if (mounted) {
        _nameFocusNode.requestFocus();
      }
    });
  }

  void _openCompositionSettings() {
    final composition = widget.composition;
    unawaited(
      showPopover<void>(
        context: context,
        alignment: Alignment.centerLeft,
        anchorAlignment: Alignment.centerRight,
        widthConstraint: PopoverConstraint.intrinsic,
        heightConstraint: PopoverConstraint.flexible,
        modal: false,
        regionGroupId: _compositionSettingsRegionGroupId,
        handler: OverlayHandler.popover,
        builder: (context) {
          return _CompositionSettingsPopover(composition: composition);
        },
      ).future,
    );
  }

  Future<void> _commitInlineRename() async {
    if (!_editingName || _committingName) {
      return;
    }
    _committingName = true;
    final trimmed = _nameController.text.trim();
    final oldName = widget.composition.name;
    if (trimmed.isNotEmpty && trimmed != oldName) {
      await ref
          .read(mediaPanelControllerProvider)
          .renameComposition(
            compositionId: widget.composition.id,
            name: trimmed,
          );
    } else {
      _nameController.text = oldName;
    }
    if (mounted) {
      setState(() => _editingName = false);
    }
    _committingName = false;
  }

  void _cancelInlineRename() {
    if (!_editingName) {
      return;
    }
    _nameController.text = widget.composition.name;
    _nameFocusNode.unfocus();
    setState(() => _editingName = false);
  }
}

class _CompositionSettingsPopover extends ConsumerStatefulWidget {
  const _CompositionSettingsPopover({required this.composition});

  final EngineCompositionSnapshot composition;

  @override
  ConsumerState<_CompositionSettingsPopover> createState() =>
      _CompositionSettingsPopoverState();
}

class _CompositionSettingsPopoverState
    extends ConsumerState<_CompositionSettingsPopover> {
  bool _busy = false;
  String? _errorMessage;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return SizedBox(
      key: ValueKey('media-composition-settings-${widget.composition.id}'),
      width: 440,
      child: DecoratedBox(
        decoration: BoxDecoration(
          color: colors.popover,
          border: Border.all(color: colors.border),
          borderRadius: BorderRadius.circular(AppDims.radius),
          boxShadow: [
            BoxShadow(
              color: colors.background.withValues(alpha: 0.24),
              blurRadius: 18,
              offset: const Offset(0, 10),
            ),
          ],
        ),
        child: CompositionSettingsForm(
          initialSettings: compositionSettingsFromSnapshot(widget.composition),
          submitLabel: 'Apply Settings',
          cancelLabel: 'Close',
          showPresets: true,
          popoverRegionGroupId: _compositionSettingsRegionGroupId,
          busy: _busy,
          enabled: true,
          errorMessage: _errorMessage,
          onCancel: () {
            unawaited(closeOverlay(context));
          },
          onSubmit: (settings, projectName) async {
            if (_busy) {
              return;
            }
            setState(() {
              _busy = true;
              _errorMessage = null;
            });
            try {
              await ref
                  .read(mediaPanelControllerProvider)
                  .updateCompositionSettings(
                    compositionId: widget.composition.id,
                    settings: settings,
                  );
              if (context.mounted) {
                await closeOverlay(context);
              }
            } catch (error) {
              if (mounted) {
                setState(() {
                  _busy = false;
                  _errorMessage = error.toString();
                });
              }
            }
          },
        ),
      ),
    );
  }
}

class _CompositionDragFeedback extends StatelessWidget {
  const _CompositionDragFeedback({required this.composition});

  final EngineCompositionSnapshot composition;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return _DragFeedbackShell(
      borderColor: colors.primary.withValues(alpha: 0.7),
      child: Text(
        composition.name,
        overflow: TextOverflow.ellipsis,
      ).small.singleLine.ellipsis.foreground,
    );
  }
}

class _FrameDragFeedback extends StatelessWidget {
  const _FrameDragFeedback({required this.frame});

  final EngineFrameLibraryFrame frame;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return _DragFeedbackShell(
      borderColor: colors.primary.withValues(alpha: 0.7),
      child: Text(
        frame.displayName,
        overflow: TextOverflow.ellipsis,
      ).small.singleLine.ellipsis.foreground,
    );
  }
}

class _DragFeedbackShell extends StatelessWidget {
  const _DragFeedbackShell({required this.child, required this.borderColor});

  final Widget child;
  final Color borderColor;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return SizedBox(
      width: 112,
      height: 38,
      child: DecoratedBox(
        decoration: BoxDecoration(
          color: Color.lerp(colors.panel, colors.primary, 0.28)!,
          border: Border.all(color: borderColor),
          borderRadius: BorderRadius.circular(AppDims.radiusSm),
          boxShadow: [
            BoxShadow(
              color: colors.background.withValues(alpha: 0.24),
              blurRadius: 12,
              offset: const Offset(0, 7),
            ),
          ],
        ),
        child: Padding(
          padding: const EdgeInsets.symmetric(horizontal: AppDims.panelPadLg),
          child: Align(alignment: Alignment.centerLeft, child: child),
        ),
      ),
    );
  }
}

class _CompositionRenameField extends StatelessWidget {
  const _CompositionRenameField({
    required this.compositionId,
    required this.controller,
    required this.focusNode,
    required this.onCancel,
    required this.onCommit,
  });

  final int compositionId;
  final TextEditingController controller;
  final FocusNode focusNode;
  final VoidCallback onCancel;
  final Future<void> Function() onCommit;

  @override
  Widget build(BuildContext context) {
    return Focus(
      focusNode: focusNode,
      onFocusChange: (focused) {
        if (!focused) {
          unawaited(onCommit());
        }
      },
      onKeyEvent: (_, event) {
        if (event is KeyDownEvent &&
            event.logicalKey == LogicalKeyboardKey.escape) {
          onCancel();
          return KeyEventResult.handled;
        }
        return KeyEventResult.ignored;
      },
      child: SizedBox(
        key: ValueKey('media-composition-name-input-$compositionId'),
        height: 22,
        child: TextField(
          controller: controller,
          onSubmitted: (_) => unawaited(onCommit()),
        ),
      ),
    );
  }
}

class _MediaItemSizeSlider extends ConsumerWidget {
  const _MediaItemSizeSlider({required this.value});

  final double value;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    const min = 72.0;
    const max = 168.0;
    const thumbSize = 8.0;
    final colors = ColorScheme.of(context);
    final normalized = ((value - min) / (max - min)).clamp(0.0, 1.0);
    return LayoutBuilder(
      builder: (context, constraints) {
        final usableWidth = (constraints.maxWidth - thumbSize).clamp(
          1.0,
          double.infinity,
        );

        void setFromX(double x) {
          final t = ((x - thumbSize / 2) / usableWidth).clamp(0.0, 1.0);
          ref
              .read(mediaBrowserControllerProvider.notifier)
              .setItemSize(min + t * (max - min));
        }

        return GestureDetector(
          behavior: HitTestBehavior.opaque,
          onTapDown: (details) => setFromX(details.localPosition.dx),
          onHorizontalDragUpdate: (details) =>
              setFromX(details.localPosition.dx),
          child: MouseRegion(
            cursor: SystemMouseCursors.click,
            child: Stack(
              alignment: Alignment.centerLeft,
              children: [
                Positioned(
                  left: thumbSize / 2,
                  right: thumbSize / 2,
                  child: Container(
                    height: 3,
                    decoration: BoxDecoration(
                      color: colors.editorSliderTrack,
                      borderRadius: BorderRadius.circular(AppDims.radiusSm),
                    ),
                  ),
                ),
                Positioned(
                  left: normalized * usableWidth,
                  child: SizedBox.square(
                    key: const ValueKey('media-item-size-slider-thumb'),
                    dimension: thumbSize,
                    child: DecoratedBox(
                      decoration: BoxDecoration(
                        color: colors.editorSliderThumb,
                        borderRadius: BorderRadius.circular(8),
                        border: Border.all(color: colors.editorControlBorder),
                      ),
                    ),
                  ),
                ),
              ],
            ),
          ),
        );
      },
    );
  }
}

class _MediaBreadcrumbSegment {
  const _MediaBreadcrumbSegment({
    required this.key,
    required this.label,
    this.location,
  });

  final String key;
  final String label;
  final MediaBrowserLocationKind? location;
}

List<_MediaBreadcrumbSegment> _breadcrumbSegments(
  MediaBrowserState state,
  EngineFrameLibrarySnapshot? library,
) {
  final segments = <_MediaBreadcrumbSegment>[
    _MediaBreadcrumbSegment(
      key: 'root',
      label: 'Media',
      location: state.location == MediaBrowserLocationKind.root
          ? null
          : MediaBrowserLocationKind.root,
    ),
  ];
  if (state.location == MediaBrowserLocationKind.root) {
    return segments;
  }

  switch (state.location) {
    case MediaBrowserLocationKind.importedMediaRoot:
      segments.add(
        const _MediaBreadcrumbSegment(key: 'imported', label: 'Imported Media'),
      );
      return segments;
    case MediaBrowserLocationKind.missingMedia:
      segments.add(
        const _MediaBreadcrumbSegment(key: 'missing', label: 'Missing Media'),
      );
      return segments;
    case MediaBrowserLocationKind.root:
      return segments;
    case MediaBrowserLocationKind.paintLayerFramesRoot:
    case MediaBrowserLocationKind.sharedFrames:
    case MediaBrowserLocationKind.unusedFrames:
    case MediaBrowserLocationKind.layerFrames:
      break;
  }

  segments.add(
    _MediaBreadcrumbSegment(
      key: 'paint-layer-frames',
      label: 'Paint Layer Frames',
      location: state.location == MediaBrowserLocationKind.paintLayerFramesRoot
          ? null
          : MediaBrowserLocationKind.paintLayerFramesRoot,
    ),
  );

  switch (state.location) {
    case MediaBrowserLocationKind.root:
    case MediaBrowserLocationKind.importedMediaRoot:
    case MediaBrowserLocationKind.missingMedia:
    case MediaBrowserLocationKind.paintLayerFramesRoot:
      break;
    case MediaBrowserLocationKind.sharedFrames:
      segments.add(
        const _MediaBreadcrumbSegment(key: 'shared', label: 'Shared'),
      );
    case MediaBrowserLocationKind.unusedFrames:
      segments.add(
        const _MediaBreadcrumbSegment(key: 'unused', label: 'Unused'),
      );
    case MediaBrowserLocationKind.layerFrames:
      segments.add(
        _MediaBreadcrumbSegment(
          key: 'layer-${state.compositionId}-${state.layerId}',
          label: _layerFolderName(library, state),
        ),
      );
  }
  return segments;
}

String _layerFolderName(
  EngineFrameLibrarySnapshot? library,
  MediaBrowserState state,
) {
  final folders =
      library?.layerFolders ?? const <EngineFrameLibraryLayerFolder>[];
  for (final folder in folders) {
    if (folder.compositionId == state.compositionId &&
        folder.layerId == state.layerId) {
      return folder.displayName;
    }
  }
  return 'Layer';
}

void _openBreadcrumbSegment(WidgetRef ref, MediaBrowserLocationKind location) {
  final controller = ref.read(mediaBrowserControllerProvider.notifier);
  switch (location) {
    case MediaBrowserLocationKind.root:
      controller.openRoot();
    case MediaBrowserLocationKind.paintLayerFramesRoot:
      controller.openPaintLayerFrames();
    case MediaBrowserLocationKind.sharedFrames:
      controller.openSharedFrames();
    case MediaBrowserLocationKind.unusedFrames:
      controller.openUnusedFrames();
    case MediaBrowserLocationKind.layerFrames:
      break;
    case MediaBrowserLocationKind.importedMediaRoot:
      controller.openImportedMedia();
    case MediaBrowserLocationKind.missingMedia:
      controller.openMissingMedia();
  }
}

int _thumbnailPixelSize(BuildContext context, double itemSize) {
  final ratio = MediaQuery.devicePixelRatioOf(context);
  return (itemSize * ratio).round().clamp(32, 1024).toInt();
}

String _formatDuration(EngineCompositionSnapshot composition) {
  final fps = composition.fpsDenominator == 0
      ? 0.0
      : composition.fpsNumerator / composition.fpsDenominator;
  if (fps <= 0) {
    return '${composition.durationFrames}f';
  }
  final seconds = composition.durationFrames / fps;
  if (seconds >= 60) {
    final minutes = seconds ~/ 60;
    final remaining = (seconds - minutes * 60).round().toString().padLeft(
      2,
      '0',
    );
    return '${minutes}m ${remaining}s';
  }
  return '${seconds.toStringAsFixed(seconds >= 10 ? 0 : 1)}s';
}

String _formatFps(EngineCompositionSnapshot composition) {
  if (composition.fpsDenominator == 0) {
    return '0 fps';
  }
  final fps = composition.fpsNumerator / composition.fpsDenominator;
  if (fps == fps.roundToDouble()) {
    return '${fps.round()} fps';
  }
  return '${fps.toStringAsFixed(2)} fps';
}

bool _compositionIsDraggable(
  EngineCompositionSnapshot composition, {
  required bool isDefault,
}) {
  return !isDefault && composition.id > 0;
}
