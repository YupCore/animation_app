import 'dart:io';

import 'package:animation_app/features/right_panel/application/brush_asset_library_controller.dart';
import 'package:animation_app/shared/engine/brush_settings_service.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:path/path.dart' as p;

void main() {
  test(
    'importFromPath copies supported tip assets into managed directory',
    () async {
      final temp = await Directory.systemTemp.createTemp('brush_asset_import_');
      addTearDown(() => temp.delete(recursive: true));
      final source = File(p.join(temp.path, 'Soft Tip.PNG'));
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
    final temp = await Directory.systemTemp.createTemp('brush_asset_hash_');
    addTearDown(() => temp.delete(recursive: true));
    final a = File(p.join(temp.path, 'tip.png'))..writeAsBytesSync([1, 2, 3]);
    final b = File(p.join(temp.path, 'nested', 'tip.png'));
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
    final temp = await Directory.systemTemp.createTemp('brush_asset_reject_');
    addTearDown(() => temp.delete(recursive: true));
    final source = File(p.join(temp.path, 'tip.txt'));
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
    final temp = await Directory.systemTemp.createTemp('brush_asset_list_');
    addTearDown(() => temp.delete(recursive: true));
    final controller = BrushAssetLibraryController(
      null,
      appDataRoot: () async => temp,
    );
    await controller.importFromPath(
      kind: BrushAssetKind.tip,
      sourcePath: (File(
        p.join(temp.path, 'one.png'),
      )..writeAsBytesSync([1])).path,
    );
    await File(
      p.join(
        temp.path,
        'AnimationAPP',
        'brushes',
        'assets',
        'tips',
        'skip.txt',
      ),
    ).writeAsBytes([1]);

    final assets = await controller.listManagedAssets(BrushAssetKind.tip);

    expect(assets, hasLength(1));
    expect(assets.single.extension, 'png');
  });
}
