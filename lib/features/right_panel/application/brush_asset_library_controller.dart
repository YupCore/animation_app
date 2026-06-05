import 'dart:io';
import 'dart:typed_data';

import 'package:animation_app/shared/engine/brush_settings_service.dart';
import 'package:animation_app/shared/platform/platform.dart';
import 'package:file_picker/file_picker.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:path/path.dart' as p;
import 'package:path_provider/path_provider.dart';

final brushAssetLibraryControllerProvider =
    Provider<BrushAssetLibraryController>(
      (ref) => BrushAssetLibraryController(ref),
    );

final brushAssetPreviewProvider =
    FutureProvider.family<BrushAssetPreview, BrushAssetPreviewRequest>((
      ref,
      request,
    ) {
      return ref
          .read(brushAssetLibraryControllerProvider)
          .previewAsset(request);
    });

class BrushAssetLibraryController {
  BrushAssetLibraryController(
    this._ref, {
    Future<String?> Function(List<String> extensions)? pickFilePath,
    Future<Directory> Function()? appDataRoot,
    NativeFileDialogClient nativeDialogs =
        const MethodChannelNativeFileDialogClient(),
  }) : _pickFilePath =
           pickFilePath ??
           ((extensions) => _defaultPickFilePath(extensions, nativeDialogs)),
       _appDataRoot = appDataRoot ?? _defaultAppDataRoot;

  final Ref? _ref;
  final Future<String?> Function(List<String> extensions) _pickFilePath;
  final Future<Directory> Function() _appDataRoot;

  static const supportedExtensions = <String>{
    'png',
    'jpg',
    'jpeg',
    'bmp',
    'tga',
    'gih',
    'gbr',
  };

  Future<BrushManagedAsset?> importWithPicker(BrushAssetKind kind) async {
    final path = await _pickFilePath(
      supportedExtensions.toList(growable: false),
    );
    if (path == null || path.trim().isEmpty) {
      return null;
    }
    return importFromPath(kind: kind, sourcePath: path);
  }

  Future<BrushManagedAsset> importFromPath({
    required BrushAssetKind kind,
    required String sourcePath,
  }) async {
    final source = File(sourcePath);
    final extension = p
        .extension(source.path)
        .replaceFirst('.', '')
        .toLowerCase();
    if (!supportedExtensions.contains(extension)) {
      throw ArgumentError.value(
        extension,
        'extension',
        'unsupported brush asset',
      );
    }
    if (!await source.exists()) {
      throw ArgumentError.value(
        sourcePath,
        'sourcePath',
        'file does not exist',
      );
    }

    final bytes = await source.readAsBytes();
    final hash = _shortContentHash(bytes);
    final base = _sanitizeBasename(p.basenameWithoutExtension(source.path));
    final targetDir = await _assetDirectory(kind);
    await targetDir.create(recursive: true);
    final target = File(p.join(targetDir.path, '$base-$hash.$extension'));
    await target.writeAsBytes(bytes, flush: true);
    return BrushManagedAsset.fromFile(target);
  }

  Future<List<BrushManagedAsset>> listManagedAssets(BrushAssetKind kind) async {
    final directory = await _assetDirectory(kind);
    if (!await directory.exists()) {
      return const [];
    }
    final assets = <BrushManagedAsset>[];
    await for (final entity in directory.list()) {
      if (entity is! File) {
        continue;
      }
      final extension = p
          .extension(entity.path)
          .replaceFirst('.', '')
          .toLowerCase();
      if (supportedExtensions.contains(extension)) {
        assets.add(BrushManagedAsset.fromFile(entity));
      }
    }
    assets.sort((left, right) => left.displayName.compareTo(right.displayName));
    return List.unmodifiable(assets);
  }

  Future<BrushAssetPreview> previewAsset(BrushAssetPreviewRequest request) {
    final ref = _ref;
    if (ref == null) {
      throw StateError('Brush asset preview requires a provider Ref.');
    }
    return ref.read(brushSettingsBridgeClientProvider).previewAsset(request);
  }

  String previewCacheKey(String uri) {
    final path = _filePathFromUri(uri);
    if (path == null) {
      return uri;
    }
    try {
      final stat = File(path).statSync();
      return '$uri:${stat.modified.microsecondsSinceEpoch}:${stat.size}';
    } catch (_) {
      return uri;
    }
  }

  Future<Directory> _assetDirectory(BrushAssetKind kind) async {
    final root = await _appDataRoot();
    return Directory(
      p.join(
        root.path,
        'AnimationAPP',
        'brushes',
        'assets',
        kind.directoryName,
      ),
    );
  }

  static Future<String?> _defaultPickFilePath(
    List<String> extensions,
    NativeFileDialogClient nativeDialogs,
  ) async {
    if (Platform.isWindows) {
      return nativeDialogs.pickOpenFile(
        title: 'Import Brush Asset',
        filterLabel: 'Brush Assets',
        allowedExtensions: extensions,
      );
    }
    final result = await FilePicker.pickFiles(
      type: FileType.custom,
      allowMultiple: false,
      allowedExtensions: extensions,
    );
    return result?.files.single.path;
  }

  static Future<Directory> _defaultAppDataRoot() async {
    if (Platform.isWindows) {
      final appData = Platform.environment['APPDATA'];
      if (appData != null && appData.trim().isNotEmpty) {
        return Directory(appData);
      }
    }
    return getApplicationSupportDirectory();
  }

  static String? _filePathFromUri(String uri) {
    if (uri.trim().isEmpty) {
      return null;
    }
    try {
      final parsed = Uri.parse(uri);
      if (parsed.scheme == 'file') {
        return parsed.toFilePath(windows: Platform.isWindows);
      }
    } catch (_) {
      return null;
    }
    return null;
  }

  static String _sanitizeBasename(String value) {
    final sanitized = value
        .replaceAll(RegExp(r'[^A-Za-z0-9._-]+'), '_')
        .replaceAll(RegExp(r'_+'), '_')
        .replaceAll(RegExp(r'^[_\.-]+|[_\.-]+$'), '');
    return sanitized.isEmpty ? 'asset' : sanitized;
  }

  static String _shortContentHash(Uint8List bytes) {
    var hash = BigInt.parse('cbf29ce484222325', radix: 16);
    final prime = BigInt.parse('100000001b3', radix: 16);
    final mask = (BigInt.one << 64) - BigInt.one;
    for (final byte in bytes) {
      hash = ((hash ^ BigInt.from(byte)) * prime) & mask;
    }
    return hash.toRadixString(16).padLeft(16, '0').substring(0, 10);
  }
}

class BrushManagedAsset {
  const BrushManagedAsset({
    required this.displayName,
    required this.uri,
    required this.path,
    required this.extension,
  });

  final String displayName;
  final String uri;
  final String path;
  final String extension;

  factory BrushManagedAsset.fromFile(File file) {
    return BrushManagedAsset(
      displayName: p.basenameWithoutExtension(file.path),
      uri: Uri.file(file.path).toString(),
      path: file.path,
      extension: p.extension(file.path).replaceFirst('.', '').toLowerCase(),
    );
  }
}

extension BrushAssetKindDirectory on BrushAssetKind {
  String get directoryName => switch (this) {
    BrushAssetKind.tip => 'tips',
    BrushAssetKind.mask => 'masks',
  };
}
