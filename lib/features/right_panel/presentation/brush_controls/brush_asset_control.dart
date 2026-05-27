import 'dart:async';
import 'dart:ui' as ui;

import 'package:animation_app/features/right_panel/application/brush_asset_library_controller.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_control_layout.dart';
import 'package:animation_app/features/right_panel/presentation/brush_controls/brush_text_field.dart';
import 'package:animation_app/shared/engine/brush_settings_service.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/ui/app_tooltip.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class BrushAssetControl extends ConsumerStatefulWidget {
  const BrushAssetControl({
    required this.kind,
    required this.uri,
    required this.onUriChanged,
    required this.label,
    super.key,
  });

  final BrushAssetKind kind;
  final String uri;
  final ValueChanged<String> onUriChanged;
  final String label;

  @override
  ConsumerState<BrushAssetControl> createState() => _BrushAssetControlState();
}

class _BrushAssetControlState extends ConsumerState<BrushAssetControl> {
  late Future<List<BrushManagedAsset>> _libraryFuture;
  bool _showManualUri = false;
  String? _importError;

  @override
  void initState() {
    super.initState();
    _libraryFuture = _loadLibrary();
  }

  @override
  void didUpdateWidget(covariant BrushAssetControl oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (oldWidget.kind != widget.kind) {
      _libraryFuture = _loadLibrary();
    }
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Column(
      spacing: AppDims.gapSm,
      children: [
        BrushControlRow(
          label: widget.label,
          child: Row(
            spacing: AppDims.gapSm,
            children: [
              Expanded(
                child: FutureBuilder<List<BrushManagedAsset>>(
                  future: _libraryFuture,
                  builder: (context, snapshot) {
                    final assets = snapshot.data ?? const <BrushManagedAsset>[];
                    final selected =
                        assets.any((asset) => asset.uri == widget.uri)
                        ? widget.uri
                        : null;
                    return BrushControlFrame(
                      child: Select<String>(
                        filled: true,
                        value: selected,
                        enabled: assets.isNotEmpty,
                        placeholder: Text(
                          _selectedAssetLabel(widget.uri),
                        ).small.muted,
                        itemBuilder: (context, value) {
                          final asset = assets.firstWhere(
                            (entry) => entry.uri == value,
                            orElse: () => BrushManagedAsset(
                              displayName: _selectedAssetLabel(value),
                              uri: value,
                              path: value,
                              extension: '',
                            ),
                          );
                          return Text(asset.displayName).small.foreground;
                        },
                        onChanged: (next) {
                          if (next != null) {
                            widget.onUriChanged(next);
                          }
                        },
                        popup: SelectPopup(
                          items: SelectItemList(
                            children: [
                              for (final asset in assets)
                                SelectItemButton(
                                  value: asset.uri,
                                  child: Text(
                                    asset.displayName,
                                  ).small.foreground,
                                ),
                            ],
                          ),
                        ).call,
                      ),
                    );
                  },
                ),
              ),
              _AssetIconButton(
                tooltip: 'Import ${_assetKindLabel(widget.kind)}',
                icon: Icons.folder_open,
                onPressed: _importAsset,
              ),
              _AssetIconButton(
                tooltip: 'Clear ${_assetKindLabel(widget.kind)}',
                icon: Icons.remove,
                onPressed: widget.uri.isEmpty
                    ? null
                    : () => widget.onUriChanged(''),
              ),
              _AssetIconButton(
                tooltip: 'Reload asset preview',
                icon: Icons.refresh,
                onPressed: widget.uri.isEmpty ? null : _reloadPreview,
              ),
              _AssetIconButton(
                tooltip: _showManualUri ? 'Hide manual URI' : 'Show manual URI',
                icon: Icons.edit,
                onPressed: () =>
                    setState(() => _showManualUri = !_showManualUri),
              ),
            ],
          ),
        ),
        _AssetPreviewRow(kind: widget.kind, uri: widget.uri),
        if (_importError != null)
          _AssetInfoFrame(
            child: Text(
              _importError!,
              style: TextStyle(color: colors.destructive, fontSize: 12),
            ),
          ),
        if (_showManualUri)
          DecoratedBox(
            decoration: BoxDecoration(
              color: colors.editorSubsectionSurface,
              border: Border.all(color: colors.editorControlBorder),
              borderRadius: BorderRadius.circular(AppDims.radiusSm),
            ),
            child: Padding(
              padding: const EdgeInsets.all(AppDims.gapSm),
              child: BrushTextField(
                fieldId: '${widget.kind.name}AssetUri',
                label: 'Manual URI',
                value: widget.uri,
                onChanged: widget.onUriChanged,
              ),
            ),
          ),
      ],
    );
  }

  Future<List<BrushManagedAsset>> _loadLibrary() {
    return ref
        .read(brushAssetLibraryControllerProvider)
        .listManagedAssets(widget.kind);
  }

  Future<void> _importAsset() async {
    try {
      final asset = await ref
          .read(brushAssetLibraryControllerProvider)
          .importWithPicker(widget.kind);
      if (!mounted || asset == null) {
        return;
      }
      setState(() {
        _importError = null;
        _libraryFuture = _loadLibrary();
      });
      widget.onUriChanged(asset.uri);
    } catch (error) {
      if (!mounted) {
        return;
      }
      setState(() => _importError = 'Import failed: $error');
    }
  }

  void _reloadPreview() {
    if (widget.uri.isEmpty) {
      return;
    }
    final request = _previewRequest(ref, widget.kind, widget.uri);
    ref.invalidate(brushAssetPreviewProvider(request));
    setState(() => _libraryFuture = _loadLibrary());
  }
}

class _AssetPreviewRow extends ConsumerWidget {
  const _AssetPreviewRow({required this.kind, required this.uri});

  final BrushAssetKind kind;
  final String uri;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    if (uri.trim().isEmpty) {
      return _AssetInfoFrame(
        child: Text(
          'No asset selected',
          style: TextStyle(color: colors.mutedForeground, fontSize: 12),
        ),
      );
    }

    final request = _previewRequest(ref, kind, uri);
    final preview = ref.watch(brushAssetPreviewProvider(request));
    return preview.when(
      data: (data) => _AssetInfoFrame(
        child: Row(
          spacing: AppDims.gapMd,
          children: [
            _AssetPreviewImage(preview: data),
            Expanded(child: _PreviewMetadata(preview: data)),
          ],
        ),
      ),
      loading: () => _AssetInfoFrame(
        child: Text(
          'Loading preview...',
          style: TextStyle(color: colors.mutedForeground, fontSize: 12),
        ),
      ),
      error: (error, _) => _AssetInfoFrame(
        child: Text(
          'Preview unavailable',
          style: TextStyle(color: colors.destructive, fontSize: 12),
        ),
      ),
    );
  }
}

class _PreviewMetadata extends StatelessWidget {
  const _PreviewMetadata({required this.preview});

  final BrushAssetPreview preview;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final type = preview.previewFrameCount > 1 ? 'Animated' : 'Static';
    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      spacing: 2,
      children: [
        Text(
          preview.name,
          maxLines: 1,
          overflow: TextOverflow.ellipsis,
        ).small.foreground,
        Text(
          '$type  ${preview.width}x${preview.height}  '
          '${preview.layerCount} layer${preview.layerCount == 1 ? '' : 's'}',
          maxLines: 1,
          overflow: TextOverflow.ellipsis,
          style: TextStyle(color: colors.mutedForeground, fontSize: 11),
        ),
      ],
    );
  }
}

class _AssetPreviewImage extends StatelessWidget {
  const _AssetPreviewImage({required this.preview});

  final BrushAssetPreview preview;

  @override
  Widget build(BuildContext context) {
    final frame = preview.frames.isEmpty ? null : preview.frames.first;
    return Container(
      width: 44,
      height: 44,
      clipBehavior: Clip.antiAlias,
      decoration: BoxDecoration(
        color: ColorScheme.of(context).editorControlSurface,
        border: Border.all(color: ColorScheme.of(context).editorControlBorder),
        borderRadius: BorderRadius.circular(AppDims.radiusSm),
      ),
      child: frame == null
          ? const SizedBox.shrink()
          : _AnimatedRgbaPreview(frames: preview.frames),
    );
  }
}

class _AnimatedRgbaPreview extends StatefulWidget {
  const _AnimatedRgbaPreview({required this.frames});

  final List<BrushAssetPreviewFrame> frames;

  @override
  State<_AnimatedRgbaPreview> createState() => _AnimatedRgbaPreviewState();
}

class _AnimatedRgbaPreviewState extends State<_AnimatedRgbaPreview> {
  Timer? _timer;
  ui.Image? _image;
  int _index = 0;
  Object? _decodeToken;

  @override
  void initState() {
    super.initState();
    _decodeCurrentFrame();
    _startTimer();
  }

  @override
  void didUpdateWidget(covariant _AnimatedRgbaPreview oldWidget) {
    super.didUpdateWidget(oldWidget);
    if (oldWidget.frames != widget.frames) {
      _index = 0;
      _decodeCurrentFrame();
      _startTimer();
    }
  }

  @override
  void dispose() {
    _timer?.cancel();
    _image?.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final image = _image;
    return image == null
        ? const SizedBox.shrink()
        : RawImage(
            image: image,
            fit: BoxFit.contain,
            filterQuality: FilterQuality.none,
          );
  }

  void _startTimer() {
    _timer?.cancel();
    if (widget.frames.length <= 1) {
      return;
    }
    _timer = Timer.periodic(const Duration(milliseconds: 140), (_) {
      if (!mounted || widget.frames.isEmpty) {
        return;
      }
      _index = (_index + 1) % widget.frames.length;
      _decodeCurrentFrame();
    });
  }

  void _decodeCurrentFrame() {
    if (widget.frames.isEmpty) {
      return;
    }
    final token = Object();
    _decodeToken = token;
    final frame = widget.frames[_index.clamp(0, widget.frames.length - 1)];
    ui.decodeImageFromPixels(
      frame.rgba8,
      frame.width,
      frame.height,
      ui.PixelFormat.rgba8888,
      (image) {
        if (!mounted || _decodeToken != token) {
          image.dispose();
          return;
        }
        final previous = _image;
        setState(() => _image = image);
        previous?.dispose();
      },
    );
  }
}

class _AssetInfoFrame extends StatelessWidget {
  const _AssetInfoFrame({required this.child});

  final Widget child;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    return Container(
      width: double.infinity,
      constraints: const BoxConstraints(minHeight: 52),
      padding: const EdgeInsets.all(AppDims.gapSm),
      decoration: BoxDecoration(
        color: colors.editorControlSurface.withValues(alpha: 0.58),
        border: Border.all(color: colors.editorControlBorder),
        borderRadius: BorderRadius.circular(AppDims.radiusSm),
      ),
      child: Align(alignment: Alignment.centerLeft, child: child),
    );
  }
}

class _AssetIconButton extends StatelessWidget {
  const _AssetIconButton({
    required this.tooltip,
    required this.icon,
    required this.onPressed,
  });

  final String tooltip;
  final IconData icon;
  final VoidCallback? onPressed;

  @override
  Widget build(BuildContext context) {
    return SizedBox(
      width: brushControlHeight,
      height: brushControlHeight,
      child: AppTooltip(
        message: tooltip,
        child: IconButton.ghost(
          enabled: onPressed != null,
          onPressed: onPressed,
          icon: Icon(icon, size: 14),
        ),
      ),
    );
  }
}

BrushAssetPreviewRequest _previewRequest(
  WidgetRef ref,
  BrushAssetKind kind,
  String uri,
) {
  final service = ref.read(brushAssetLibraryControllerProvider);
  return BrushAssetPreviewRequest(
    kind: kind,
    uri: uri,
    cacheKey: service.previewCacheKey(uri),
  );
}

String _selectedAssetLabel(String uri) {
  if (uri.trim().isEmpty) {
    return 'Select asset';
  }
  final parsed = Uri.tryParse(uri);
  final path = parsed?.scheme == 'file' && parsed!.pathSegments.isNotEmpty
      ? parsed.pathSegments.last
      : null;
  return path == null || path.isEmpty ? uri : path;
}

String _assetKindLabel(BrushAssetKind kind) => switch (kind) {
  BrushAssetKind.tip => 'brush tip',
  BrushAssetKind.mask => 'mask',
};
