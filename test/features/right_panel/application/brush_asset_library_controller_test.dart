import 'dart:io';

import 'package:animation_app/features/right_panel/application/brush_asset_library_controller.dart';
import 'package:animation_app/shared/engine/brush_settings_service.dart';
import 'package:animation_app/shared/platform/platform.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:path/path.dart' as p;

import '../../../test_helpers/test_temp.dart';

void main() {
  test(
    'importFromPath copies supported tip assets into managed directory',
    () async {
      final temp = await createLocalTempDir('brush_asset_import_');
      final source = File(localTempPath(temp, 'Soft Tip.PNG'));
      await source.writeAsBytes([1, 2, 3, 4]);

      final controller = BrushAssetLibraryController(
        null,
        appDataRoot: () async => temp,
      );

      final imported = await controller.importFromPath(
        kind: BrushAssetKind.tip,
        sourcePath: source.path,
      );

      expect(imported.uri, startsWith('file:'));
      expect(imported.path, contains(p.join('brushes', 'assets', 'tips')));
      expect(p.basename(imported.path), startsWith('Soft_Tip-'));
      expect(p.extension(imported.path), '.png');
      expect(await File(imported.path).readAsBytes(), [1, 2, 3, 4]);
    },
  );

  test('importFromPath hashes duplicate basenames by content', () async {
    final temp = await createLocalTempDir('brush_asset_hash_');
    final a = File(localTempPath(temp, 'tip.png'))..writeAsBytesSync([1, 2, 3]);
    final b = File(localTempPath(temp, 'nested/tip.png'));
    await b.parent.create(recursive: true);
    await b.writeAsBytes([4, 5, 6]);

    final controller = BrushAssetLibraryController(
      null,
      appDataRoot: () async => temp,
    );

    final first = await controller.importFromPath(
      kind: BrushAssetKind.mask,
      sourcePath: a.path,
    );
    final second = await controller.importFromPath(
      kind: BrushAssetKind.mask,
      sourcePath: b.path,
    );

    expect(first.path, isNot(second.path));
    expect(first.path, contains(p.join('brushes', 'assets', 'masks')));
    expect(second.path, contains(p.join('brushes', 'assets', 'masks')));
  });

  test('importFromPath rejects unsupported extensions', () async {
    final temp = await createLocalTempDir('brush_asset_reject_');
    final source = File(localTempPath(temp, 'tip.txt'));
    await source.writeAsBytes([1]);

    final controller = BrushAssetLibraryController(
      null,
      appDataRoot: () async => temp,
    );

    expect(
      controller.importFromPath(
        kind: BrushAssetKind.tip,
        sourcePath: source.path,
      ),
      throwsArgumentError,
    );
  });

  test('listManagedAssets returns managed files only', () async {
    final temp = await createLocalTempDir('brush_asset_list_');
    final controller = BrushAssetLibraryController(
      null,
      appDataRoot: () async => temp,
    );
    await controller.importFromPath(
      kind: BrushAssetKind.tip,
      sourcePath: (File(
        localTempPath(temp, 'one.png'),
      )..writeAsBytesSync([1])).path,
    );
    await File(
      localTempPath(temp, 'AnimationAPP/brushes/assets/tips/skip.txt'),
    ).writeAsBytes([1]);

    final assets = await controller.listManagedAssets(BrushAssetKind.tip);

    expect(assets, hasLength(1));
    expect(assets.single.extension, 'png');
  });

  test(
    'importWithPicker routes supported extensions through native dialog client',
    () async {
      final nativeDialogs = _FakeNativeFileDialogClient();
      final controller = BrushAssetLibraryController(
        null,
        nativeDialogs: nativeDialogs,
      );

      final result = await controller.importWithPicker(BrushAssetKind.tip);

      expect(result, isNull);
      expect(nativeDialogs.lastTitle, 'Import Brush Asset');
      expect(nativeDialogs.lastFilterLabel, 'Brush Assets');
      expect(
        nativeDialogs.lastExtensions,
        BrushAssetLibraryController.supportedExtensions.toList(growable: false),
      );
    },
    skip: !Platform.isWindows,
  );
}

class _FakeNativeFileDialogClient implements NativeFileDialogClient {
  String? lastTitle;
  String? lastFilterLabel;
  List<String>? lastExtensions;

  @override
  Future<String?> pickDirectory({
    String? title,
    String? initialDirectory,
  }) async {
    return null;
  }

  @override
  Future<String?> pickOpenFile({
    String? title,
    String? initialDirectory,
    required String filterLabel,
    required List<String> allowedExtensions,
  }) async {
    lastTitle = title;
    lastFilterLabel = filterLabel;
    lastExtensions = List<String>.from(allowedExtensions);
    return null;
  }

  @override
  Future<List<String>> pickOpenFiles({
    String? title,
    String? initialDirectory,
    required String filterLabel,
    required List<String> allowedExtensions,
  }) async {
    return const <String>[];
  }

  @override
  Future<String?> pickSaveFile({
    String? title,
    String? initialDirectory,
    String? suggestedName,
    required String filterLabel,
    required List<String> allowedExtensions,
    required String defaultExtension,
  }) async {
    return null;
  }
}
