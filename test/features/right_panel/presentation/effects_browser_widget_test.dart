import 'package:animation_app/features/right_panel/presentation/effects_browser.dart';
import 'package:animation_app/shared/engine/engine_effect_package.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

void main() {
  Future<void> pumpBrowser(
    WidgetTester tester, {
    required List<EngineEffectPackageInfo> packages,
    List<String> recentPackageIds = const [],
    Map<String, int> appliedEffectCounts = const {},
    ValueChanged<EngineEffectPackageInfo>? onAdd,
    VoidCallback? onClose,
  }) async {
    await tester.pumpWidget(
      ShadcnApp(
        home: Scaffold(
          child: Center(
            child: SizedBox(
              width: 780,
              height: 680,
              child: EffectsBrowser(
                packages: packages,
                enabled: true,
                recentPackageIds: recentPackageIds,
                appliedEffectCounts: appliedEffectCounts,
                onAdd: onAdd ?? (_) {},
                onClose: onClose ?? () {},
              ),
            ),
          ),
        ),
      ),
    );
    await tester.pumpAndSettle();
  }

  testWidgets('search and category rail narrow visible effects', (
    tester,
  ) async {
    await pumpBrowser(tester, packages: _packages);

    expect(find.text('Fast Blur'), findsOneWidget);
    expect(find.text('Invert'), findsOneWidget);
    expect(find.text('Wave Warp'), findsOneWidget);

    await tester.tap(
      find.byKey(const ValueKey('effects-browser-category-color')),
    );
    await tester.pumpAndSettle();
    expect(find.text('Invert'), findsOneWidget);
    expect(find.text('Fast Blur'), findsNothing);

    await tester.enterText(
      find.byKey(const ValueKey('effects-browser-search')),
      'channel',
    );
    await tester.pumpAndSettle();
    expect(find.text('Invert'), findsNothing);
    expect(find.text('Channel Mixer'), findsOneWidget);
  });

  testWidgets('recent rail and row actions use callbacks', (tester) async {
    EngineEffectPackageInfo? added;
    var closeCount = 0;
    await pumpBrowser(
      tester,
      packages: _packages,
      recentPackageIds: const ['app.effects.invert'],
      appliedEffectCounts: const {'app.effects.invert': 2},
      onAdd: (package) => added = package,
      onClose: () => closeCount += 1,
    );

    await tester.tap(
      find.byKey(const ValueKey('effects-browser-category-recent')),
    );
    await tester.pumpAndSettle();
    expect(find.text('Invert'), findsOneWidget);
    expect(find.text('Fast Blur'), findsNothing);
    expect(find.text('2'), findsOneWidget);

    await tester.tap(
      find.byKey(const ValueKey('effects-browser-add-app.effects.invert')),
    );
    await tester.pumpAndSettle();
    expect(added?.id, 'app.effects.invert');

    await tester.tap(find.byKey(const ValueKey('effects-browser-close')));
    await tester.pumpAndSettle();
    expect(closeCount, 1);
  });
}

const _packages = <EngineEffectPackageInfo>[
  EngineEffectPackageInfo(
    id: 'app.effects.fast_blur',
    version: '1.0.0',
    name: 'Fast Blur',
    description: 'Soft blur effect.',
    category: 'blur',
    tags: ['softness'],
    thumbnailRef: null,
    boundsExpansionPx: 12,
    timeDependent: false,
    parameterGroups: [],
    parameterGroupCount: 0,
    programCount: 1,
    operationCount: 1,
  ),
  EngineEffectPackageInfo(
    id: 'app.effects.invert',
    version: '1.0.0',
    name: 'Invert',
    description: 'Invert image colors.',
    category: 'color',
    tags: ['negative'],
    thumbnailRef: null,
    boundsExpansionPx: 0,
    timeDependent: false,
    parameterGroups: [],
    parameterGroupCount: 0,
    programCount: 1,
    operationCount: 1,
  ),
  EngineEffectPackageInfo(
    id: 'app.effects.channel_mixer',
    version: '1.0.0',
    name: 'Channel Mixer',
    description: 'Mix color channels.',
    category: 'color',
    tags: ['channel'],
    thumbnailRef: null,
    boundsExpansionPx: 0,
    timeDependent: false,
    parameterGroups: [],
    parameterGroupCount: 0,
    programCount: 1,
    operationCount: 1,
  ),
  EngineEffectPackageInfo(
    id: 'app.effects.wave_warp',
    version: '1.0.0',
    name: 'Wave Warp',
    description: 'Animated distortion.',
    category: 'distort',
    tags: ['motion'],
    thumbnailRef: null,
    boundsExpansionPx: 0,
    timeDependent: true,
    parameterGroups: [],
    parameterGroupCount: 0,
    programCount: 1,
    operationCount: 1,
  ),
];
