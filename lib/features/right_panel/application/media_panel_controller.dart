import 'dart:io';

import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/shared/engine/engine_frame_library_provider.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/platform/platform.dart';
import 'package:file_picker/file_picker.dart';
import 'package:flutter/services.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:path/path.dart' as p;

final mediaBrowserControllerProvider =
    NotifierProvider<MediaBrowserController, MediaBrowserState>(
      MediaBrowserController.new,
    );

final mediaFilePickerClientProvider = Provider<MediaFilePickerClient>(
  (ref) => const FilePickerMediaFilePickerClient(),
);

final mediaImportControllerProvider =
    NotifierProvider<MediaImportController, MediaImportState>(
      MediaImportController.new,
    );

enum MediaBrowserLocationKind {
  root,
  paintLayerFramesRoot,
  sharedFrames,
  unusedFrames,
  layerFrames,
  importedMediaRoot,
  missingMedia,
}

enum MediaImportKind { file, folder }

enum MediaImportPlacement { mediaLayer, paintCels }

class MediaBrowserState {
  const MediaBrowserState({
    this.location = MediaBrowserLocationKind.root,
    this.compositionId = 0,
    this.layerId = 0,
    this.itemSize = 104,
  });

  final MediaBrowserLocationKind location;
  final int compositionId;
  final int layerId;
  final double itemSize;

  MediaBrowserState copyWith({
    MediaBrowserLocationKind? location,
    int? compositionId,
    int? layerId,
    double? itemSize,
  }) {
    return MediaBrowserState(
      location: location ?? this.location,
      compositionId: compositionId ?? this.compositionId,
      layerId: layerId ?? this.layerId,
      itemSize: itemSize ?? this.itemSize,
    );
  }
}

class MediaImportState {
  const MediaImportState({this.importingKind, this.lastErrorMessage});

  final MediaImportKind? importingKind;
  final String? lastErrorMessage;

  bool get isImporting => importingKind != null;

  MediaImportState copyWith({
    Object? importingKind = _sentinel,
    Object? lastErrorMessage = _sentinel,
  }) {
    return MediaImportState(
      importingKind: identical(importingKind, _sentinel)
          ? this.importingKind
          : importingKind as MediaImportKind?,
      lastErrorMessage: identical(lastErrorMessage, _sentinel)
          ? this.lastErrorMessage
          : lastErrorMessage as String?,
    );
  }
}

const Object _sentinel = Object();

class MediaBrowserController extends Notifier<MediaBrowserState> {
  @override
  MediaBrowserState build() => const MediaBrowserState();

  bool get canGoUp => state.location != MediaBrowserLocationKind.root;

  void goUp() {
    switch (state.location) {
      case MediaBrowserLocationKind.root:
        return;
      case MediaBrowserLocationKind.paintLayerFramesRoot:
      case MediaBrowserLocationKind.importedMediaRoot:
      case MediaBrowserLocationKind.missingMedia:
        openRoot();
      case MediaBrowserLocationKind.sharedFrames:
      case MediaBrowserLocationKind.unusedFrames:
      case MediaBrowserLocationKind.layerFrames:
        openPaintLayerFrames();
    }
  }

  void openRoot() {
    state = state.copyWith(
      location: MediaBrowserLocationKind.root,
      compositionId: 0,
      layerId: 0,
    );
  }

  void openPaintLayerFrames() {
    state = state.copyWith(
      location: MediaBrowserLocationKind.paintLayerFramesRoot,
      compositionId: 0,
      layerId: 0,
    );
  }

  void openSharedFrames() {
    state = state.copyWith(
      location: MediaBrowserLocationKind.sharedFrames,
      compositionId: 0,
      layerId: 0,
    );
  }

  void openUnusedFrames() {
    state = state.copyWith(
      location: MediaBrowserLocationKind.unusedFrames,
      compositionId: 0,
      layerId: 0,
    );
  }

  void openLayerFrames({required int compositionId, required int layerId}) {
    state = state.copyWith(
      location: MediaBrowserLocationKind.layerFrames,
      compositionId: compositionId,
      layerId: layerId,
    );
  }

  void openImportedMedia() {
    state = state.copyWith(
      location: MediaBrowserLocationKind.importedMediaRoot,
      compositionId: 0,
      layerId: 0,
    );
  }

  void openMissingMedia() {
    state = state.copyWith(
      location: MediaBrowserLocationKind.missingMedia,
      compositionId: 0,
      layerId: 0,
    );
  }

  void setItemSize(double itemSize) {
    state = state.copyWith(itemSize: itemSize.clamp(72, 168).toDouble());
  }
}

abstract class MediaFilePickerClient {
  const MediaFilePickerClient();

  Future<String?> pickMediaFile();

  Future<String?> pickMediaFolder();

  Future<List<String>> pickMediaFiles();
}

class StaticMediaFilePicker implements MediaFilePickerClient {
  const StaticMediaFilePicker();

  @override
  Future<String?> pickMediaFile() async => null;

  @override
  Future<String?> pickMediaFolder() async => null;

  @override
  Future<List<String>> pickMediaFiles() async => const <String>[];
}

class FilePickerMediaFilePickerClient implements MediaFilePickerClient {
  const FilePickerMediaFilePickerClient({
    this.nativeDialogs = const MethodChannelNativeFileDialogClient(),
  });

  final NativeFileDialogClient nativeDialogs;

  @override
  Future<String?> pickMediaFile() {
    return _runGuarded(() async {
      if (Platform.isWindows) {
        return nativeDialogs.pickOpenFile(
          title: 'Import Media',
          filterLabel: 'Supported Media',
          allowedExtensions: MediaImportController.supportedFileExtensions,
        );
      }
      final result = await FilePicker.pickFiles(
        type: FileType.custom,
        allowMultiple: false,
        allowedExtensions: MediaImportController.supportedFileExtensions,
      );
      return result?.files.singleOrNull?.path;
    });
  }

  @override
  Future<String?> pickMediaFolder() {
    return _runGuarded(() async {
      if (Platform.isWindows) {
        return nativeDialogs.pickDirectory(title: 'Import Media Folder');
      }
      return FilePicker.getDirectoryPath();
    });
  }

  @override
  Future<List<String>> pickMediaFiles() async {
    if (_pickerActive) {
      await SystemSound.play(SystemSoundType.alert);
      return const <String>[];
    }
    _pickerActive = true;
    try {
      if (Platform.isWindows) {
        return await nativeDialogs.pickOpenFiles(
          title: 'Import Image Sequence',
          filterLabel: 'Supported Still Images',
          allowedExtensions: MediaImportController.supportedImageSequenceExtensions,
        );
      }
      final result = await FilePicker.pickFiles(
        type: FileType.custom,
        allowMultiple: true,
        allowedExtensions: MediaImportController.supportedImageSequenceExtensions,
      );
      if (result == null) {
        return const <String>[];
      }
      return result.files
          .map((file) => file.path)
          .whereType<String>()
          .toList(growable: false);
    } finally {
      _pickerActive = false;
    }
  }

  static bool _pickerActive = false;

  Future<T?> _runGuarded<T>(Future<T?> Function() pick) async {
    if (_pickerActive) {
      await SystemSound.play(SystemSoundType.alert);
      return null;
    }
    _pickerActive = true;
    try {
      return await pick();
    } finally {
      _pickerActive = false;
    }
  }
}

class MediaImportController extends Notifier<MediaImportState> {
  static const List<String> supportedImageSequenceExtensions = <String>[
    'bmp',
    'dds',
    'dng',
    'dpx',
    'exr',
    'hdr',
    'j2c',
    'j2k',
    'jpg',
    'jpeg',
    'jls',
    'jpc',
    'jp2',
    'jps',
    'jxl',
    'jxs',
    'ljpg',
    'mng',
    'mpo',
    'pam',
    'pbm',
    'pcd',
    'pcx',
    'pct',
    'pfm',
    'pgm',
    'pgmyuv',
    'phm',
    'pic',
    'pict',
    'pix',
    'png',
    'pnm',
    'pns',
    'ppm',
    'ptx',
    'qoi',
    'ras',
    'raw',
    'rs',
    'sgi',
    'sun',
    'sunras',
    'tga',
    'tif',
    'tiff',
    'timg',
    'vbn',
    'wbmp',
    'webp',
    'xbm',
    'xface',
    'ximg',
    'xpm',
    'xwd',
    'y',
    'yuv10',
  ];

  static const List<String> supportedFileExtensions = <String>[
    'aac',
    'aif',
    'aiff',
    'flac',
    'm4a',
    'mp3',
    'ogg',
    'opus',
    'wav',
    'wma',
    'avi',
    'bmp',
    'cri',
    'dds',
    'dng',
    'dpx',
    'exr',
    'hdr',
    'im1',
    'im8',
    'im24',
    'im32',
    'img',
    'j2c',
    'j2k',
    'jpg',
    'jpeg',
    'jls',
    'jpc',
    'jp2',
    'jps',
    'jxl',
    'jxs',
    'ljpg',
    'm4v',
    'mkv',
    'mng',
    'mov',
    'mp4',
    'mpg1-img',
    'mpg2-img',
    'mpg4-img',
    'mpo',
    'pam',
    'pbm',
    'pcd',
    'pcx',
    'pct',
    'pfm',
    'pgm',
    'pgmyuv',
    'phm',
    'pic',
    'pict',
    'pix',
    'png',
    'pnm',
    'pns',
    'ppm',
    'ptx',
    'qoi',
    'ras',
    'raw',
    'rs',
    'sgi',
    'sun',
    'sunras',
    'svg',
    'svgz',
    'tga',
    'tif',
    'tiff',
    'timg',
    'vbn',
    'wbmp',
    'webm',
    'webp',
    'xbm',
    'xface',
    'ximg',
    'xpm',
    'xwd',
    'y',
    'yuv10',
  ];

  @override
  MediaImportState build() => const MediaImportState();

  Future<void> importMediaFile({String? explicitPath}) async {
    await importMediaFileWithProbe(
      explicitPath: explicitPath,
      choosePlacement: (_) async => MediaImportPlacement.mediaLayer,
    );
  }

  Future<void> importMediaFileWithProbe({
    String? explicitPath,
    required Future<MediaImportPlacement?> Function(
      EngineMediaImportProbe probe,
    )
    choosePlacement,
  }) async {
    if (state.isImporting) {
      return;
    }
    final picker = ref.read(mediaFilePickerClientProvider);
    final path = explicitPath ?? await picker.pickMediaFile();
    if (path == null || path.trim().isEmpty) {
      return;
    }
    if (!_isSupportedPath(path)) {
      state = state.copyWith(
        importingKind: null,
        lastErrorMessage: 'Unsupported media file: ${p.basename(path)}',
      );
      return;
    }
    state = state.copyWith(
      importingKind: MediaImportKind.file,
      lastErrorMessage: null,
    );
    try {
      final engine = ref.read(engineServiceProvider.notifier);
      final probe = await engine.probeMediaImportFile(path: path);
      if (!probe.isSupported) {
        state = state.copyWith(
          importingKind: null,
          lastErrorMessage: 'Unsupported media file: ${p.basename(path)}',
        );
        return;
      }
      if (probe.isStill || probe.isSequence) {
        final placement = await choosePlacement(probe);
        if (placement == null) {
          state = state.copyWith(importingKind: null);
          return;
        }
        if (placement == MediaImportPlacement.paintCels) {
          if (probe.kind == EngineMediaImportProbeKind.imageSequence) {
            await _importSequenceFolderAsPaintLayerPath(p.dirname(path));
          } else {
            await _importStillAsPaintLayerPath(path);
          }
          state = state.copyWith(importingKind: null);
          return;
        }
      }
      await engine.importMediaFile(path: path);
      state = state.copyWith(importingKind: null);
    } catch (error) {
      state = state.copyWith(
        importingKind: null,
        lastErrorMessage: 'Import media file failed: $error',
      );
    }
  }

  Future<void> importStillAsPaintLayer({String? explicitPath}) async {
    if (state.isImporting) {
      return;
    }
    final picker = ref.read(mediaFilePickerClientProvider);
    final path = explicitPath ?? await picker.pickMediaFile();
    if (path == null || path.trim().isEmpty) {
      return;
    }
    if (!_isSupportedPath(path)) {
      state = state.copyWith(
        importingKind: null,
        lastErrorMessage: 'Unsupported media file: ${p.basename(path)}',
      );
      return;
    }
    state = state.copyWith(
      importingKind: MediaImportKind.file,
      lastErrorMessage: null,
    );
    try {
      await _importStillAsPaintLayerPath(path);
      state = state.copyWith(importingKind: null);
    } catch (error) {
      state = state.copyWith(
        importingKind: null,
        lastErrorMessage: 'Import paint layer failed: $error',
      );
    }
  }

  Future<void> importMediaFolder({String? explicitPath}) async {
    await importMediaFolderWithProbe(
      explicitPath: explicitPath,
      choosePlacement: (_) async => MediaImportPlacement.mediaLayer,
    );
  }

  Future<void> importMediaFolderWithProbe({
    String? explicitPath,
    required Future<MediaImportPlacement?> Function(
      EngineMediaImportProbe probe,
    )
    choosePlacement,
  }) async {
    if (state.isImporting) {
      return;
    }
    final picker = ref.read(mediaFilePickerClientProvider);
    final path = explicitPath ?? await picker.pickMediaFolder();
    if (path == null || path.trim().isEmpty) {
      return;
    }
    state = state.copyWith(
      importingKind: MediaImportKind.folder,
      lastErrorMessage: null,
    );
    try {
      final engine = ref.read(engineServiceProvider.notifier);
      final probe = await engine.probeMediaImportFolder(folderPath: path);
      if (!probe.isSupported) {
        state = state.copyWith(
          importingKind: null,
          lastErrorMessage:
              'No supported media sequences or videos found in ${p.basename(path)}.',
        );
        return;
      }
      if (probe.isSingleSequenceFolder) {
        final placement = await choosePlacement(probe);
        if (placement == null) {
          state = state.copyWith(importingKind: null);
          return;
        }
        if (placement == MediaImportPlacement.paintCels) {
          await _importSequenceFolderAsPaintLayerPath(path);
          state = state.copyWith(importingKind: null);
          return;
        }
      }
      final imported = await engine.importMediaFolder(folderPath: path);
      if (imported.isEmpty) {
        state = state.copyWith(
          importingKind: null,
          lastErrorMessage:
              'No supported media sequences or videos found in ${p.basename(path)}.',
        );
        return;
      }
      state = state.copyWith(importingKind: null);
    } catch (error) {
      state = state.copyWith(
        importingKind: null,
        lastErrorMessage: 'Import media folder failed: $error',
      );
    }
  }

  Future<void> importSequenceFolderAsPaintLayer({String? explicitPath}) async {
    if (state.isImporting) {
      return;
    }
    final picker = ref.read(mediaFilePickerClientProvider);
    final path = explicitPath ?? await picker.pickMediaFolder();
    if (path == null || path.trim().isEmpty) {
      return;
    }
    state = state.copyWith(
      importingKind: MediaImportKind.folder,
      lastErrorMessage: null,
    );
    try {
      await _importSequenceFolderAsPaintLayerPath(path);
      state = state.copyWith(importingKind: null);
    } catch (error) {
      state = state.copyWith(
        importingKind: null,
        lastErrorMessage: 'Import paint sequence failed: $error',
      );
    }
  }

  Future<void> importMediaSequenceFiles({List<String>? explicitPaths}) async {
    if (state.isImporting) {
      return;
    }
    final picker = ref.read(mediaFilePickerClientProvider);
    final paths = explicitPaths ?? await picker.pickMediaFiles();
    if (paths.length < 2) {
      state = state.copyWith(
        importingKind: null,
        lastErrorMessage: 'Select at least 2 images to import a sequence.',
      );
      return;
    }
    state = state.copyWith(
      importingKind: MediaImportKind.file,
      lastErrorMessage: null,
    );
    try {
      final engine = ref.read(engineServiceProvider.notifier);
      final imported = await engine.importMediaFiles(paths: paths);
      if (imported.isEmpty) {
        state = state.copyWith(
          importingKind: null,
          lastErrorMessage: 'No images were imported from the selection.',
        );
        return;
      }
      state = state.copyWith(importingKind: null);
    } catch (error) {
      state = state.copyWith(
        importingKind: null,
        lastErrorMessage: 'Import media sequence failed: $error',
      );
    }
  }

  Future<bool> createMediaLayerForImported({
    required EngineImportedMediaSource imported,
    int? compositionId,
    int? startFrame,
    String? name,
  }) async {
    if (!imported.canCreateMediaLayer || !canCreateMediaLayerFromImport()) {
      return false;
    }
    final engine = ref.read(engineServiceProvider);
    if (!engine.initialized || !engine.projectReady) {
      state = state.copyWith(
        lastErrorMessage: 'Open or create a project before placing media.',
      );
      return false;
    }
    final targetCompositionId =
        compositionId ??
        ref.read(viewportPanelControllerProvider).activeCompositionId;
    if (targetCompositionId <= 0) {
      state = state.copyWith(
        lastErrorMessage: 'No active composition. Open a composition first.',
      );
      return false;
    }
    final resolvedStartFrame =
        startFrame ?? ref.read(timelinePanelControllerProvider).activeFrame;
    final labelSlot = _defaultLabelSlotFor(imported.sourceType);
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .createMediaLayer(
            compositionId: targetCompositionId,
            importedMedia: imported,
            startFrame: resolvedStartFrame,
            labelSlot: labelSlot,
            name: name ?? imported.displayName,
          );
      if (ref.read(viewportPanelControllerProvider).activeCompositionId ==
          targetCompositionId) {
        await ref
            .read(timelinePanelControllerProvider.notifier)
            .refreshActiveCompositionLayers();
      }
      state = state.copyWith(lastErrorMessage: null);
      return true;
    } catch (error) {
      state = state.copyWith(
        lastErrorMessage: 'Create media layer failed: $error',
      );
      return false;
    }
  }

  Future<bool> placeImportedMediaAtActiveFrame({
    required EngineImportedMediaSource imported,
    int? compositionId,
    int? startFrame,
    String? name,
  }) async {
    if (imported.canCreateMediaLayer) {
      final createdMedia = await createMediaLayerForImported(
        imported: imported,
        compositionId: compositionId,
        startFrame: startFrame,
        name: name,
      );
      if (!createdMedia) {
        return false;
      }
    }
    if (imported.canCreateAudioLayer) {
      return createAudioLayerForImported(
        imported: imported,
        compositionId: compositionId,
        startFrame: startFrame,
        name: name,
      );
    }
    return false;
  }

  Future<bool> createAudioLayerForImported({
    required EngineImportedMediaSource imported,
    int? compositionId,
    int? startFrame,
    String? name,
  }) async {
    if (!imported.canCreateAudioLayer || !canCreateMediaLayerFromImport()) {
      return false;
    }
    final engine = ref.read(engineServiceProvider);
    if (!engine.initialized || !engine.projectReady) {
      state = state.copyWith(
        lastErrorMessage: 'Open or create a project before placing media.',
      );
      return false;
    }
    final targetCompositionId =
        compositionId ??
        ref.read(viewportPanelControllerProvider).activeCompositionId;
    if (targetCompositionId <= 0) {
      state = state.copyWith(
        lastErrorMessage: 'No active composition. Open a composition first.',
      );
      return false;
    }
    final resolvedStartFrame =
        startFrame ?? ref.read(timelinePanelControllerProvider).activeFrame;
    final labelSlot = _defaultLabelSlotFor(imported.sourceType);
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .createAudioLayer(
            compositionId: targetCompositionId,
            importedMedia: imported,
            startFrame: resolvedStartFrame,
            labelSlot: labelSlot,
            name: name ?? imported.displayName,
          );
      if (ref.read(viewportPanelControllerProvider).activeCompositionId ==
          targetCompositionId) {
        await ref
            .read(timelinePanelControllerProvider.notifier)
            .refreshActiveCompositionLayers();
      }
      state = state.copyWith(lastErrorMessage: null);
      return true;
    } catch (error) {
      state = state.copyWith(
        lastErrorMessage: 'Create audio layer failed: $error',
      );
      return false;
    }
  }

  Future<void> removeImportedMedia(EngineImportedMediaSource imported) async {
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .removeImportedMedia(importedMedia: imported);
      await ref
          .read(timelinePanelControllerProvider.notifier)
          .refreshActiveCompositionLayers();
      state = state.copyWith(lastErrorMessage: null);
    } catch (error) {
      state = state.copyWith(lastErrorMessage: 'Remove media failed: $error');
    }
  }

  Future<void> removeImportedMediaByUri(String primaryUri) async {
    try {
      await ref
          .read(engineServiceProvider.notifier)
          .removeImportedMediaByUri(primaryUri: primaryUri);
      await ref
          .read(timelinePanelControllerProvider.notifier)
          .refreshActiveCompositionLayers();
      state = state.copyWith(lastErrorMessage: null);
    } catch (error) {
      state = state.copyWith(lastErrorMessage: 'Remove media failed: $error');
    }
  }

  bool canCreateMediaLayerFromImport() {
    final engine = ref.read(engineServiceProvider);
    if (!engine.initialized || !engine.projectReady) {
      return false;
    }
    final activeCompositionId = ref
        .read(viewportPanelControllerProvider)
        .activeCompositionId;
    return activeCompositionId > 0;
  }

  void clearLastError() {
    if (state.lastErrorMessage == null) {
      return;
    }
    state = state.copyWith(lastErrorMessage: null);
  }

  Future<void> _importStillAsPaintLayerPath(String path) async {
    final compositionId = ref
        .read(viewportPanelControllerProvider)
        .activeCompositionId;
    if (compositionId <= 0) {
      throw StateError('No active composition. Open a composition first.');
    }
    final timeline = ref.read(timelinePanelControllerProvider);
    await ref
        .read(engineServiceProvider.notifier)
        .importStillAsPaintLayer(
          path: path,
          compositionId: compositionId,
          startFrame: timeline.activeFrame,
          labelSlot: 5,
        );
    await ref
        .read(timelinePanelControllerProvider.notifier)
        .refreshActiveCompositionLayers();
    ref.invalidate(projectFrameLibraryProvider);
  }

  Future<void> _importSequenceFolderAsPaintLayerPath(String path) async {
    final compositionId = ref
        .read(viewportPanelControllerProvider)
        .activeCompositionId;
    if (compositionId <= 0) {
      throw StateError('No active composition. Open a composition first.');
    }
    final timeline = ref.read(timelinePanelControllerProvider);
    await ref
        .read(engineServiceProvider.notifier)
        .importSequenceFolderAsPaintLayer(
          folderPath: path,
          compositionId: compositionId,
          startFrame: timeline.activeFrame,
          labelSlot: 6,
        );
    await ref
        .read(timelinePanelControllerProvider.notifier)
        .refreshActiveCompositionLayers();
    ref.invalidate(projectFrameLibraryProvider);
  }

  static bool _isSupportedPath(String path) {
    final extension = p.extension(path).replaceFirst('.', '').toLowerCase();
    if (extension.isEmpty) {
      return false;
    }
    return supportedFileExtensions.contains(extension);
  }

  static int _defaultLabelSlotFor(EngineMediaSourceType sourceType) {
    return switch (sourceType) {
      EngineMediaSourceType.staticImage => 5,
      EngineMediaSourceType.imageSequence => 6,
      EngineMediaSourceType.video => 7,
      EngineMediaSourceType.audio => 7,
    };
  }
}
