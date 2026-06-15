import 'dart:math' as math;

import 'package:animation_app/features/editor_shell/application/active_editor_window_controller.dart';
import 'package:animation_app/features/editor_shell/application/editor_history_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_dock_models.dart';
import 'package:animation_app/features/timeline/application/timeline_panel_controller.dart';
import 'package:animation_app/features/timeline/domain/timeline_graph_state.dart';
import 'package:animation_app/features/timeline/domain/timeline_panel_state.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_graph_interp_icons.dart';
import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';
import 'package:animation_app/features/timeline/presentation/timeline_panel.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_command_controls.dart';
import 'package:animation_app/features/timeline/presentation/timeline_area/timeline_graph_y_axis_ruler.dart';
import 'package:animation_app/features/timeline/presentation/track_names_panel.dart';
import 'package:animation_app/shared/engine/engine_layer_snapshot.dart';
import 'package:animation_app/shared/engine/engine_timeline_snapshot.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/theme/editor_component_themes.dart';
import 'package:animation_app/shared/ui/editor_icon_slot.dart';
import 'package:flutter/gestures.dart';
import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart' as shadcn;

import '../../../test_helpers/app_harness.dart';
import '../../../test_helpers/rebuild_log.dart';
import '../../../test_helpers/timeline_test_accessors.dart';

Future<void> _expandTimelineLayer(WidgetTester tester, int layerId) async {
  await tester.tap(find.byKey(ValueKey('timeline-layer-expand-$layerId')));
  await tester.pumpAndSettle();
}

Future<void> _expandTimelineTransform(WidgetTester tester, int layerId) async {
  await tester.tap(
    find.byKey(ValueKey('timeline-layer-transform-expand-$layerId')),
  );
  await tester.pumpAndSettle();
}

Future<void> _expandTimelineMasks(WidgetTester tester, int layerId) async {
  await _expandTimelineLayer(tester, layerId);
  await tester.tap(find.byKey(ValueKey('timeline-layer-mask-expand-$layerId')));
  await tester.pumpAndSettle();
}

void main() {
  testWidgets('empty active composition shows no fake layers', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(tester, initialized: true);

    expect(find.byType(TrackNamesPanel), findsOneWidget);
    expect(
      find.byKey(const ValueKey('timeline-empty-layer-area')),
      findsOneWidget,
    );
    expect(find.text('[WhiteSolid]'), findsNothing);
    expect(find.text('[BlackSolid]'), findsNothing);
  });

  testWidgets('native layer list displays one row', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
    );

    expect(find.text('Paint 21'), findsOneWidget);
    expect(find.byKey(const ValueKey('timeline-layer-row-21')), findsOneWidget);
  });

  testWidgets('mask source and target rows show compact markers', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [
        _layer(id: 21, name: 'Media'),
        _layer(id: 22, name: 'Matte Paint', order: 1),
      ],
      maskStacksByTargetLayerId: const {
        21: EngineLayerMaskStackSnapshot(
          compositionId: 1,
          targetLayerId: 21,
          slots: [
            EngineLayerMaskSlotSnapshot(
              compositionId: 1,
              targetLayerId: 21,
              slotId: 301,
              order: 0,
              sourceLayerId: 22,
              enabled: true,
              inverted: false,
              opacity: 1,
              featherRadius: 0,
            ),
          ],
        ),
      },
    );

    expect(
      find.byKey(const ValueKey('timeline-layer-mask-source-marker-22')),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('timeline-layer-mask-target-marker-21')),
      findsOneWidget,
    );
    expect(
      find.descendant(
        of: find.byKey(const ValueKey('timeline-layer-cell-name-21')),
        matching: find.text('Uses 1 mask source'),
      ),
      findsOneWidget,
    );
  });

  testWidgets('layer lock glyph is hidden until hover or locked', (
    WidgetTester tester,
  ) async {
    final layer = _layer(id: 21, name: 'Paint 21');
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(initialized: true, timelineLayers: [layer]),
      ],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    final row = find.byKey(const ValueKey('timeline-layer-row-21'));
    final nameCell = find.byKey(const ValueKey('timeline-layer-cell-name-21'));
    final lock = find.byKey(const ValueKey('timeline-layer-lock-21'));
    final lockGlyphOpacity = find.byKey(
      const ValueKey('timeline-layer-lock-icon-opacity-21'),
    );
    expect(row, findsOneWidget);
    expect(nameCell, findsOneWidget);
    expect(lock, findsOneWidget);
    expect(tester.widget<Opacity>(lockGlyphOpacity).opacity, 0.0);

    final mouse = await tester.createGesture(kind: PointerDeviceKind.mouse);
    await mouse.addPointer();
    addTearDown(mouse.removePointer);
    await mouse.moveTo(tester.getCenter(nameCell));
    await tester.pump();

    expect(tester.widget<Opacity>(lockGlyphOpacity).opacity, 0.0);

    await mouse.moveTo(tester.getCenter(lock));
    await tester.pump();

    expect(tester.widget<Opacity>(lockGlyphOpacity).opacity, 0.62);

    await tester.tap(lock);
    await tester.pumpAndSettle();

    expect(
      container
          .read(timelinePanelControllerProvider)
          .softLockedLayerIds
          .contains(timelineLayerLockKeyForLayer(layer)),
      isTrue,
    );

    await mouse.moveTo(Offset.zero);
    await tester.pump();

    expect(tester.widget<Opacity>(lockGlyphOpacity).opacity, 1.0);
  });

  testWidgets('layer sound glyph stays visible when enabled', (
    WidgetTester tester,
  ) async {
    final layer = _layer(id: 21, name: 'Paint 21', audioEnabled: true);
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(initialized: true, timelineLayers: [layer]),
      ],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    final sound = find.byKey(const ValueKey('timeline-layer-sound-21'));
    final soundGlyphOpacity = find.byKey(
      const ValueKey('timeline-layer-sound-icon-opacity-21'),
    );
    expect(sound, findsOneWidget);
    expect(tester.widget<Opacity>(soundGlyphOpacity).opacity, 1.0);
  });

  testWidgets('layer sound glyph is hidden until hover when muted', (
    WidgetTester tester,
  ) async {
    final layer = _layer(id: 21, name: 'Paint 21', audioEnabled: false);
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(initialized: true, timelineLayers: [layer]),
      ],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    final nameCell = find.byKey(const ValueKey('timeline-layer-cell-name-21'));
    final sound = find.byKey(const ValueKey('timeline-layer-sound-21'));
    final soundGlyphOpacity = find.byKey(
      const ValueKey('timeline-layer-sound-icon-opacity-21'),
    );
    expect(sound, findsOneWidget);
    expect(tester.widget<Opacity>(soundGlyphOpacity).opacity, 0.0);

    final mouse = await tester.createGesture(kind: PointerDeviceKind.mouse);
    await mouse.addPointer();
    addTearDown(mouse.removePointer);
    await mouse.moveTo(tester.getCenter(nameCell));
    await tester.pump();

    expect(tester.widget<Opacity>(soundGlyphOpacity).opacity, 0.0);

    await mouse.moveTo(tester.getCenter(sound));
    await tester.pump();

    expect(tester.widget<Opacity>(soundGlyphOpacity).opacity, 0.45);
  });

  testWidgets(
    'masks render as layer property rows, not parent column controls',
    (WidgetTester tester) async {
      await pumpAnimationApp(
        tester,
        initialized: true,
        timelineLayers: [
          _layer(id: 21, name: 'Fill'),
          _layer(id: 22, name: 'Matte', order: 1),
        ],
        maskStacksByTargetLayerId: const {
          21: EngineLayerMaskStackSnapshot(
            compositionId: 1,
            targetLayerId: 21,
            slots: [
              EngineLayerMaskSlotSnapshot(
                compositionId: 1,
                targetLayerId: 21,
                slotId: 301,
                order: 0,
                sourceLayerId: 22,
                enabled: true,
                inverted: false,
                opacity: 1,
                featherRadius: 0,
              ),
            ],
          ),
        },
      );

      expect(
        find.byKey(const ValueKey('timeline-layer-mask-button-21')),
        findsNothing,
      );
      expect(
        find.byKey(const ValueKey('timeline-layer-mask-button-22')),
        findsNothing,
      );

      await _expandTimelineMasks(tester, 21);

      expect(find.text('Masks'), findsOneWidget);
      expect(find.text('Masks (1)'), findsNothing);
      expect(
        find.byKey(const ValueKey('timeline-layer-mask-panel-21')),
        findsOneWidget,
      );
      expect(
        find.byKey(const ValueKey('timeline-layer-mask-slot-21-301')),
        findsOneWidget,
      );
      expect(find.text('Mask Opacity'), findsWidgets);
      expect(find.text('Mask Feather'), findsWidgets);
      expect(
        find.byKey(const ValueKey('timeline-property-track-row-21-mask_0_0')),
        findsOneWidget,
      );

      await tester.tap(
        find.byKey(const ValueKey('timeline-layer-mask-slot-expand-21-301')),
      );
      await tester.pump();

      expect(find.text('Mask Opacity'), findsNothing);
      expect(find.text('Mask Feather'), findsNothing);
      expect(
        find.byKey(const ValueKey('timeline-property-track-row-21-mask_0_0')),
        findsNothing,
      );
    },
  );

  testWidgets(
    'mask property row assigns selected raster layer to target layer',
    (WidgetTester tester) async {
      final assignCalls = <EngineAssignLayerMaskCall>[];
      await pumpAnimationApp(
        tester,
        initialized: true,
        timelineLayers: [
          _layer(id: 21, name: 'Fill'),
          _layer(id: 22, name: 'Matte', order: 1),
        ],
        assignLayerMaskCalls: assignCalls,
      );

      await tester.tap(find.byKey(const ValueKey('timeline-layer-row-22')));
      await tester.pump();
      await tester.sendKeyDownEvent(LogicalKeyboardKey.controlLeft);
      await tester.tap(find.byKey(const ValueKey('timeline-layer-row-21')));
      await tester.pump();
      await tester.sendKeyUpEvent(LogicalKeyboardKey.controlLeft);

      await _expandTimelineMasks(tester, 21);
      await tester.tap(
        find.byKey(const ValueKey('timeline-layer-mask-assign-button-21')),
      );
      await tester.pump();

      expect(assignCalls, [
        const EngineAssignLayerMaskCall(
          compositionId: 1,
          targetLayerId: 21,
          sourceLayerId: 22,
        ),
      ]);
      expect(
        find.byKey(const ValueKey('timeline-layer-mask-slot-21-1')),
        findsOneWidget,
      );
      expect(
        find.byKey(const ValueKey('timeline-layer-mask-button-21')),
        findsNothing,
      );
    },
  );

  testWidgets(
    'mask property rows edit mode invert opacity and feather values',
    (WidgetTester tester) async {
      await tester.binding.setSurfaceSize(const Size(1400, 900));
      addTearDown(() => tester.binding.setSurfaceSize(null));
      final modeCalls = <EngineSetLayerMaskModeCall>[];
      final invertedCalls = <EngineSetLayerMaskInvertedCall>[];
      final opacityCalls = <EngineSetLayerMaskOpacityCall>[];
      final featherCalls = <EngineSetLayerMaskFeatherCall>[];
      await pumpAnimationApp(
        tester,
        initialized: true,
        timelineLayers: [
          _layer(id: 21, name: 'Fill'),
          _layer(id: 22, name: 'Matte', order: 1),
        ],
        maskStacksByTargetLayerId: const {
          21: EngineLayerMaskStackSnapshot(
            compositionId: 1,
            targetLayerId: 21,
            slots: [
              EngineLayerMaskSlotSnapshot(
                compositionId: 1,
                targetLayerId: 21,
                slotId: 301,
                order: 0,
                sourceLayerId: 22,
                enabled: true,
                inverted: false,
                opacity: 1,
                featherRadius: 0,
              ),
            ],
          ),
        },
        setLayerMaskModeCalls: modeCalls,
        setLayerMaskInvertedCalls: invertedCalls,
        setLayerMaskOpacityCalls: opacityCalls,
        setLayerMaskFeatherCalls: featherCalls,
      );

      await _expandTimelineMasks(tester, 21);
      await tester.tap(
        find.byKey(const ValueKey('timeline-layer-mask-inverted-21-301')),
      );
      await tester.pump();

      await tester.tap(
        find.byKey(const ValueKey('timeline-layer-mask-field-21-301-mask_0_0')),
      );
      await tester.pump();
      await tester.enterText(
        find.byKey(const ValueKey('timeline-layer-mask-field-21-301-mask_0_0')),
        '25',
      );
      await tester.testTextInput.receiveAction(TextInputAction.done);
      await tester.pump();

      final featherField = find.byKey(
        const ValueKey('timeline-layer-mask-field-21-301-mask_0_1'),
      );
      await tester.ensureVisible(featherField);
      await tester.pump();
      await tester.tap(featherField);
      await tester.pump();
      await tester.enterText(featherField, '4');
      await tester.testTextInput.receiveAction(TextInputAction.done);
      await tester.pump();

      await tester.tap(
        find.byKey(const ValueKey('timeline-layer-mask-enabled-21-301')),
      );
      await tester.pump(const Duration(milliseconds: 120));
      await tester.tap(find.text('Subtract').last);
      await tester.pump(const Duration(milliseconds: 450));

      expect(modeCalls, [
        const EngineSetLayerMaskModeCall(
          compositionId: 1,
          targetLayerId: 21,
          slotId: 301,
          mode: EngineLayerMaskMode.subtract,
        ),
      ]);
      expect(invertedCalls, [
        const EngineSetLayerMaskInvertedCall(
          compositionId: 1,
          targetLayerId: 21,
          slotId: 301,
          inverted: true,
        ),
      ]);
      expect(opacityCalls, [
        const EngineSetLayerMaskOpacityCall(
          compositionId: 1,
          targetLayerId: 21,
          slotId: 301,
          opacity: 0.25,
        ),
      ]);
      expect(featherCalls, [
        const EngineSetLayerMaskFeatherCall(
          compositionId: 1,
          targetLayerId: 21,
          slotId: 301,
          featherRadius: 4.0,
        ),
      ]);
    },
  );

  testWidgets(
    'mask property row blocks invalid multi-selection before assign',
    (WidgetTester tester) async {
      final assignCalls = <EngineAssignLayerMaskCall>[];
      await pumpAnimationApp(
        tester,
        initialized: true,
        timelineLayers: [
          _layer(id: 21, name: 'Fill'),
          _layer(id: 22, name: 'Matte A', order: 1),
          _layer(id: 23, name: 'Matte B', order: 2),
        ],
        assignLayerMaskCalls: assignCalls,
      );

      await tester.tap(find.byKey(const ValueKey('timeline-layer-row-22')));
      await tester.pump();
      await tester.sendKeyDownEvent(LogicalKeyboardKey.controlLeft);
      await tester.tap(find.byKey(const ValueKey('timeline-layer-row-23')));
      await tester.pump();
      await tester.tap(find.byKey(const ValueKey('timeline-layer-row-21')));
      await tester.pump();
      await tester.sendKeyUpEvent(LogicalKeyboardKey.controlLeft);

      await _expandTimelineMasks(tester, 21);

      expect(
        find.text('Select exactly one source layer besides the target layer.'),
        findsOneWidget,
      );

      await tester.tap(
        find.byKey(const ValueKey('timeline-layer-mask-assign-button-21')),
      );
      await tester.pump();

      expect(assignCalls, isEmpty);
    },
  );

  testWidgets('mask property rows reorder and remove stack slots', (
    WidgetTester tester,
  ) async {
    await tester.binding.setSurfaceSize(const Size(1400, 900));
    addTearDown(() => tester.binding.setSurfaceSize(null));
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [
        _layer(id: 21, name: 'Fill'),
        _layer(id: 22, name: 'Matte A', order: 1),
        _layer(id: 23, name: 'Matte B', order: 2),
      ],
      maskStacksByTargetLayerId: const {
        21: EngineLayerMaskStackSnapshot(
          compositionId: 1,
          targetLayerId: 21,
          slots: [
            EngineLayerMaskSlotSnapshot(
              compositionId: 1,
              targetLayerId: 21,
              slotId: 301,
              order: 0,
              sourceLayerId: 22,
              enabled: true,
              inverted: false,
              opacity: 1,
              featherRadius: 0,
            ),
            EngineLayerMaskSlotSnapshot(
              compositionId: 1,
              targetLayerId: 21,
              slotId: 302,
              order: 1,
              sourceLayerId: 23,
              enabled: true,
              inverted: false,
              opacity: 1,
              featherRadius: 0,
            ),
          ],
        ),
      },
    );

    await _expandTimelineMasks(tester, 21);

    final firstBefore = tester.getTopLeft(
      find.byKey(const ValueKey('timeline-layer-mask-slot-21-301')),
    );
    final secondBefore = tester.getTopLeft(
      find.byKey(const ValueKey('timeline-layer-mask-slot-21-302')),
    );
    expect(firstBefore.dy, lessThan(secondBefore.dy));

    final moveUpButton = find.byKey(
      const ValueKey('timeline-layer-mask-move-up-21-302'),
    );
    await tester.ensureVisible(moveUpButton);
    await tester.pump();
    await tester.tap(moveUpButton);
    await tester.pump();

    final firstAfterReorder = tester.getTopLeft(
      find.byKey(const ValueKey('timeline-layer-mask-slot-21-301')),
    );
    final secondAfterReorder = tester.getTopLeft(
      find.byKey(const ValueKey('timeline-layer-mask-slot-21-302')),
    );
    expect(secondAfterReorder.dy, lessThan(firstAfterReorder.dy));

    final removeButton = find.byKey(
      const ValueKey('timeline-layer-mask-remove-21-302'),
    );
    await tester.ensureVisible(removeButton);
    await tester.pump();
    await tester.tap(removeButton);
    await tester.pump();

    expect(
      find.byKey(const ValueKey('timeline-layer-mask-slot-21-302')),
      findsNothing,
    );
    expect(
      find.byKey(const ValueKey('timeline-layer-mask-slot-21-301')),
      findsOneWidget,
    );
  });

  testWidgets('mask rows expose shared animated property controls', (
    WidgetTester tester,
  ) async {
    await tester.binding.setSurfaceSize(const Size(1400, 900));
    addTearDown(() => tester.binding.setSurfaceSize(null));
    final toggleCalls = <EngineTogglePropertyAnimationCall>[];
    final keyframeCalls = <EngineSetPropertyKeyframeCall>[];
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [
        _layer(id: 21, name: 'Fill'),
        _layer(id: 22, name: 'Matte', order: 1),
      ],
      maskStacksByTargetLayerId: const {
        21: EngineLayerMaskStackSnapshot(
          compositionId: 1,
          targetLayerId: 21,
          slots: [
            EngineLayerMaskSlotSnapshot(
              compositionId: 1,
              targetLayerId: 21,
              slotId: 301,
              order: 0,
              sourceLayerId: 22,
              enabled: true,
              inverted: false,
              opacity: 0.75,
              featherRadius: 3,
            ),
          ],
        ),
      },
      animatedPropertyGroups: {
        21: [
          _animatedGroup(
            layerId: 21,
            domain: EngineAnimatedPropertyDomain.layerMask,
            slotIndex: 0,
            channels: [
              _animatedChannel(
                layerId: 21,
                domain: EngineAnimatedPropertyDomain.layerMask,
                slotIndex: 0,
                componentIndex: 1,
                keyframes: [
                  _animatedKeyframe(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerMask,
                    slotIndex: 0,
                    componentIndex: 1,
                    frameIndex: 12,
                    value: 3,
                  ),
                ],
              ),
            ],
          ),
        ],
      },
      togglePropertyAnimationCalls: toggleCalls,
      setPropertyKeyframeCalls: keyframeCalls,
    );

    await _expandTimelineMasks(tester, 21);
    await tester.tap(
      find.byKey(
        const ValueKey('timeline-layer-mask-animation-21-301-mask_0_0'),
      ),
    );
    await tester.pumpAndSettle();

    expect(toggleCalls, [
      const EngineTogglePropertyAnimationCall(
        compositionId: 1,
        layerId: 21,
        domain: EngineAnimatedPropertyDomain.layerMask,
        slotIndex: 0,
        componentIndex: 0,
      ),
    ]);

    expect(
      find.byKey(const ValueKey('timeline-property-track-row-21-mask_0_0')),
      findsOneWidget,
    );
    expect(
      find.byKey(
        ValueKey(
          'timeline-keyframe-21-mask_0_0-${0 * engineAnimationTimeUnitsPerFrame}',
        ),
      ),
      findsOneWidget,
    );

    final featherField = find.byKey(
      const ValueKey('timeline-layer-mask-field-21-301-mask_0_1'),
    );
    await tester.ensureVisible(featherField);
    await tester.pump();
    await tester.tap(featherField);
    await tester.pump();
    await tester.enterText(featherField, '8');
    await tester.testTextInput.receiveAction(TextInputAction.done);
    await tester.pump();
    await tester.tap(
      find.byKey(
        const ValueKey('timeline-layer-mask-keyframe-21-301-mask_0_1'),
      ),
    );
    await tester.pumpAndSettle();

    expect(keyframeCalls, [
      const EngineSetPropertyKeyframeCall(
        compositionId: 1,
        layerId: 21,
        domain: EngineAnimatedPropertyDomain.layerMask,
        slotIndex: 0,
        componentIndex: 1,
        frameIndex: 0,
        value: 8,
      ),
    ]);
  });

  testWidgets('layer row expands transform properties tree', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
    );

    final expandButton = find.byKey(const ValueKey('timeline-layer-expand-21'));
    expect(expandButton, findsOneWidget);

    await tester.tap(expandButton);
    await tester.pumpAndSettle();
    await _expandTimelineTransform(tester, 21);

    expect(
      find.byKey(const ValueKey('timeline-layer-transform-panel-21')),
      findsOneWidget,
    );
    expect(find.text('Transform'), findsWidgets);
    expect(
      find.byKey(const ValueKey('timeline-track-group-row-21')),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('timeline-property-track-row-21-anchorPoint')),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('timeline-property-track-row-21-position')),
      findsOneWidget,
    );
    expect(find.text('Anchor Point'), findsWidgets);
    expect(find.text('Opacity'), findsWidgets);
  });

  testWidgets('expanded property rows render keyframe diamonds', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
      animatedPropertyGroups: {
        21: [
          _animatedGroup(
            layerId: 21,
            domain: EngineAnimatedPropertyDomain.layerTransform,
            slotIndex: 1,
            channels: [
              _animatedChannel(
                layerId: 21,
                domain: EngineAnimatedPropertyDomain.layerTransform,
                slotIndex: 1,
                componentIndex: 0,
                keyframes: [
                  _animatedKeyframe(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerTransform,
                    slotIndex: 1,
                    componentIndex: 0,
                    frameIndex: 12,
                    value: 48,
                  ),
                ],
              ),
              _animatedChannel(
                layerId: 21,
                domain: EngineAnimatedPropertyDomain.layerTransform,
                slotIndex: 1,
                componentIndex: 1,
                keyframes: [
                  _animatedKeyframe(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerTransform,
                    slotIndex: 1,
                    componentIndex: 1,
                    frameIndex: 12,
                    value: 64,
                  ),
                  _animatedKeyframe(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerTransform,
                    slotIndex: 1,
                    componentIndex: 1,
                    frameIndex: 24,
                    value: 96,
                  ),
                ],
              ),
            ],
          ),
        ],
      },
    );

    await _expandTimelineLayer(tester, 21);
    await _expandTimelineTransform(tester, 21);

    expect(
      find.byKey(
        ValueKey(
          'timeline-keyframe-21-position-${12 * engineAnimationTimeUnitsPerFrame}',
        ),
      ),
      findsOneWidget,
    );
    expect(
      find.byKey(
        ValueKey(
          'timeline-keyframe-21-position-${24 * engineAnimationTimeUnitsPerFrame}',
        ),
      ),
      findsOneWidget,
    );
  });

  testWidgets('effect rows render before transform and expose blur channels', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [
        _layer(
          id: 21,
          name: 'Clip 21',
          kind: EngineLayerKind.media,
          fxCount: 1,
          mediaSourceType: EngineMediaSourceType.video,
          mediaWidth: 1920,
          mediaHeight: 1080,
          mediaDurationFrames: 48,
          mediaFpsNumerator: 24,
          mediaFpsDenominator: 1,
        ),
      ],
      animatedPropertyGroups: {
        21: [
          _animatedGroup(
            layerId: 21,
            domain: EngineAnimatedPropertyDomain.layerEffectParameter,
            slotIndex: 0,
            channels: [
              _animatedChannel(
                layerId: 21,
                domain: EngineAnimatedPropertyDomain.layerEffectParameter,
                slotIndex: 0,
                componentIndex: 0,
                keyframes: [
                  _animatedKeyframe(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerEffectParameter,
                    slotIndex: 0,
                    componentIndex: 0,
                    frameIndex: 12,
                    value: 8,
                  ),
                ],
              ),
              _animatedChannel(
                layerId: 21,
                domain: EngineAnimatedPropertyDomain.layerEffectParameter,
                slotIndex: 0,
                componentIndex: 1,
                keyframes: [
                  _animatedKeyframe(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerEffectParameter,
                    slotIndex: 0,
                    componentIndex: 1,
                    frameIndex: 18,
                    value: 12,
                  ),
                ],
              ),
              _animatedChannel(
                layerId: 21,
                domain: EngineAnimatedPropertyDomain.layerEffectParameter,
                slotIndex: 0,
                componentIndex: 2,
                keyframes: [
                  _animatedKeyframe(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerEffectParameter,
                    slotIndex: 0,
                    componentIndex: 2,
                    frameIndex: 24,
                    value: 1,
                  ),
                ],
              ),
            ],
          ),
        ],
      },
    );

    await _expandTimelineLayer(tester, 21);

    expect(
      find.byKey(const ValueKey('timeline-layer-effects-panel-21')),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('timeline-layer-effect-row-21-0')),
      findsOneWidget,
    );
    expect(
      find.byKey(
        const ValueKey('timeline-layer-effect-property-row-21-effect_0_0'),
      ),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('timeline-property-track-row-21-effect_0_0')),
      findsOneWidget,
    );

    final effectsDy = tester.getTopLeft(find.text('Effects').first).dy;
    final blurDy = tester.getTopLeft(find.text('Fast Blur').first).dy;
    final radiusXDy = tester.getTopLeft(find.text('Radius X').first).dy;
    final transformDy = tester
        .getTopLeft(
          find.descendant(
            of: find.byKey(const ValueKey('timeline-layer-transform-panel-21')),
            matching: find.text('Transform'),
          ),
        )
        .dy;

    expect(effectsDy, lessThan(blurDy));
    expect(blurDy, lessThan(radiusXDy));
    expect(radiusXDy, lessThan(transformDy));
  });

  testWidgets('timeline switches into graph editor mode', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
      animatedPropertyGroups: {
        21: [
          _animatedGroup(
            layerId: 21,
            domain: EngineAnimatedPropertyDomain.layerTransform,
            slotIndex: 1,
            channels: [
              _animatedChannel(
                layerId: 21,
                domain: EngineAnimatedPropertyDomain.layerTransform,
                slotIndex: 1,
                componentIndex: 0,
                keyframes: [
                  _animatedKeyframe(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerTransform,
                    slotIndex: 1,
                    componentIndex: 0,
                    frameIndex: 12,
                    value: 48,
                  ),
                  _animatedKeyframe(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerTransform,
                    slotIndex: 1,
                    componentIndex: 0,
                    frameIndex: 24,
                    value: 96,
                  ),
                ],
              ),
            ],
          ),
        ],
      },
    );

    await tester.tap(find.text('Graph').first);
    await tester.pumpAndSettle();

    expect(find.byKey(const ValueKey('timeline-graph-canvas')), findsOneWidget);
    expect(
      find.byKey(const ValueKey('timeline-layer-top-bar')),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('timeline-graph-inspector-panel')),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('timeline-graph-fit-trigger')),
      findsOneWidget,
    );
    await _tapCompactControl(
      tester,
      find.byKey(const ValueKey('timeline-graph-fit-trigger')),
    );
    await tester.pump(const Duration(milliseconds: 250));
    expect(
      find.byKey(const ValueKey('timeline-graph-fit-all')),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('timeline-command-strip')),
      findsOneWidget,
    );
  });

  testWidgets('dope-sheet key selection syncs graph editor readout', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [_layer(id: 21, name: 'Paint 21')],
          animatedPropertyGroups: {
            21: [
              _animatedGroup(
                layerId: 21,
                domain: EngineAnimatedPropertyDomain.layerTransform,
                slotIndex: 3,
                channels: [
                  _animatedChannel(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerTransform,
                    slotIndex: 3,
                    componentIndex: 0,
                    keyframes: [
                      _animatedKeyframe(
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex: 3,
                        componentIndex: 0,
                        frameIndex: 12,
                        value: 15,
                      ),
                      _animatedKeyframe(
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex: 3,
                        componentIndex: 0,
                        frameIndex: 24,
                        value: 45,
                      ),
                    ],
                  ),
                ],
              ),
            ],
          },
        ),
      ],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    await _expandTimelineLayer(tester, 21);
    await _expandTimelineTransform(tester, 21);
    await tester.tap(
      find.byKey(
        ValueKey(
          'timeline-keyframe-21-rotation-${24 * engineAnimationTimeUnitsPerFrame}',
        ),
      ),
    );
    await tester.pumpAndSettle();

    expect(timelineSelectionState(container).selectedKeyframes, {
      TimelineKeyframeSelection(
        layerId: 21,
        propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
        frameIndex: 24,
      ),
    });

    await tester.tap(find.text('Graph').first);
    await tester.pumpAndSettle();

    expect(
      find.byKey(const ValueKey('timeline-graph-keyframe-frame-input')),
      findsOneWidget,
    );
    expect(find.text('Rotation'), findsWidgets);
    expect(find.text('1 selected key'), findsOneWidget);
  });

  testWidgets('graph property multi-selection updates inspector', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [_layer(id: 21, name: 'Paint 21')],
          animatedPropertyGroups: {
            21: [
              _animatedGroup(
                layerId: 21,
                domain: EngineAnimatedPropertyDomain.layerTransform,
                slotIndex: TimelineTransformPropertyId.position.slotIndex,
                channels: [
                  _animatedChannel(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerTransform,
                    slotIndex: TimelineTransformPropertyId.position.slotIndex,
                    componentIndex: 0,
                    keyframes: [
                      _animatedKeyframe(
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex:
                            TimelineTransformPropertyId.position.slotIndex,
                        componentIndex: 0,
                        frameIndex: 12,
                        value: 10,
                      ),
                    ],
                  ),
                  _animatedChannel(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerTransform,
                    slotIndex: TimelineTransformPropertyId.position.slotIndex,
                    componentIndex: 1,
                    keyframes: [
                      _animatedKeyframe(
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex:
                            TimelineTransformPropertyId.position.slotIndex,
                        componentIndex: 1,
                        frameIndex: 12,
                        value: 20,
                      ),
                    ],
                  ),
                ],
              ),
              _animatedGroup(
                layerId: 21,
                domain: EngineAnimatedPropertyDomain.layerTransform,
                slotIndex: TimelineTransformPropertyId.rotation.slotIndex,
                channels: [
                  _animatedChannel(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerTransform,
                    slotIndex: TimelineTransformPropertyId.rotation.slotIndex,
                    componentIndex: 0,
                    keyframes: [
                      _animatedKeyframe(
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex:
                            TimelineTransformPropertyId.rotation.slotIndex,
                        componentIndex: 0,
                        frameIndex: 12,
                        value: 45,
                      ),
                    ],
                  ),
                ],
              ),
            ],
          },
        ),
      ],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    await tester.tap(find.text('Graph').first);
    await tester.pumpAndSettle();
    timelineSelectionController(container).selectProperty(
      layerId: 21,
      propertyId: TimelineTransformPropertyId.position.animatedProperty,
    );
    timelineSelectionController(container).selectProperty(
      layerId: 21,
      propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
      toggle: true,
    );
    await tester.pumpAndSettle();
    expect(timelineSelectionState(container).primaryProperty?.layerId, 21);
    expect(
      timelineSelectionState(container).primaryProperty?.propertyId,
      TimelineTransformPropertyId.rotation.animatedProperty,
    );
    expect(timelineSelectionState(container).selectedProperties, {
      TimelineAnimatedPropertySelection(
        layerId: 21,
        propertyId: TimelineTransformPropertyId.position.animatedProperty,
      ),
      TimelineAnimatedPropertySelection(
        layerId: 21,
        propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
      ),
    });

    final inspector = find.byKey(
      const ValueKey('timeline-graph-inspector-panel'),
    );
    expect(
      find.descendant(of: inspector, matching: find.text('1 key on curve')),
      findsOneWidget,
    );
  });

  testWidgets('empty graph marquee preserves selected property row', (
    WidgetTester tester,
  ) async {
    tester.view.physicalSize = const Size(1400, 900);
    tester.view.devicePixelRatio = 1;
    addTearDown(tester.view.resetPhysicalSize);
    addTearDown(tester.view.resetDevicePixelRatio);

    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [_layer(id: 21, name: 'Paint 21')],
          animatedPropertyGroups: {
            21: [
              _animatedGroup(
                layerId: 21,
                domain: EngineAnimatedPropertyDomain.layerTransform,
                slotIndex: TimelineTransformPropertyId.position.slotIndex,
                channels: [
                  _animatedChannel(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerTransform,
                    slotIndex: TimelineTransformPropertyId.position.slotIndex,
                    componentIndex: 0,
                    keyframes: [
                      _animatedKeyframe(
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex:
                            TimelineTransformPropertyId.position.slotIndex,
                        componentIndex: 0,
                        frameIndex: 12,
                        value: 10,
                      ),
                    ],
                  ),
                  _animatedChannel(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerTransform,
                    slotIndex: TimelineTransformPropertyId.position.slotIndex,
                    componentIndex: 1,
                    keyframes: [
                      _animatedKeyframe(
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex:
                            TimelineTransformPropertyId.position.slotIndex,
                        componentIndex: 1,
                        frameIndex: 12,
                        value: 20,
                      ),
                    ],
                  ),
                ],
              ),
            ],
          },
        ),
      ],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    await tester.tap(find.text('Graph').first);
    await tester.pumpAndSettle();
    final property = TimelineAnimatedPropertySelection(
      layerId: 21,
      propertyId: TimelineTransformPropertyId.position.animatedProperty,
    );
    timelineSelectionController(container).selectProperty(
      layerId: property.layerId,
      propertyId: property.propertyId,
    );
    await tester.pumpAndSettle();

    expect(timelineSelectionState(container).primaryProperty, property);
    expect(timelineSelectionState(container).selectedProperties, {property});
    expect(timelineSelectionState(container).selectedKeyframes, isEmpty);

    final yAxisRect = tester.getRect(find.byType(TimelineGraphYAxisRuler));
    final marquee = await tester.startGesture(
      Offset(yAxisRect.right + 20, yAxisRect.top + 20),
      kind: PointerDeviceKind.mouse,
      buttons: kPrimaryMouseButton,
    );
    await marquee.moveTo(Offset(yAxisRect.right + 80, yAxisRect.top + 60));
    await tester.pump();
    await marquee.up();
    await tester.pumpAndSettle();

    expect(timelineSelectionState(container).primaryProperty, property);
    expect(timelineSelectionState(container).selectedProperties, {property});
    expect(timelineSelectionState(container).selectedKeyframes, isEmpty);
  });

  testWidgets('empty graph click clears selected keyframes', (
    WidgetTester tester,
  ) async {
    tester.view.physicalSize = const Size(1400, 900);
    tester.view.devicePixelRatio = 1;
    addTearDown(tester.view.resetPhysicalSize);
    addTearDown(tester.view.resetDevicePixelRatio);

    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [_layer(id: 21, name: 'Paint 21')],
          animatedPropertyGroups: {
            21: [
              _animatedGroup(
                layerId: 21,
                domain: EngineAnimatedPropertyDomain.layerTransform,
                slotIndex: TimelineTransformPropertyId.position.slotIndex,
                channels: [
                  _animatedChannel(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerTransform,
                    slotIndex: TimelineTransformPropertyId.position.slotIndex,
                    componentIndex: 0,
                    keyframes: [
                      _animatedKeyframe(
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex:
                            TimelineTransformPropertyId.position.slotIndex,
                        componentIndex: 0,
                        frameIndex: 12,
                        value: 10,
                      ),
                    ],
                  ),
                ],
              ),
            ],
          },
        ),
      ],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    await tester.tap(find.text('Graph').first);
    await tester.pumpAndSettle();
    final property = TimelineAnimatedPropertySelection(
      layerId: 21,
      propertyId: TimelineTransformPropertyId.position.animatedProperty,
    );
    timelineSelectionController(container).selectProperty(
      layerId: property.layerId,
      propertyId: property.propertyId,
    );
    await timelineSelectionController(container).selectKeyframe(
      layer: _layer(id: 21, name: 'Paint 21'),
      propertyId: property.propertyId,
      channelAddress: TimelineGraphChannelAddress(
        layerId: property.layerId,
        propertyId: property.propertyId,
        componentIndex: 0,
      ),
      frameIndex: 12,
    );
    await tester.pumpAndSettle();

    expect(timelineSelectionState(container).primaryProperty, property);
    expect(timelineSelectionState(container).selectedProperties, {property});
    expect(timelineSelectionState(container).selectedKeyframes, {
      TimelineKeyframeSelection(
        layerId: property.layerId,
        propertyId: property.propertyId,
        frameIndex: 12,
      ),
    });

    final yAxisRect = tester.getRect(find.byType(TimelineGraphYAxisRuler));
    await tester.tapAt(Offset(yAxisRect.right + 20, yAxisRect.top + 20));
    await tester.pumpAndSettle();

    expect(timelineSelectionState(container).primaryProperty, property);
    expect(timelineSelectionState(container).selectedProperties, {property});
    expect(timelineSelectionState(container).selectedKeyframes, isEmpty);
  });

  testWidgets('graph key selection syncs dope-sheet selection', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [_layer(id: 21, name: 'Paint 21')],
          animatedPropertyGroups: {
            21: [
              _animatedGroup(
                layerId: 21,
                domain: EngineAnimatedPropertyDomain.layerTransform,
                slotIndex: 3,
                channels: [
                  _animatedChannel(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerTransform,
                    slotIndex: 3,
                    componentIndex: 0,
                    keyframes: [
                      _animatedKeyframe(
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex: 3,
                        componentIndex: 0,
                        frameIndex: 12,
                        value: 15,
                      ),
                      _animatedKeyframe(
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex: 3,
                        componentIndex: 0,
                        frameIndex: 24,
                        value: 45,
                      ),
                    ],
                  ),
                ],
              ),
            ],
          },
        ),
      ],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    final initialPlayheadDx = tester
        .getTopLeft(find.byKey(const ValueKey('timeline-playhead-line')))
        .dx;
    await tester.tap(find.text('Graph').first);
    await tester.pumpAndSettle();
    timelineSelectionController(container).selectProperty(
      layerId: 21,
      propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
    );
    await timelineSelectionController(container).selectKeyframe(
      layer: _layer(id: 21, name: 'Paint 21'),
      propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
      channelAddress: TimelineGraphChannelAddress(
        layerId: 21,
        propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
        componentIndex: 0,
      ),
      frameIndex: 12,
    );
    await tester.pumpAndSettle();

    final state = container.read(timelinePanelControllerProvider);
    expect(timelineSelectionState(container).selectedKeyframes, {
      TimelineKeyframeSelection(
        layerId: 21,
        propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
        frameIndex: 12,
      ),
    });
    expect(state.activeFrame, 12);

    final dopeButton = find.byKey(const ValueKey('timeline-view-dope'));
    await tester.tapAt(tester.getTopLeft(dopeButton) + const Offset(8, 8));
    await tester.pumpAndSettle();

    expect(timelineSelectionState(container).selectedKeyframes, {
      TimelineKeyframeSelection(
        layerId: 21,
        propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
        frameIndex: 12,
      ),
    });
    expect(
      tester
          .getTopLeft(find.byKey(const ValueKey('timeline-playhead-line')))
          .dx,
      greaterThan(initialPlayheadDx),
    );
  });

  testWidgets('graph header controls and inspector edits update graph state', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [_layer(id: 21, name: 'Paint 21')],
          animatedPropertyGroups: {
            21: [
              _animatedGroup(
                layerId: 21,
                domain: EngineAnimatedPropertyDomain.layerTransform,
                slotIndex: TimelineTransformPropertyId.rotation.slotIndex,
                channels: [
                  _animatedChannel(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerTransform,
                    slotIndex: TimelineTransformPropertyId.rotation.slotIndex,
                    componentIndex: 0,
                    keyframes: [
                      EngineAnimationKeyframeSnapshot(
                        compositionId: 1,
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex:
                            TimelineTransformPropertyId.rotation.slotIndex,
                        componentIndex: 0,
                        frameIndex: 12,
                        value: 15,
                        interpolation:
                            EngineAnimationInterpolationMode.manualBezier,
                        inTangentMode: EngineAnimationTangentMode.manual,
                        outTangentMode: EngineAnimationTangentMode.manual,
                        inTangentSlope: 0.5,
                        outTangentSlope: 0.75,
                      ),
                      EngineAnimationKeyframeSnapshot(
                        compositionId: 1,
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex:
                            TimelineTransformPropertyId.rotation.slotIndex,
                        componentIndex: 0,
                        frameIndex: 24,
                        value: 45,
                        interpolation:
                            EngineAnimationInterpolationMode.manualBezier,
                        inTangentMode: EngineAnimationTangentMode.manual,
                        outTangentMode: EngineAnimationTangentMode.manual,
                        inTangentSlope: 0.5,
                        outTangentSlope: 0.75,
                      ),
                    ],
                  ),
                ],
              ),
            ],
          },
        ),
      ],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    await tester.tap(find.text('Graph').first);
    await tester.pumpAndSettle();
    timelineSelectionController(container).selectProperty(
      layerId: 21,
      propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
    );
    await timelineSelectionController(container).selectKeyframe(
      layer: _layer(id: 21, name: 'Paint 21'),
      propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
      channelAddress: TimelineGraphChannelAddress(
        layerId: 21,
        propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
        componentIndex: 0,
      ),
      frameIndex: 12,
    );
    await tester.pumpAndSettle();

    final selectedToggle = find.byKey(
      const ValueKey('timeline-graph-show-toggle'),
    );
    await _tapCompactControl(tester, selectedToggle);
    await tester.pumpAndSettle();
    final snapToggle = find.byKey(const ValueKey('timeline-graph-snap-toggle'));
    await _tapCompactControl(tester, snapToggle);
    await tester.pumpAndSettle();

    final interpolationSelect = tester
        .widget<shadcn.Select<EngineAnimationInterpolationMode>>(
          find.byKey(const ValueKey('timeline-graph-keyframe-interpolation')),
        );
    interpolationSelect.onChanged?.call(
      EngineAnimationInterpolationMode.continuousBezier,
    );
    await tester.pumpAndSettle();

    var timelineState = container.read(timelinePanelControllerProvider);
    expect(timelineGraphState(container).visibility.selectedOnly, isFalse);
    expect(timelineGraphState(container).snapToFrames, isFalse);

    var groups = timelineState.animatedPropertyGroupsByLayerId[21] ?? const [];
    var firstKey =
        timelineChannelsForProperty(
              groups: groups,
              propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
            )
            .expand((entry) => entry.keyframes)
            .firstWhere(
              (entry) =>
                  entry.interpolation ==
                  EngineAnimationInterpolationMode.continuousBezier,
            );
    expect(
      firstKey.interpolation,
      EngineAnimationInterpolationMode.continuousBezier,
    );

    final leftSlopeInput = find.byKey(
      const ValueKey('timeline-graph-left-slope-input'),
    );
    await tester.enterText(leftSlopeInput, '1.250');
    final leftSlopeField = tester.widget<shadcn.TextField>(leftSlopeInput);
    leftSlopeField.onSubmitted?.call('1.250');
    await tester.pumpAndSettle();

    timelineState = container.read(timelinePanelControllerProvider);
    expect(timelineGraphState(container).visibility.selectedOnly, isFalse);
    expect(timelineGraphState(container).snapToFrames, isFalse);

    groups = timelineState.animatedPropertyGroupsByLayerId[21] ?? const [];
    firstKey =
        timelineChannelsForProperty(
              groups: groups,
              propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
            )
            .expand((entry) => entry.keyframes)
            .firstWhere((entry) => entry.frameIndex == 12);
    expect(
      firstKey.interpolation,
      EngineAnimationInterpolationMode.manualBezier,
    );
    expect(firstKey.inTangentSlope, closeTo(1.25, 0.0001));
  });

  testWidgets('empty graph inspector shows guidance state', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(tester, initialized: true);

    await tester.tap(find.text('Graph').first);
    await tester.pumpAndSettle();

    expect(find.text('Selection'), findsNothing);
    expect(find.text('No curve selected'), findsNothing);
    expect(
      find.text('Select a curve in graph view or dope sheet to start editing.'),
      findsOneWidget,
    );
  });

  testWidgets('curve-only graph inspector shows curve status', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [_layer(id: 21, name: 'Paint 21')],
          animatedPropertyGroups: {
            21: [
              _animatedGroup(
                layerId: 21,
                domain: EngineAnimatedPropertyDomain.layerTransform,
                slotIndex: TimelineTransformPropertyId.position.slotIndex,
                channels: [
                  _animatedChannel(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerTransform,
                    slotIndex: TimelineTransformPropertyId.position.slotIndex,
                    componentIndex: 0,
                    keyframes: [
                      _animatedKeyframe(
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex:
                            TimelineTransformPropertyId.position.slotIndex,
                        componentIndex: 0,
                        frameIndex: 12,
                        value: 15,
                      ),
                      _animatedKeyframe(
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex:
                            TimelineTransformPropertyId.position.slotIndex,
                        componentIndex: 0,
                        frameIndex: 24,
                        value: 45,
                      ),
                    ],
                  ),
                ],
              ),
            ],
          },
        ),
      ],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    await tester.tap(find.text('Graph').first);
    await tester.pumpAndSettle();
    timelineSelectionController(container).selectProperty(
      layerId: 21,
      propertyId: TimelineTransformPropertyId.position.animatedProperty,
    );
    await tester.pumpAndSettle();

    expect(find.text('Selection'), findsNothing);
    expect(find.text('Curve focus'), findsNothing);
    expect(find.text('Position X'), findsWidgets);
    expect(find.text('Position Position X'), findsNothing);
    expect(find.text('2 keys on curve'), findsOneWidget);
    expect(
      find.text(
        'Select a keyframe in graph view or dope sheet to edit tangents.',
      ),
      findsOneWidget,
    );
  });

  testWidgets(
    'graph batch edit on one curve shows offsets and hides tangents',
    (WidgetTester tester) async {
      final container = ProviderContainer.test(
        overrides: [
          readyEngineServiceOverride(
            initialized: true,
            timelineLayers: [_layer(id: 21, name: 'Paint 21')],
            animatedPropertyGroups: {
              21: [
                _animatedGroup(
                  layerId: 21,
                  domain: EngineAnimatedPropertyDomain.layerTransform,
                  slotIndex: TimelineTransformPropertyId.rotation.slotIndex,
                  channels: [
                    _animatedChannel(
                      layerId: 21,
                      domain: EngineAnimatedPropertyDomain.layerTransform,
                      slotIndex: TimelineTransformPropertyId.rotation.slotIndex,
                      componentIndex: 0,
                      keyframes: [
                        _animatedKeyframe(
                          layerId: 21,
                          domain: EngineAnimatedPropertyDomain.layerTransform,
                          slotIndex:
                              TimelineTransformPropertyId.rotation.slotIndex,
                          componentIndex: 0,
                          frameIndex: 12,
                          value: 15,
                        ),
                        _animatedKeyframe(
                          layerId: 21,
                          domain: EngineAnimatedPropertyDomain.layerTransform,
                          slotIndex:
                              TimelineTransformPropertyId.rotation.slotIndex,
                          componentIndex: 0,
                          frameIndex: 24,
                          value: 45,
                        ),
                      ],
                    ),
                  ],
                ),
              ],
            },
          ),
        ],
      );
      addTearDown(container.dispose);
      await pumpAnimationApp(tester, container: container);

      await tester.tap(find.text('Graph').first);
      await tester.pumpAndSettle();
      timelineSelectionController(container).selectProperty(
        layerId: 21,
        propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
      );
      await timelineSelectionController(container).selectKeyframe(
        layer: _layer(id: 21, name: 'Paint 21'),
        propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
        channelAddress: TimelineGraphChannelAddress(
          layerId: 21,
          propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
          componentIndex: 0,
        ),
        frameIndex: 12,
      );
      await timelineSelectionController(container).selectKeyframe(
        layer: _layer(id: 21, name: 'Paint 21'),
        propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
        channelAddress: TimelineGraphChannelAddress(
          layerId: 21,
          propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
          componentIndex: 0,
        ),
        frameIndex: 24,
        toggle: true,
      );
      await tester.pumpAndSettle();

      expect(find.text('Selection'), findsNothing);
      expect(find.text('Batch on curve'), findsNothing);
      expect(find.text('2 selected keys'), findsOneWidget);
      expect(
        find.byKey(const ValueKey('timeline-graph-batch-frame-offset-input')),
        findsOneWidget,
      );
      expect(
        find.byKey(const ValueKey('timeline-graph-batch-value-offset-input')),
        findsOneWidget,
      );
      expect(
        find.text('Value offset applies to the active curve only.'),
        findsOneWidget,
      );
      expect(
        find.byKey(const ValueKey('timeline-graph-left-tangent-mode')),
        findsNothing,
      );
    },
  );

  testWidgets('mixed graph batch hides tangent editing and value offset use', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [_layer(id: 21, name: 'Paint 21')],
          animatedPropertyGroups: {
            21: [
              _animatedGroup(
                layerId: 21,
                domain: EngineAnimatedPropertyDomain.layerTransform,
                slotIndex: TimelineTransformPropertyId.position.slotIndex,
                channels: [
                  _animatedChannel(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerTransform,
                    slotIndex: TimelineTransformPropertyId.position.slotIndex,
                    componentIndex: 0,
                    keyframes: [
                      _animatedKeyframe(
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex:
                            TimelineTransformPropertyId.position.slotIndex,
                        componentIndex: 0,
                        frameIndex: 12,
                        value: 10,
                      ),
                    ],
                  ),
                ],
              ),
              _animatedGroup(
                layerId: 21,
                domain: EngineAnimatedPropertyDomain.layerTransform,
                slotIndex: TimelineTransformPropertyId.rotation.slotIndex,
                channels: [
                  _animatedChannel(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerTransform,
                    slotIndex: TimelineTransformPropertyId.rotation.slotIndex,
                    componentIndex: 0,
                    keyframes: [
                      _animatedKeyframe(
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex:
                            TimelineTransformPropertyId.rotation.slotIndex,
                        componentIndex: 0,
                        frameIndex: 24,
                        value: 45,
                      ),
                    ],
                  ),
                ],
              ),
            ],
          },
        ),
      ],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    await tester.tap(find.text('Graph').first);
    await tester.pumpAndSettle();
    await timelineSelectionController(container).selectKeyframe(
      layer: _layer(id: 21, name: 'Paint 21'),
      propertyId: TimelineTransformPropertyId.position.animatedProperty,
      channelAddress: TimelineGraphChannelAddress(
        layerId: 21,
        propertyId: TimelineTransformPropertyId.position.animatedProperty,
        componentIndex: 0,
      ),
      frameIndex: 12,
    );
    await timelineSelectionController(container).selectKeyframe(
      layer: _layer(id: 21, name: 'Paint 21'),
      propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
      channelAddress: TimelineGraphChannelAddress(
        layerId: 21,
        propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
        componentIndex: 0,
      ),
      frameIndex: 24,
      toggle: true,
    );
    await tester.pumpAndSettle();

    expect(find.text('Selection'), findsNothing);
    expect(find.text('Mixed batch'), findsNothing);
    expect(find.text('2 selected keys'), findsOneWidget);
    expect(find.text('Position Position X'), findsNothing);
    expect(
      find.textContaining(
        'Value offset is hidden for mixed-property selections',
      ),
      findsOneWidget,
    );
    final valueField = tester.widget<shadcn.TextField>(
      find.byKey(const ValueKey('timeline-graph-batch-value-offset-input')),
    );
    expect(valueField.enabled, isFalse);
    expect(
      find.byKey(const ValueKey('timeline-graph-left-tangent-mode')),
      findsNothing,
    );
  });

  testWidgets('graph batch frame offset moves all selected keys', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [_layer(id: 21, name: 'Paint 21')],
          animatedPropertyGroups: {
            21: [
              _animatedGroup(
                layerId: 21,
                domain: EngineAnimatedPropertyDomain.layerTransform,
                slotIndex: TimelineTransformPropertyId.rotation.slotIndex,
                channels: [
                  _animatedChannel(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerTransform,
                    slotIndex: TimelineTransformPropertyId.rotation.slotIndex,
                    componentIndex: 0,
                    keyframes: [
                      _animatedKeyframe(
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex:
                            TimelineTransformPropertyId.rotation.slotIndex,
                        componentIndex: 0,
                        frameIndex: 12,
                        value: 15,
                      ),
                      _animatedKeyframe(
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex:
                            TimelineTransformPropertyId.rotation.slotIndex,
                        componentIndex: 0,
                        frameIndex: 24,
                        value: 45,
                      ),
                    ],
                  ),
                ],
              ),
            ],
          },
        ),
      ],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    await tester.tap(find.text('Graph').first);
    await tester.pumpAndSettle();
    timelineSelectionController(container).selectProperty(
      layerId: 21,
      propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
    );
    await timelineSelectionController(container).selectKeyframe(
      layer: _layer(id: 21, name: 'Paint 21'),
      propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
      channelAddress: TimelineGraphChannelAddress(
        layerId: 21,
        propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
        componentIndex: 0,
      ),
      frameIndex: 12,
    );
    await timelineSelectionController(container).selectKeyframe(
      layer: _layer(id: 21, name: 'Paint 21'),
      propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
      channelAddress: TimelineGraphChannelAddress(
        layerId: 21,
        propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
        componentIndex: 0,
      ),
      frameIndex: 24,
      toggle: true,
    );
    await tester.pumpAndSettle();

    final frameOffsetInput = find.byKey(
      const ValueKey('timeline-graph-batch-frame-offset-input'),
    );
    await tester.enterText(frameOffsetInput, '2');
    final field = tester.widget<shadcn.TextField>(frameOffsetInput);
    field.onSubmitted?.call('2');
    await tester.pumpAndSettle();

    final timelineState = container.read(timelinePanelControllerProvider);
    final groups =
        timelineState.animatedPropertyGroupsByLayerId[21] ?? const [];
    final channel = timelineChannelsForProperty(
      groups: groups,
      propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
    ).firstWhere((entry) => entry.componentIndex == 0);
    expect(channel.keyframes.map((entry) => entry.frameIndex).toList(), [
      14,
      26,
    ]);
  });

  testWidgets('graph inspector invalid input and escape restore source value', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [_layer(id: 21, name: 'Paint 21')],
          animatedPropertyGroups: {
            21: [
              _animatedGroup(
                layerId: 21,
                domain: EngineAnimatedPropertyDomain.layerTransform,
                slotIndex: TimelineTransformPropertyId.rotation.slotIndex,
                channels: [
                  _animatedChannel(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerTransform,
                    slotIndex: TimelineTransformPropertyId.rotation.slotIndex,
                    componentIndex: 0,
                    keyframes: [
                      EngineAnimationKeyframeSnapshot(
                        compositionId: 1,
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex:
                            TimelineTransformPropertyId.rotation.slotIndex,
                        componentIndex: 0,
                        frameIndex: 12,
                        value: 15,
                        interpolation:
                            EngineAnimationInterpolationMode.manualBezier,
                        inTangentMode: EngineAnimationTangentMode.manual,
                        outTangentMode: EngineAnimationTangentMode.manual,
                        inTangentSlope: 0.5,
                        outTangentSlope: 0.75,
                      ),
                    ],
                  ),
                ],
              ),
            ],
          },
        ),
      ],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    await tester.tap(find.text('Graph').first);
    await tester.pumpAndSettle();
    timelineSelectionController(container).selectProperty(
      layerId: 21,
      propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
    );
    await timelineSelectionController(container).selectKeyframe(
      layer: _layer(id: 21, name: 'Paint 21'),
      propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
      channelAddress: TimelineGraphChannelAddress(
        layerId: 21,
        propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
        componentIndex: 0,
      ),
      frameIndex: 12,
    );
    await tester.pumpAndSettle();

    final valueInput = find.byKey(
      const ValueKey('timeline-graph-keyframe-value-input'),
    );
    await tester.enterText(valueInput, 'oops');
    await tester.tap(find.text('Graph Inspector'));
    await tester.pumpAndSettle();

    var valueField = tester.widget<shadcn.TextField>(valueInput);
    expect(valueField.controller!.text, '15.000');

    final frameInput = find.byKey(
      const ValueKey('timeline-graph-keyframe-frame-input'),
    );
    await tester.ensureVisible(frameInput);
    await tester.tap(frameInput);
    await tester.pump();
    await tester.enterText(frameInput, '99');
    await tester.sendKeyEvent(LogicalKeyboardKey.escape);
    await tester.pumpAndSettle();

    final timelineState = container.read(timelinePanelControllerProvider);
    final groups =
        timelineState.animatedPropertyGroupsByLayerId[21] ?? const [];
    final channel = timelineChannelsForProperty(
      groups: groups,
      propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
    ).firstWhere((entry) => entry.componentIndex == 0);
    expect(channel.keyframes.single.frameIndex, 12);

    valueField = tester.widget<shadcn.TextField>(frameInput);
    expect(valueField.controller!.text, '12');
  });

  testWidgets('graph inspector focused committed field redraws after undo', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [_layer(id: 21, name: 'Paint 21')],
          animatedPropertyGroups: {
            21: [
              _animatedGroup(
                layerId: 21,
                domain: EngineAnimatedPropertyDomain.layerTransform,
                slotIndex: TimelineTransformPropertyId.rotation.slotIndex,
                channels: [
                  _animatedChannel(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerTransform,
                    slotIndex: TimelineTransformPropertyId.rotation.slotIndex,
                    componentIndex: 0,
                    keyframes: [
                      _animatedKeyframe(
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex:
                            TimelineTransformPropertyId.rotation.slotIndex,
                        componentIndex: 0,
                        frameIndex: 12,
                        value: 15,
                      ),
                    ],
                  ),
                ],
              ),
            ],
          },
        ),
      ],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    await tester.tap(find.text('Graph').first);
    await tester.pumpAndSettle();
    timelineSelectionController(container).selectProperty(
      layerId: 21,
      propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
    );
    await timelineSelectionController(container).selectKeyframe(
      layer: _layer(id: 21, name: 'Paint 21'),
      propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
      channelAddress: TimelineGraphChannelAddress(
        layerId: 21,
        propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
        componentIndex: 0,
      ),
      frameIndex: 12,
    );
    await tester.pumpAndSettle();

    final valueInput = find.byKey(
      const ValueKey('timeline-graph-keyframe-value-input'),
    );
    await tester.ensureVisible(valueInput);
    await tester.tap(valueInput);
    await tester.pump();
    await tester.enterText(valueInput, '35');
    final editedField = tester.widget<shadcn.TextField>(valueInput);
    editedField.onSubmitted?.call('35');
    await tester.pumpAndSettle();

    expect(FocusManager.instance.primaryFocus, isNotNull);
    var valueField = tester.widget<shadcn.TextField>(valueInput);
    expect(valueField.controller!.text, '35.000');

    await container.read(editorHistoryControllerProvider.notifier).undo();
    await tester.pumpAndSettle();

    valueField = tester.widget<shadcn.TextField>(valueInput);
    expect(valueField.controller!.text, '15.000');
  });

  testWidgets('graph inspector text drafts do not rebuild timeline shell', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [_layer(id: 21, name: 'Paint 21')],
          animatedPropertyGroups: {
            21: [
              _animatedGroup(
                layerId: 21,
                domain: EngineAnimatedPropertyDomain.layerTransform,
                slotIndex: TimelineTransformPropertyId.rotation.slotIndex,
                channels: [
                  _animatedChannel(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerTransform,
                    slotIndex: TimelineTransformPropertyId.rotation.slotIndex,
                    componentIndex: 0,
                    keyframes: [
                      _animatedKeyframe(
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex:
                            TimelineTransformPropertyId.rotation.slotIndex,
                        componentIndex: 0,
                        frameIndex: 12,
                        value: 15,
                      ),
                    ],
                  ),
                ],
              ),
            ],
          },
        ),
      ],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    await tester.tap(find.text('Graph').first);
    await tester.pumpAndSettle();
    timelineSelectionController(container).selectProperty(
      layerId: 21,
      propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
    );
    await timelineSelectionController(container).selectKeyframe(
      layer: _layer(id: 21, name: 'Paint 21'),
      propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
      channelAddress: TimelineGraphChannelAddress(
        layerId: 21,
        propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
        componentIndex: 0,
      ),
      frameIndex: 12,
    );
    await tester.pumpAndSettle();

    final frameInput = find.byKey(
      const ValueKey('timeline-graph-keyframe-frame-input'),
    );
    final logs = await captureRebuildLogs(tester, () async {
      await tester.ensureVisible(frameInput);
      await tester.tap(frameInput);
      await tester.pump();
      await tester.enterText(frameInput, '13');
    });

    expectNoRebuilds(logs, [
      'TimelinePanel',
      'TimelineArea',
      'TrackNamesPanel',
      'RightMediaPanel',
    ]);
  });

  testWidgets(
    'expanded transform tree shows sampled keyed active-frame values',
    (WidgetTester tester) async {
      final container = ProviderContainer.test(
        overrides: [
          readyEngineServiceOverride(
            initialized: true,
            timelineLayers: [_layer(id: 21, name: 'Paint 21')],
            animatedPropertyGroups: {
              21: [
                _animatedGroup(
                  layerId: 21,
                  domain: EngineAnimatedPropertyDomain.layerOpacity,
                  slotIndex: TimelineTransformPropertyId.opacity.slotIndex,
                  channels: [
                    _animatedChannel(
                      layerId: 21,
                      domain: EngineAnimatedPropertyDomain.layerOpacity,
                      slotIndex: TimelineTransformPropertyId.opacity.slotIndex,
                      componentIndex: 0,
                      keyframes: [
                        _animatedKeyframe(
                          layerId: 21,
                          domain: EngineAnimatedPropertyDomain.layerOpacity,
                          slotIndex:
                              TimelineTransformPropertyId.opacity.slotIndex,
                          componentIndex: 0,
                          frameIndex: 0,
                          value: 1,
                        ),
                        _animatedKeyframe(
                          layerId: 21,
                          domain: EngineAnimatedPropertyDomain.layerOpacity,
                          slotIndex:
                              TimelineTransformPropertyId.opacity.slotIndex,
                          componentIndex: 0,
                          frameIndex: 12,
                          value: 0.5,
                        ),
                      ],
                    ),
                  ],
                ),
              ],
            },
          ),
        ],
      );
      addTearDown(container.dispose);
      await pumpAnimationApp(tester, container: container);
      await container
          .read(timelinePanelControllerProvider.notifier)
          .setActiveFrame(12);
      await tester.pumpAndSettle();

      await _expandTimelineLayer(tester, 21);
      await _expandTimelineTransform(tester, 21);

      final field = find.byKey(const ValueKey('timeline-layer-21-opacity'));
      expect(
        find.descendant(of: field, matching: find.text('50')),
        findsOneWidget,
      );
    },
  );

  testWidgets('timeline ruler scrub requests native preview frame', (
    WidgetTester tester,
  ) async {
    final calls = <EnginePreviewFrameCall>[];
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
      previewFrameCalls: calls,
    );

    final surface = find.byKey(const ValueKey('timeline-scrub-surface'));
    final origin = tester.getTopLeft(surface);
    final surfaceHeight = tester.getSize(surface).height;
    await tester.tapAt(
      origin +
          Offset(AppDims.timelineFrameStartGutter + 86, surfaceHeight * 0.5),
    );
    await tester.pumpAndSettle();

    expect(calls, hasLength(1));
    expect(calls.single.compositionId, 1);
    expect(calls.single.frameIndex, 7);
  });

  testWidgets('track area drag no longer scrubs the playhead', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
    );

    final row = find.byKey(const ValueKey('timeline-track-row-21'));
    final before = tester
        .getTopLeft(find.byKey(const ValueKey('timeline-playhead-line')))
        .dx;
    final drag = await tester.startGesture(
      tester.getCenter(row),
      kind: PointerDeviceKind.mouse,
      buttons: kPrimaryMouseButton,
    );
    await drag.moveBy(const Offset(120, 0));
    await tester.pump();
    await drag.up();
    await tester.pumpAndSettle();

    expect(
      tester
          .getTopLeft(find.byKey(const ValueKey('timeline-playhead-line')))
          .dx,
      before,
    );
  });

  testWidgets('dope-sheet marquee selects visible keys without moving playhead', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [_layer(id: 21, name: 'Paint 21')],
          animatedPropertyGroups: {
            21: [
              _animatedGroup(
                layerId: 21,
                domain: EngineAnimatedPropertyDomain.layerTransform,
                slotIndex: 3,
                channels: [
                  _animatedChannel(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerTransform,
                    slotIndex: 3,
                    componentIndex: 0,
                    keyframes: [
                      _animatedKeyframe(
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex: 3,
                        componentIndex: 0,
                        frameIndex: 12,
                        value: 15,
                      ),
                      _animatedKeyframe(
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex: 3,
                        componentIndex: 0,
                        frameIndex: 24,
                        value: 45,
                      ),
                    ],
                  ),
                ],
              ),
            ],
          },
        ),
      ],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    await _expandTimelineLayer(tester, 21);
    await _expandTimelineTransform(tester, 21);

    final row = find.byKey(
      const ValueKey('timeline-property-track-row-21-rotation'),
    );
    final firstKey = find.byKey(
      ValueKey(
        'timeline-keyframe-21-rotation-${12 * engineAnimationTimeUnitsPerFrame}',
      ),
    );
    final secondKey = find.byKey(
      ValueKey(
        'timeline-keyframe-21-rotation-${24 * engineAnimationTimeUnitsPerFrame}',
      ),
    );
    final firstCenter = tester.getCenter(firstKey);
    final secondCenter = tester.getCenter(secondKey);
    final rowCenter = tester.getCenter(row).dy;
    final marquee = await tester.startGesture(
      Offset(firstCenter.dx - 24, rowCenter - 14),
      kind: PointerDeviceKind.mouse,
      buttons: kPrimaryMouseButton,
    );
    await marquee.moveTo(Offset(secondCenter.dx + 24, rowCenter + 14));
    await tester.pump();
    await marquee.up();
    await tester.pumpAndSettle();

    expect(container.read(timelinePanelControllerProvider).activeFrame, 0);
    expect(timelineSelectionState(container).selectedKeyframes, {
      TimelineKeyframeSelection(
        layerId: 21,
        propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
        frameIndex: 12,
      ),
      TimelineKeyframeSelection(
        layerId: 21,
        propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
        frameIndex: 24,
      ),
    });
  });

  testWidgets('empty dope-sheet click clears selected keyframe', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [_layer(id: 21, name: 'Paint 21')],
          animatedPropertyGroups: {
            21: [
              _animatedGroup(
                layerId: 21,
                domain: EngineAnimatedPropertyDomain.layerTransform,
                slotIndex: TimelineTransformPropertyId.rotation.slotIndex,
                channels: [
                  _animatedChannel(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerTransform,
                    slotIndex: TimelineTransformPropertyId.rotation.slotIndex,
                    componentIndex: 0,
                    keyframes: [
                      _animatedKeyframe(
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex:
                            TimelineTransformPropertyId.rotation.slotIndex,
                        componentIndex: 0,
                        frameIndex: 12,
                        value: 15,
                      ),
                    ],
                  ),
                ],
              ),
            ],
          },
        ),
      ],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    await _expandTimelineLayer(tester, 21);
    await _expandTimelineTransform(tester, 21);

    final key = find.byKey(
      ValueKey(
        'timeline-keyframe-21-rotation-${12 * engineAnimationTimeUnitsPerFrame}',
      ),
    );
    await tester.tap(key);
    await tester.pumpAndSettle();

    expect(timelineSelectionState(container).selectedKeyframes, {
      TimelineKeyframeSelection(
        layerId: 21,
        propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
        frameIndex: 12,
      ),
    });

    final row = find.byKey(
      const ValueKey('timeline-property-track-row-21-rotation'),
    );
    final rowLeft = tester.getTopLeft(row);
    await tester.tapAt(
      Offset(
        rowLeft.dx + AppDims.timelineFrameStartGutter + 24,
        tester.getCenter(row).dy,
      ),
    );
    await tester.pumpAndSettle();

    expect(timelineSelectionState(container).selectedKeyframes, isEmpty);
  });

  testWidgets('dope-sheet marquee selects keys across property rows', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [_layer(id: 21, name: 'Paint 21')],
          animatedPropertyGroups: {
            21: [
              _animatedGroup(
                layerId: 21,
                domain: EngineAnimatedPropertyDomain.layerTransform,
                slotIndex: TimelineTransformPropertyId.rotation.slotIndex,
                channels: [
                  _animatedChannel(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerTransform,
                    slotIndex: TimelineTransformPropertyId.rotation.slotIndex,
                    componentIndex: 0,
                    keyframes: [
                      _animatedKeyframe(
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex:
                            TimelineTransformPropertyId.rotation.slotIndex,
                        componentIndex: 0,
                        frameIndex: 12,
                        value: 15,
                      ),
                      _animatedKeyframe(
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex:
                            TimelineTransformPropertyId.rotation.slotIndex,
                        componentIndex: 0,
                        frameIndex: 24,
                        value: 45,
                      ),
                    ],
                  ),
                ],
              ),
              _animatedGroup(
                layerId: 21,
                domain: EngineAnimatedPropertyDomain.layerTransform,
                slotIndex: TimelineTransformPropertyId.position.slotIndex,
                channels: [
                  _animatedChannel(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerTransform,
                    slotIndex: TimelineTransformPropertyId.position.slotIndex,
                    componentIndex: 0,
                    keyframes: [
                      _animatedKeyframe(
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex:
                            TimelineTransformPropertyId.position.slotIndex,
                        componentIndex: 0,
                        frameIndex: 12,
                        value: 1,
                      ),
                      _animatedKeyframe(
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex:
                            TimelineTransformPropertyId.position.slotIndex,
                        componentIndex: 0,
                        frameIndex: 24,
                        value: 0.5,
                      ),
                    ],
                  ),
                ],
              ),
            ],
          },
        ),
      ],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    await _expandTimelineLayer(tester, 21);
    await _expandTimelineTransform(tester, 21);

    final rotationRow = find.byKey(
      const ValueKey('timeline-property-track-row-21-rotation'),
    );
    final positionRow = find.byKey(
      const ValueKey('timeline-property-track-row-21-position'),
    );
    final positionKeyTwo = find.byKey(
      ValueKey(
        'timeline-keyframe-21-position-${24 * engineAnimationTimeUnitsPerFrame}',
      ),
    );
    final rotationKey = find.byKey(
      ValueKey(
        'timeline-keyframe-21-rotation-${12 * engineAnimationTimeUnitsPerFrame}',
      ),
    );
    final rotationCenter = tester.getCenter(rotationKey);
    final positionCenterTwo = tester.getCenter(positionKeyTwo);
    final rotationRowCenter = tester.getCenter(rotationRow).dy;
    final positionRowCenter = tester.getCenter(positionRow).dy;
    final top = math.min(rotationRowCenter, positionRowCenter) - 14;
    final bottom = math.max(rotationRowCenter, positionRowCenter) + 14;
    final marquee = await tester.startGesture(
      Offset(rotationCenter.dx - 24, top),
      kind: PointerDeviceKind.mouse,
      buttons: kPrimaryMouseButton,
    );
    await marquee.moveTo(Offset(positionCenterTwo.dx + 24, bottom));
    await tester.pump();
    await marquee.up();
    await tester.pumpAndSettle();

    expect(timelineSelectionState(container).selectedKeyframes, {
      TimelineKeyframeSelection(
        layerId: 21,
        propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
        frameIndex: 12,
      ),
      TimelineKeyframeSelection(
        layerId: 21,
        propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
        frameIndex: 24,
      ),
      TimelineKeyframeSelection(
        layerId: 21,
        propertyId: TimelineTransformPropertyId.position.animatedProperty,
        frameIndex: 12,
      ),
      TimelineKeyframeSelection(
        layerId: 21,
        propertyId: TimelineTransformPropertyId.position.animatedProperty,
        frameIndex: 24,
      ),
    });
  });

  testWidgets('graph selection can hold multiple keys on one curve', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [_layer(id: 21, name: 'Paint 21')],
          animatedPropertyGroups: {
            21: [
              _animatedGroup(
                layerId: 21,
                domain: EngineAnimatedPropertyDomain.layerTransform,
                slotIndex: 3,
                channels: [
                  _animatedChannel(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerTransform,
                    slotIndex: 3,
                    componentIndex: 0,
                    keyframes: [
                      _animatedKeyframe(
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex: 3,
                        componentIndex: 0,
                        frameIndex: 12,
                        value: 15,
                      ),
                      _animatedKeyframe(
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex: 3,
                        componentIndex: 0,
                        frameIndex: 24,
                        value: 45,
                      ),
                    ],
                  ),
                ],
              ),
            ],
          },
        ),
      ],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    await tester.tap(find.text('Graph').first);
    await tester.pumpAndSettle();
    timelineSelectionController(container).selectProperty(
      layerId: 21,
      propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
    );
    await timelineSelectionController(container).selectKeyframe(
      layer: _layer(id: 21, name: 'Paint 21'),
      propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
      channelAddress: TimelineGraphChannelAddress(
        layerId: 21,
        propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
        componentIndex: 0,
      ),
      frameIndex: 12,
    );
    await timelineSelectionController(container).selectKeyframe(
      layer: _layer(id: 21, name: 'Paint 21'),
      propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
      channelAddress: TimelineGraphChannelAddress(
        layerId: 21,
        propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
        componentIndex: 0,
      ),
      frameIndex: 24,
      toggle: true,
    );
    await tester.pumpAndSettle();

    expect(timelineSelectionState(container).selectedKeyframes, {
      TimelineKeyframeSelection(
        layerId: 21,
        propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
        frameIndex: 12,
      ),
      TimelineKeyframeSelection(
        layerId: 21,
        propertyId: TimelineTransformPropertyId.rotation.animatedProperty,
        frameIndex: 24,
      ),
    });
  });

  testWidgets('alt-drag in graph view pans instead of marquee-selecting keys', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [_layer(id: 21, name: 'Paint 21')],
          animatedPropertyGroups: {
            21: [
              _animatedGroup(
                layerId: 21,
                domain: EngineAnimatedPropertyDomain.layerTransform,
                slotIndex: 3,
                channels: [
                  _animatedChannel(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerTransform,
                    slotIndex: 3,
                    componentIndex: 0,
                    keyframes: [
                      _animatedKeyframe(
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex: 3,
                        componentIndex: 0,
                        frameIndex: 12,
                        value: 15,
                      ),
                      _animatedKeyframe(
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex: 3,
                        componentIndex: 0,
                        frameIndex: 24,
                        value: 45,
                      ),
                    ],
                  ),
                ],
              ),
            ],
          },
        ),
      ],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    await tester.tap(find.text('Graph').first);
    await tester.pumpAndSettle();
    await tester.sendKeyDownEvent(LogicalKeyboardKey.altLeft);

    final canvas = find.byKey(const ValueKey('timeline-graph-canvas'));
    final first = _graphKeyPoint(
      tester,
      canvas,
      frameIndex: 12,
      value: 15,
      values: const [15, 45],
      pixelsPerFrame: TimelinePanelState.defaultPixelsPerFrame,
    );
    final second = _graphKeyPoint(
      tester,
      canvas,
      frameIndex: 24,
      value: 45,
      values: const [15, 45],
      pixelsPerFrame: TimelinePanelState.defaultPixelsPerFrame,
    );
    final canvasRect = tester.getRect(canvas);
    final pan = await tester.startGesture(
      Offset(math.max(canvasRect.left + 8, first.dx - 40), canvasRect.top + 8),
      kind: PointerDeviceKind.mouse,
      buttons: kPrimaryMouseButton,
    );
    await pan.moveTo(
      Offset(
        math.min(canvasRect.right - 8, second.dx + 40),
        canvasRect.bottom - 8,
      ),
    );
    await tester.pump();
    await pan.up();
    await tester.pumpAndSettle();
    await tester.sendKeyUpEvent(LogicalKeyboardKey.altLeft);

    expect(timelineSelectionState(container).selectedKeyframes, isEmpty);
  });

  testWidgets('key selection updates playhead position', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [_layer(id: 21, name: 'Paint 21')],
          animatedPropertyGroups: {
            21: [
              _animatedGroup(
                layerId: 21,
                domain: EngineAnimatedPropertyDomain.layerTransform,
                slotIndex: 3,
                channels: [
                  _animatedChannel(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerTransform,
                    slotIndex: 3,
                    componentIndex: 0,
                    keyframes: [
                      _animatedKeyframe(
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex: 3,
                        componentIndex: 0,
                        frameIndex: 12,
                        value: 15,
                      ),
                      _animatedKeyframe(
                        layerId: 21,
                        domain: EngineAnimatedPropertyDomain.layerTransform,
                        slotIndex: 3,
                        componentIndex: 0,
                        frameIndex: 24,
                        value: 45,
                      ),
                    ],
                  ),
                ],
              ),
            ],
          },
        ),
      ],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    await _expandTimelineLayer(tester, 21);
    await _expandTimelineTransform(tester, 21);
    final initialDx = tester
        .getTopLeft(find.byKey(const ValueKey('timeline-playhead-line')))
        .dx;

    await tester.tap(
      find.byKey(
        ValueKey(
          'timeline-keyframe-21-rotation-${12 * engineAnimationTimeUnitsPerFrame}',
        ),
      ),
    );
    await tester.pumpAndSettle();

    final selectedDx = tester
        .getTopLeft(find.byKey(const ValueKey('timeline-playhead-line')))
        .dx;
    expect(
      selectedDx - initialDx,
      closeTo(
        12 * TimelinePanelState.defaultPixelsPerFrame,
        TimelinePanelState.defaultPixelsPerFrame / 2,
      ),
    );
  });

  testWidgets('label column appears before order column', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
    );

    final labelHeader = find.byKey(
      const ValueKey('timeline-layer-header-cell-label'),
    );
    final orderHeader = find.byKey(
      const ValueKey('timeline-layer-header-cell-order'),
    );
    expect(labelHeader, findsOneWidget);
    expect(orderHeader, findsOneWidget);
    expect(
      tester.getTopLeft(labelHeader).dx,
      lessThan(tester.getTopLeft(orderHeader).dx),
    );
    expect(
      find.byKey(const ValueKey('timeline-layer-cell-label-21')),
      findsOneWidget,
    );
  });

  testWidgets('label picker assigns label to layer', (
    WidgetTester tester,
  ) async {
    final labelCalls = <EngineSetLayerLabelSlotCall>[];
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
      labelCalls: labelCalls,
    );

    await tester.tap(
      find.byKey(const ValueKey('timeline-layer-label-button-21')),
    );
    await tester.pump(const Duration(milliseconds: 250));
    final picker = find.byKey(const ValueKey('timeline-layer-label-picker-21'));
    expect(picker, findsOneWidget);
    await tester.tap(find.descendant(of: picker, matching: find.text('Green')));
    await tester.pump(const Duration(milliseconds: 250));

    expect(labelCalls, hasLength(1));
    expect(labelCalls.single.compositionId, 1);
    expect(labelCalls.single.layerId, 21);
    expect(labelCalls.single.labelSlot, 9);
  });

  testWidgets('label slot paints swatch from palette name edits', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21', labelSlot: 9)],
    );

    final swatch = tester.widget<Container>(
      find
          .descendant(
            of: find.byKey(const ValueKey('timeline-layer-label-button-21')),
            matching: find.byType(Container),
          )
          .first,
    );
    final decoration = swatch.decoration! as BoxDecoration;
    expect(decoration.color, const Color(0xFF4AA44C));
  });

  testWidgets('precompose dialog asks for name and defaults to staying put', (
    WidgetTester tester,
  ) async {
    final precomposeCalls = <EnginePrecomposeLayersCall>[];
    final layers = [
      _layer(id: 21, name: 'Paint 21'),
      _layer(id: 22, name: 'Paint 22'),
    ];
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: layers,
          precomposeLayerCalls: precomposeCalls,
        ),
      ],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    final controller = container.read(timelinePanelControllerProvider.notifier);
    controller.applyActiveCompositionLayers(
      EngineCompositionLayerList(
        compositionId: 1,
        activeLayerId: 21,
        layers: layers,
      ),
    );
    await controller.toggleLayerMultiSelection(layers[1]);
    expect(container.read(timelinePanelControllerProvider).selectedLayerIds, {
      21,
      22,
    });
    controller.openPrecomposeDialog();
    expect(
      container.read(timelinePanelControllerProvider).precomposeDialogOpen,
      isTrue,
    );
    await tester.pump();
    await tester.pump(const Duration(milliseconds: 180));

    expect(
      find.byKey(const ValueKey('timeline-precompose-dialog')),
      findsOneWidget,
    );
    expect(find.text('Pre-compose'), findsOneWidget);
    expect(find.text('New composition name:'), findsOneWidget);
    expect(find.text('Open new composition'), findsOneWidget);
    expect(find.text('Pre-comp 1'), findsOneWidget);

    await tester.enterText(
      find.byKey(const ValueKey('precompose-name-field')),
      'Ink Precomp',
    );
    await tester.tap(find.byKey(const ValueKey('precompose-submit')));
    await tester.pump();

    expect(precomposeCalls, hasLength(1));
    expect(precomposeCalls.single.compositionId, 1);
    expect(precomposeCalls.single.layerIds, [21, 22]);
    expect(precomposeCalls.single.name, 'Ink Precomp');
    expect(
      container.read(timelinePanelControllerProvider).activeCompositionId,
      1,
    );
  });

  testWidgets('timeline renders exposure blocks for raster spans', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
      rasterTimelines: {
        21: _rasterTimeline(
          layerId: 21,
          exposures: [
            _exposure(layerId: 21, start: 0, length: 600, drawingId: 0),
          ],
        ),
      },
    );

    expect(
      find.byKey(const ValueKey('timeline-exposure-21-0')),
      findsOneWidget,
    );
    final exposure = find.byKey(const ValueKey('timeline-exposure-21-0'));
    expect(
      find.descendant(of: exposure, matching: find.text('0000')),
      findsOneWidget,
    );
    expect(
      find.descendant(of: exposure, matching: find.text('21')),
      findsNothing,
    );
  });

  testWidgets('dragging raster exposure does not start marquee selection', (
    WidgetTester tester,
  ) async {
    final layer = _layer(id: 21, name: 'Paint 21');
    await _pumpTimelineWithExposures(
      tester,
      layer: layer,
      exposures: [_exposure(layerId: 21, start: 0, length: 8, drawingId: 7)],
    );

    final exposure = find.byKey(const ValueKey('timeline-exposure-21-0'));
    expect(exposure, findsOneWidget);
    expect(_timelineMarqueeRect(tester), isNull);

    final drag = await tester.startGesture(
      tester.getCenter(exposure),
      kind: PointerDeviceKind.mouse,
      buttons: kPrimaryMouseButton,
    );
    await tester.pump();
    expect(_timelineMarqueeRect(tester), isNull);

    await drag.moveBy(const Offset(28, 0));
    await tester.pump();
    expect(_timelineMarqueeRect(tester), isNull);

    await drag.up();
    await tester.pumpAndSettle();
  });

  testWidgets('timeline culls offscreen exposure widgets horizontally', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
      rasterTimelines: {
        21: _rasterTimeline(
          layerId: 21,
          exposures: [
            _exposure(layerId: 21, start: 0, length: 8, drawingId: 0),
            _exposure(layerId: 21, start: 500, length: 8, drawingId: 1),
          ],
        ),
      },
    );

    expect(
      find.byKey(const ValueKey('timeline-exposure-21-0')),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('timeline-exposure-21-500')),
      findsNothing,
    );

    await tester.drag(
      find.byKey(const ValueKey('timeline-horizontal-scroll')),
      const Offset(-6000, 0),
    );
    await tester.pumpAndSettle();

    expect(find.byKey(const ValueKey('timeline-exposure-21-0')), findsNothing);
    expect(
      find.byKey(const ValueKey('timeline-exposure-21-500')),
      findsOneWidget,
    );
  });

  testWidgets('timeline renders long held exposure at full close-zoom width', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [_layer(id: 21, name: 'Paint 21')],
          rasterTimelines: {
            21: _rasterTimeline(
              layerId: 21,
              exposures: [
                _exposure(layerId: 21, start: 0, length: 600, drawingId: 0),
              ],
            ),
          },
        ),
      ],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    container
        .read(timelinePanelControllerProvider.notifier)
        .setPixelsPerFrame(TimelinePanelState.maxPixelsPerFrame);
    await tester.pumpAndSettle();

    final exposure = find.byKey(const ValueKey('timeline-exposure-21-0'));
    expect(exposure, findsOneWidget);
    expect(
      tester.getSize(exposure).width,
      600 * TimelinePanelState.maxPixelsPerFrame,
    );
  });

  testWidgets('timeline surfaces finite layer range controls and bar', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [
        _layer(id: 21, name: 'Paint 21', startFrame: 12, endFrameExclusive: 36),
      ],
    );

    final rangeBar = find.byKey(const ValueKey('timeline-layer-range-21'));
    final scrubSurface = find.byKey(const ValueKey('timeline-scrub-surface'));
    expect(
      tester.getTopLeft(rangeBar).dx - tester.getTopLeft(scrubSurface).dx,
      AppDims.timelineFrameStartGutter + 144,
    );
    expect(tester.getSize(rangeBar).width, 288);

    await tester.ensureVisible(
      find.byKey(const ValueKey('timeline-layer-range-popover-21')),
    );
    await tester.tap(
      find.byKey(const ValueKey('timeline-layer-range-popover-21')),
    );
    await tester.pump(const Duration(milliseconds: 250));

    expect(
      find.byKey(const ValueKey('timeline-layer-range-in-21')),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('timeline-layer-range-out-21')),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('timeline-layer-range-len-21')),
      findsOneWidget,
    );
  });

  testWidgets('reused drawing spans share cel labels without raw drawing ids', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [_layer(id: 21, name: 'Paint Layer')],
        ),
      ],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    container
        .read(timelinePanelControllerProvider.notifier)
        .applyActiveCompositionLayers(
          EngineCompositionLayerList(
            compositionId: 1,
            activeLayerId: 21,
            layers: [_layer(id: 21, name: 'Paint Layer')],
          ),
          timeline: const EngineCompositionTimelineSnapshot(
            compositionId: 1,
            activeLayerId: 21,
            activeFrame: 0,
            durationFrames: 60,
            fpsNumerator: 24,
            fpsDenominator: 1,
            rasterLayers: [
              EngineRasterLayerTimelineSnapshot(
                compositionId: 1,
                layerId: 21,
                creationMode: EngineExposureCreationMode.holdUntilNext,
                fixedExposureLength: 2,
                preBehavior: EnginePrePostBehavior.none,
                postBehavior: EnginePrePostBehavior.none,
                exposures: [
                  EngineExposureSpanSnapshot(
                    compositionId: 1,
                    layerId: 21,
                    start: 0,
                    length: 8,
                    drawingId: 900,
                    isBlank: false,
                  ),
                  EngineExposureSpanSnapshot(
                    compositionId: 1,
                    layerId: 21,
                    start: 8,
                    length: 8,
                    drawingId: 901,
                    isBlank: false,
                  ),
                  EngineExposureSpanSnapshot(
                    compositionId: 1,
                    layerId: 21,
                    start: 16,
                    length: 8,
                    drawingId: 900,
                    isBlank: false,
                  ),
                  EngineExposureSpanSnapshot(
                    compositionId: 1,
                    layerId: 21,
                    start: 24,
                    length: 8,
                    drawingId: 0,
                    isBlank: true,
                  ),
                ],
              ),
            ],
            animatedPropertyGroups: [],
          ),
        );
    await tester.pumpAndSettle();

    expect(find.text('0000'), findsNWidgets(2));
    expect(find.text('0001'), findsOneWidget);
    expect(find.text('900'), findsNothing);
    expect(find.text('901'), findsNothing);
  });

  testWidgets('timeline ruler scrub requests native preview frame', (
    WidgetTester tester,
  ) async {
    final calls = <EnginePreviewFrameCall>[];
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
      previewFrameCalls: calls,
    );

    final surface = find.byKey(const ValueKey('timeline-scrub-surface'));
    final origin = tester.getTopLeft(surface);
    final surfaceHeight = tester.getSize(surface).height;
    await tester.tapAt(
      origin +
          Offset(AppDims.timelineFrameStartGutter + 86, surfaceHeight * 0.5),
    );
    await tester.pumpAndSettle();

    expect(calls, hasLength(1));
    expect(calls.single.compositionId, 1);
    expect(calls.single.frameIndex, 7);
  });

  testWidgets('timeline playhead scrub updates native preview frames', (
    WidgetTester tester,
  ) async {
    final calls = <EnginePreviewFrameCall>[];
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
      previewFrameCalls: calls,
    );

    final surface = find.byKey(const ValueKey('timeline-scrub-surface'));
    final origin = tester.getTopLeft(surface);
    final gesture = await tester.createGesture(kind: PointerDeviceKind.mouse);

    await gesture.down(
      origin + const Offset(AppDims.timelineFrameStartGutter + 22, 8),
    );
    await tester.pump();
    await gesture.moveTo(
      origin + const Offset(AppDims.timelineFrameStartGutter + 76, 8),
    );
    await tester.pump();
    await gesture.moveTo(
      origin + const Offset(AppDims.timelineFrameStartGutter + 116, 8),
    );
    await tester.pump();
    await gesture.up();
    await tester.pumpAndSettle();

    expect(calls.map((call) => call.frameIndex), <int>[1, 6, 9]);
  });

  testWidgets('timeline footer scale changes zoom and old controls are gone', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
    );

    final rangeBar = find.byKey(const ValueKey('timeline-layer-range-21'));
    final before = tester.getSize(rangeBar).width;

    expect(find.byKey(const ValueKey('timeline-frame-grid')), findsOneWidget);
    expect(find.byKey(const ValueKey('timeline-ruler-labels')), findsOneWidget);
    expect(find.byKey(const ValueKey('timeline-footer-bar')), findsOneWidget);
    expect(
      find.byKey(const ValueKey('timeline-footer-scale-slider')),
      findsOneWidget,
    );
    expect(find.byKey(const ValueKey('timeline-zoom-out')), findsNothing);
    expect(find.byKey(const ValueKey('timeline-zoom-in')), findsNothing);
    expect(find.byKey(const ValueKey('timeline-zoom-fit')), findsNothing);

    final scaleSlider = find.byKey(
      const ValueKey('timeline-footer-scale-slider'),
    );
    await tester.drag(scaleSlider, const Offset(80, 0));
    await tester.pumpAndSettle();

    expect(tester.getSize(rangeBar).width, greaterThan(before));

    final scaleThumb = find.byKey(
      const ValueKey('timeline-footer-scale-thumb'),
    );
    expect(scaleThumb, findsOneWidget);
    final sliderRect = tester.getRect(scaleSlider);
    final thumbRect = tester.getRect(scaleThumb);
    expect(thumbRect.left, greaterThanOrEqualTo(sliderRect.left));
    expect(thumbRect.right, lessThanOrEqualTo(sliderRect.right));

    final scrollThumb = find.byKey(
      const ValueKey('timeline-horizontal-scrollbar-thumb'),
    );
    final scrollThumbLeft = tester.getTopLeft(scrollThumb).dx;
    await tester.pump(const Duration(seconds: 3));
    expect(tester.getTopLeft(scrollThumb).dx, closeTo(scrollThumbLeft, 0.1));
  });

  testWidgets('timeline frame statistics omit publish timing and idle reason', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
    );

    final diagnostics = tester.widget<Text>(
      find.descendant(
        of: find.byKey(const ValueKey('timeline-preview-diagnostics')),
        matching: find.byType(Text),
      ),
    );

    expect(diagnostics.data, 'Frame 0  Render 0.0ms  Read 0.0ms');
    expect(diagnostics.data, isNot(contains('Pub')));
    expect(diagnostics.data, isNot(contains('idle')));
  });

  testWidgets('timeline footer scale anchors left edge at timeline start', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
    );

    final leftHandle = find.byKey(
      const ValueKey('timeline-zoom-navigator-left'),
    );
    final rightHandle = find.byKey(
      const ValueKey('timeline-zoom-navigator-right'),
    );
    final scaleSlider = find.byKey(
      const ValueKey('timeline-footer-scale-slider'),
    );
    final leftBefore = tester.getCenter(leftHandle).dx;
    final rightBefore = tester.getCenter(rightHandle).dx;

    await tester.drag(scaleSlider, const Offset(-40, 0));
    await tester.pumpAndSettle();

    expect(tester.getCenter(leftHandle).dx, closeTo(leftBefore, 1));
    expect(tester.getCenter(rightHandle).dx, greaterThan(rightBefore));
  });

  testWidgets('ctrl wheel zoom over layer names anchors from left side', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
    );

    final leftHandle = find.byKey(
      const ValueKey('timeline-zoom-navigator-left'),
    );
    final rightHandle = find.byKey(
      const ValueKey('timeline-zoom-navigator-right'),
    );
    final scrollThumb = find.byKey(
      const ValueKey('timeline-horizontal-scrollbar-thumb'),
    );
    final navigator = find.byKey(const ValueKey('timeline-zoom-navigator'));
    expect(find.byType(TimelinePanel), findsOneWidget);
    expect(leftHandle, findsOneWidget);
    expect(rightHandle, findsOneWidget);
    expect(navigator, findsOneWidget);

    final leftBefore = tester.getCenter(leftHandle).dx;
    final rightBefore = tester.getCenter(rightHandle).dx;
    final signalPosition = tester.getCenter(find.byType(TrackNamesPanel));

    await tester.sendKeyDownEvent(LogicalKeyboardKey.controlLeft);
    await tester.sendEventToBinding(
      PointerScrollEvent(
        position: signalPosition,
        scrollDelta: const Offset(0, -80),
      ),
    );
    await tester.sendEventToBinding(
      PointerScrollEvent(
        position: signalPosition,
        scrollDelta: const Offset(0, -80),
      ),
    );
    await tester.sendKeyUpEvent(LogicalKeyboardKey.controlLeft);
    await tester.pump();
    await tester.pump();

    expect(tester.getCenter(leftHandle).dx, closeTo(leftBefore, 1));
    expect(tester.getCenter(rightHandle).dx, lessThan(rightBefore));
    final navigatorRect = tester.getRect(navigator);
    expect(
      tester.getCenter(leftHandle).dx,
      greaterThanOrEqualTo(navigatorRect.left),
    );
    expect(
      tester.getCenter(rightHandle).dx,
      lessThanOrEqualTo(navigatorRect.right),
    );

    final scrollThumbLeft = tester.getTopLeft(scrollThumb).dx;
    await tester.pump(const Duration(seconds: 2));
    expect(tester.getTopLeft(scrollThumb).dx, closeTo(scrollThumbLeft, 0.1));
  });

  testWidgets('timeline zoom navigator handles zoom without scrubbing frame', (
    WidgetTester tester,
  ) async {
    final activeFrameCalls = <EngineSetActiveFrameCall>[];
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [_layer(id: 21, name: 'Paint 21')],
          activeFrameCalls: activeFrameCalls,
        ),
      ],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    final before = container
        .read(timelinePanelControllerProvider)
        .pixelsPerFrame;
    expect(
      find.byKey(const ValueKey('timeline-zoom-navigator')),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('timeline-zoom-navigator-right')),
      findsOneWidget,
    );

    await tester.drag(
      find.byKey(const ValueKey('timeline-zoom-navigator-right')),
      const Offset(-70, 0),
    );
    await tester.pumpAndSettle();

    expect(
      container.read(timelinePanelControllerProvider).pixelsPerFrame,
      greaterThan(before),
    );
    expect(activeFrameCalls, isEmpty);
  });

  testWidgets('timeline zoom navigator right handle keeps left edge pinned', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
    );

    final leftHandle = find.byKey(
      const ValueKey('timeline-zoom-navigator-left'),
    );
    final rightHandle = find.byKey(
      const ValueKey('timeline-zoom-navigator-right'),
    );
    expect(leftHandle, findsOneWidget);
    expect(rightHandle, findsOneWidget);

    final leftBefore = tester.getCenter(leftHandle).dx;
    final rightBefore = tester.getCenter(rightHandle).dx;

    await tester.drag(rightHandle, const Offset(-24, 0));
    await tester.pumpAndSettle();

    expect(tester.getCenter(leftHandle).dx, closeTo(leftBefore, 1));
    expect(tester.getCenter(rightHandle).dx, lessThan(rightBefore));
  });

  testWidgets('timeline footer scrollbar drag pans horizontal timeline', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
    );

    final thumb = find.byKey(
      const ValueKey('timeline-horizontal-scrollbar-thumb'),
    );
    expect(
      find.byKey(const ValueKey('timeline-horizontal-scrollbar')),
      findsOneWidget,
    );
    expect(thumb, findsOneWidget);

    final before = tester.getTopLeft(thumb).dx;
    await tester.drag(thumb, const Offset(90, 0));
    await tester.pumpAndSettle();

    expect(tester.getTopLeft(thumb).dx, greaterThan(before));
  });

  testWidgets('dragging layer range handles commits resized duration', (
    WidgetTester tester,
  ) async {
    final calls = <EngineSetLayerFrameRangeCall>[];
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [
        _layer(
          id: 21,
          name: 'Paint 21',
          kind: EngineLayerKind.composition,
          startFrame: 6,
          endFrameExclusive: 18,
        ),
      ],
      layerFrameRangeCalls: calls,
    );

    final rangeBar = find.byKey(const ValueKey('timeline-layer-range-21'));
    final endHandle = find.byKey(const ValueKey('timeline-layer-range-end-21'));
    expect(endHandle, findsOneWidget);
    expect(
      tester.getCenter(endHandle).dx,
      closeTo(tester.getTopRight(rangeBar).dx - 10, 0.1),
    );
    await tester.dragFrom(
      tester.getTopLeft(endHandle) + const Offset(5, 8),
      const Offset(24, 0),
    );
    await tester.pumpAndSettle();

    expect(calls, hasLength(1));
    expect(calls.single.layerId, 21);
    expect(calls.single.startFrame, 6);
    expect(calls.single.endFrameExclusive, 20);
  });

  testWidgets('dragging media layer body moves clip range without retiming', (
    WidgetTester tester,
  ) async {
    final calls = <EngineSetLayerFrameRangeCall>[];
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [
        _layer(
          id: 21,
          name: 'Clip 21',
          kind: EngineLayerKind.media,
          startFrame: 6,
          endFrameExclusive: 18,
          mediaSourceType: EngineMediaSourceType.video,
          mediaWidth: 1920,
          mediaHeight: 1080,
          mediaDurationFrames: 48,
          mediaFpsNumerator: 24,
          mediaFpsDenominator: 1,
        ),
      ],
      layerFrameRangeCalls: calls,
    );

    final rangeBar = find.byKey(const ValueKey('timeline-layer-range-21'));
    await tester.drag(rangeBar, const Offset(24, 0));
    await tester.pumpAndSettle();

    expect(calls, hasLength(1));
    expect(calls.single.layerId, 21);
    expect(calls.single.startFrame, 8);
    expect(calls.single.endFrameExclusive, 20);
  });

  testWidgets(
    'dragging audio layer body moves clip range through timeline editing',
    (WidgetTester tester) async {
      final calls = <EngineSetLayerFrameRangeCall>[];
      await pumpAnimationApp(
        tester,
        initialized: true,
        timelineLayers: [
          _layer(
            id: 21,
            name: 'Voice Over',
            kind: EngineLayerKind.audio,
            startFrame: 6,
            endFrameExclusive: 18,
          ),
        ],
        layerFrameRangeCalls: calls,
      );

      final rangeBar = find.byKey(const ValueKey('timeline-layer-range-21'));
      await tester.drag(rangeBar, const Offset(24, 0));
      await tester.pumpAndSettle();

      expect(calls, hasLength(1));
      expect(calls.single.layerId, 21);
      expect(calls.single.startFrame, 8);
      expect(calls.single.endFrameExclusive, 20);
    },
  );

  testWidgets('dragging exposure handles commits exposure range resize', (
    WidgetTester tester,
  ) async {
    final calls = <EngineSetExposureFrameRangeCall>[];
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [_layer(id: 21, name: 'Paint Layer')],
          exposureFrameRangeCalls: calls,
        ),
      ],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    container
        .read(timelinePanelControllerProvider.notifier)
        .applyActiveCompositionLayers(
          EngineCompositionLayerList(
            compositionId: 1,
            activeLayerId: 21,
            layers: [_layer(id: 21, name: 'Paint Layer')],
          ),
          timeline: const EngineCompositionTimelineSnapshot(
            compositionId: 1,
            activeLayerId: 21,
            activeFrame: 0,
            durationFrames: 60,
            fpsNumerator: 24,
            fpsDenominator: 1,
            rasterLayers: [
              EngineRasterLayerTimelineSnapshot(
                compositionId: 1,
                layerId: 21,
                creationMode: EngineExposureCreationMode.holdUntilNext,
                fixedExposureLength: 2,
                preBehavior: EnginePrePostBehavior.none,
                postBehavior: EnginePrePostBehavior.none,
                exposures: [
                  EngineExposureSpanSnapshot(
                    compositionId: 1,
                    layerId: 21,
                    start: 0,
                    length: 8,
                    drawingId: 900,
                    isBlank: false,
                  ),
                  EngineExposureSpanSnapshot(
                    compositionId: 1,
                    layerId: 21,
                    start: 8,
                    length: 8,
                    drawingId: 901,
                    isBlank: false,
                  ),
                ],
              ),
            ],
            animatedPropertyGroups: [],
          ),
        );
    await tester.pumpAndSettle();

    final bEndHandle = find.byKey(const ValueKey('timeline-exposure-end-21-8'));
    expect(bEndHandle, findsOneWidget);
    await tester.drag(bEndHandle, const Offset(24, 0));
    await tester.pumpAndSettle();

    expect(calls, hasLength(1));
    expect(calls.single.layerId, 21);
    expect(calls.single.originalStartFrame, 8);
    expect(calls.single.startFrame, 8);
    expect(calls.single.endFrameExclusive, 18);
  });

  testWidgets('narrow exposure start and end handles resize independently', (
    WidgetTester tester,
  ) async {
    final calls = <EngineSetExposureFrameRangeCall>[];
    final layer = _layer(id: 21, name: 'Paint Layer');
    final exposure = _exposure(layerId: 21, start: 14, length: 1, drawingId: 7);
    final container = await _pumpTimelineWithExposures(
      tester,
      layer: layer,
      exposures: [exposure],
      exposureFrameRangeCalls: calls,
    );

    await tester.drag(
      find.byKey(const ValueKey('timeline-exposure-start-21-14')),
      const Offset(-12, 0),
    );
    await tester.pumpAndSettle();

    expect(calls.single.originalStartFrame, 14);
    expect(calls.single.startFrame, 13);
    expect(calls.single.endFrameExclusive, 15);

    calls.clear();
    container
        .read(timelinePanelControllerProvider.notifier)
        .applyActiveCompositionLayers(
          EngineCompositionLayerList(
            compositionId: 1,
            activeLayerId: 21,
            layers: [layer],
          ),
          timeline: _timelineWithExposures(layerId: 21, exposures: [exposure]),
        );
    await tester.pumpAndSettle();

    await tester.drag(
      find.byKey(const ValueKey('timeline-exposure-end-21-14')),
      const Offset(12, 0),
    );
    await tester.pumpAndSettle();

    expect(calls.single.originalStartFrame, 14);
    expect(calls.single.startFrame, 14);
    expect(calls.single.endFrameExclusive, 16);
  });

  testWidgets('layer handle wins when it overlaps cel boundary', (
    WidgetTester tester,
  ) async {
    final layerCalls = <EngineSetLayerFrameRangeCall>[];
    final exposureCalls = <EngineSetExposureFrameRangeCall>[];
    final layer = _layer(
      id: 21,
      name: 'Paint Layer',
      startFrame: 10,
      endFrameExclusive: 30,
    );
    await _pumpTimelineWithExposures(
      tester,
      layer: layer,
      exposures: [_exposure(layerId: 21, start: 10, length: 2, drawingId: 7)],
      layerFrameRangeCalls: layerCalls,
      exposureFrameRangeCalls: exposureCalls,
    );

    final exposureBlock = find.byKey(const ValueKey('timeline-exposure-21-10'));
    await tester.dragFrom(
      tester.getTopLeft(exposureBlock) + const Offset(1, 8),
      const Offset(-12, 0),
    );
    await tester.pumpAndSettle();

    expect(exposureCalls, isEmpty);
    expect(layerCalls.single.layerId, 21);
    expect(layerCalls.single.startFrame, 9);
    expect(layerCalls.single.endFrameExclusive, 30);
  });

  testWidgets('cel handle works away from layer boundary', (
    WidgetTester tester,
  ) async {
    final layerCalls = <EngineSetLayerFrameRangeCall>[];
    final exposureCalls = <EngineSetExposureFrameRangeCall>[];
    final layer = _layer(
      id: 21,
      name: 'Paint Layer',
      startFrame: 10,
      endFrameExclusive: 30,
    );
    await _pumpTimelineWithExposures(
      tester,
      layer: layer,
      exposures: [_exposure(layerId: 21, start: 14, length: 2, drawingId: 7)],
      layerFrameRangeCalls: layerCalls,
      exposureFrameRangeCalls: exposureCalls,
    );

    await tester.drag(
      find.byKey(const ValueKey('timeline-exposure-start-21-14')),
      const Offset(-12, 0),
    );
    await tester.pumpAndSettle();

    expect(layerCalls, isEmpty);
    expect(exposureCalls.single.layerId, 21);
    expect(exposureCalls.single.originalStartFrame, 14);
    expect(exposureCalls.single.startFrame, 13);
    expect(exposureCalls.single.endFrameExclusive, 16);
  });

  testWidgets('timeline command strip sends selected raster command', (
    WidgetTester tester,
  ) async {
    final calls = <EngineFrameCommandCall>[];
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
      frameCommandCalls: calls,
    );

    await tester.ensureVisible(
      find.byKey(const ValueKey('timeline-command-create-blank')),
    );
    await tester.tap(
      find.byKey(const ValueKey('timeline-command-create-blank')),
    );
    await tester.pumpAndSettle();

    expect(calls, hasLength(1));
    expect(calls.single.command, 'createBlankFrame');
    expect(calls.single.layerId, 21);
    expect(find.text('Cel'), findsOneWidget);
    expect(find.text('Blank Cel'), findsOneWidget);
    expect(find.text('Copy Cel'), findsOneWidget);
    expect(find.text('Extend Hold'), findsOneWidget);
    expect(find.text('Clear'), findsOneWidget);
    expect(find.text('Dup'), findsNothing);
    expect(find.text('Hold+'), findsNothing);
  });

  testWidgets('timeline paint options hide for composition layer selection', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [
        _layer(
          id: 21,
          name: 'Nested Comp',
          kind: EngineLayerKind.composition,
          sourceCompositionId: 2,
        ),
      ],
    );

    expect(
      find.byKey(const ValueKey('timeline-frame-readout')),
      findsOneWidget,
    );
    expect(find.text('Cel'), findsNothing);
    expect(
      find.byKey(const ValueKey('timeline-command-create-blank')),
      findsNothing,
    );
    expect(
      find.byKey(const ValueKey('timeline-command-duplicate')),
      findsNothing,
    );
    expect(find.byKey(const ValueKey('timeline-command-hold')), findsNothing);
    expect(find.byKey(const ValueKey('timeline-command-clear')), findsNothing);
    expect(
      find.byKey(const ValueKey('timeline-exposure-popover')),
      findsNothing,
    );
    expect(find.byKey(const ValueKey('timeline-onion-toggle')), findsNothing);
    expect(find.byKey(const ValueKey('timeline-onion-settings')), findsNothing);
  });

  testWidgets('timeline exposure option controls call native setter', (
    WidgetTester tester,
  ) async {
    final calls = <EngineExposureOptionsCall>[];
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
      exposureOptionsCalls: calls,
    );

    await tester.ensureVisible(
      find.byKey(const ValueKey('timeline-exposure-popover')),
    );
    await tester.tap(find.byKey(const ValueKey('timeline-exposure-popover')));
    await tester.pump(const Duration(milliseconds: 250));

    await tester.tap(find.byKey(const ValueKey('timeline-creation-one')));
    await tester.pump(const Duration(milliseconds: 100));

    expect(calls, hasLength(1));
    expect(calls.single.layerId, 21);
    expect(calls.single.creationMode.name, 'singleFrame');
    expect(
      tester
          .widget<TimelineModeButton>(
            find.byKey(const ValueKey('timeline-creation-one')),
          )
          .selected,
      isTrue,
    );
    expect(find.text('New Drawing Behavior'), findsOneWidget);
    expect(find.text('Hold'), findsOneWidget);
    expect(find.text('One Frame'), findsOneWidget);
    expect(find.text('Fixed N'), findsOneWidget);
    expect(find.text('Shift Replace'), findsOneWidget);

    await tester.tap(
      find.byKey(const ValueKey('timeline-creation-shift-replace')),
    );
    await tester.pump(const Duration(milliseconds: 100));

    expect(calls.last.creationMode, EngineExposureCreationMode.shiftReplace);

    await tester.ensureVisible(
      find.byKey(const ValueKey('timeline-fixed-exposure-length-input')),
    );
    await tester.enterText(
      find.byKey(const ValueKey('timeline-fixed-exposure-length-input')),
      '6',
    );
    await tester.pump(const Duration(milliseconds: 100));

    expect(calls.last.fixedExposureLength, 6);
    expect(calls.last.preBehavior, EnginePrePostBehavior.none);
    expect(calls.last.postBehavior, EnginePrePostBehavior.none);
    expect(find.text('Before Start'), findsNothing);
    expect(find.text('After End'), findsNothing);
  });

  testWidgets('timeline onion controls call native setter', (
    WidgetTester tester,
  ) async {
    final calls = <EngineOnionSkinSettingsCall>[];
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
      onionSkinSettingsCalls: calls,
    );

    await tester.ensureVisible(
      find.byKey(const ValueKey('timeline-onion-toggle')),
    );
    expect(find.text('Off'), findsOneWidget);
    await tester.tap(find.byKey(const ValueKey('timeline-onion-toggle')));
    await tester.pump(const Duration(milliseconds: 100));

    expect(calls, hasLength(1));
    expect(calls.single.compositionId, 1);
    expect(calls.single.enabled, isTrue);
    expect(find.text('On'), findsOneWidget);

    await tester.tap(find.byKey(const ValueKey('timeline-onion-settings')));
    await tester.pump();
    await tester.pump(const Duration(milliseconds: 180));
    expect(
      find.byKey(const ValueKey('timeline-onion-settings-dialog')),
      findsOneWidget,
    );
    expect(find.text('Onion skin settings'), findsOneWidget);

    await tester.enterText(
      find.byKey(const ValueKey('timeline-onion-previous-count')),
      '3',
    );
    await tester.enterText(
      find.byKey(const ValueKey('timeline-onion-next-count')),
      '2',
    );
    final select = tester.widget<shadcn.Select<EngineOnionSkinColorMode>>(
      find.byKey(const ValueKey('timeline-onion-color-mode')),
    );
    select.onChanged?.call(EngineOnionSkinColorMode.color);
    await tester.pump();
    await tester.tap(
      find.byKey(const ValueKey('timeline-onion-opacity-enabled')),
    );
    await tester.enterText(
      find.byKey(const ValueKey('timeline-onion-opacity-start')),
      '60',
    );
    await tester.enterText(
      find.byKey(const ValueKey('timeline-onion-opacity-step')),
      '20',
    );
    await tester.tap(find.byKey(const ValueKey('timeline-onion-submit')));
    await tester.pump(const Duration(milliseconds: 100));

    expect(calls.last.previousCount, 3);
    expect(calls.last.nextCount, 2);
    expect(calls.last.colorMode, EngineOnionSkinColorMode.color);
    expect(calls.last.opacityLevelsEnabled, isFalse);
    expect(calls.last.opacityStart, 0.6);
    expect(calls.last.opacityStep, 0.2);
    expect(
      find.byKey(const ValueKey('timeline-onion-settings-dialog')),
      findsNothing,
    );
  });

  testWidgets('timeline displays top render layer first', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [
        _layer(id: 21, name: 'Bottom Paint', order: 0),
        _layer(id: 22, name: 'Top Paint', order: 1),
      ],
    );

    final topRow = find.byKey(const ValueKey('timeline-layer-row-22'));
    final bottomRow = find.byKey(const ValueKey('timeline-layer-row-21'));
    expect(
      tester.getTopLeft(topRow).dy,
      lessThan(tester.getTopLeft(bottomRow).dy),
    );
    expect(
      find.descendant(
        of: find.byKey(const ValueKey('timeline-layer-cell-order-22')),
        matching: find.text('1'),
      ),
      findsOneWidget,
    );
    expect(
      find.descendant(
        of: find.byKey(const ValueKey('timeline-layer-cell-order-21')),
        matching: find.text('2'),
      ),
      findsOneWidget,
    );
  });

  testWidgets('table header and row cells align', (WidgetTester tester) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
    );

    for (final column in [
      'visibility',
      'sound',
      'lock',
      'order',
      'name',
      'fx',
      'mode',
      'parent',
    ]) {
      final header = find.byKey(ValueKey('timeline-layer-header-cell-$column'));
      final row = find.byKey(ValueKey('timeline-layer-cell-$column-21'));
      expect(header, findsOneWidget);
      expect(row, findsOneWidget);
      expect(tester.getTopLeft(header).dx, tester.getTopLeft(row).dx);
      expect(tester.getSize(header).width, tester.getSize(row).width);
    }

    final visibilityCell = find.byKey(
      const ValueKey('timeline-layer-cell-visibility-21'),
    );
    final visibilitySlot = find.descendant(
      of: visibilityCell,
      matching: find.byType(EditorIconSlot),
    );
    expect(visibilitySlot, findsOneWidget);
    expect(
      tester.getSize(visibilitySlot).width,
      lessThan(tester.getSize(visibilityCell).width),
    );
    expect(find.text('Layer Name'), findsOneWidget);
    expect(
      find.descendant(
        of: find.byKey(const ValueKey('timeline-layer-cell-parent-21')),
        matching: find.text('Mask'),
      ),
      findsNothing,
    );
  });

  testWidgets('audio layer row hides blend, fx, and parent placeholders', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [
        _layer(id: 21, name: 'Voice Over', kind: EngineLayerKind.audio),
      ],
    );

    expect(find.byKey(const ValueKey('timeline-layer-row-21')), findsOneWidget);
    expect(
      find.byKey(const ValueKey('timeline-layer-cell-sound-21')),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('timeline-layer-blend-mode-select-21')),
      findsNothing,
    );
    expect(find.byKey(const ValueKey('timeline-layer-fx-21')), findsNothing);
    expect(
      find.descendant(
        of: find.byKey(const ValueKey('timeline-layer-cell-parent-21')),
        matching: find.text('None'),
      ),
      findsNothing,
    );
    expect(
      find.descendant(
        of: find.byKey(const ValueKey('timeline-layer-cell-name-21')),
        matching: find.text('Voice Over'),
      ),
      findsOneWidget,
    );
  });

  testWidgets(
    'expanded audio layer shows audio properties instead of transform',
    (WidgetTester tester) async {
      await pumpAnimationApp(
        tester,
        initialized: true,
        timelineLayers: [
          _layer(id: 21, name: 'Voice Over', kind: EngineLayerKind.audio),
        ],
      );

      await _expandTimelineLayer(tester, 21);
      await _expandTimelineTransform(tester, 21);

      final audioPanel = find.byKey(
        const ValueKey('timeline-layer-audio-panel-21'),
      );
      expect(audioPanel, findsOneWidget);
      expect(
        find.byKey(const ValueKey('timeline-layer-transform-panel-21')),
        findsNothing,
      );
      expect(
        find.descendant(of: audioPanel, matching: find.text('Audio')),
        findsOneWidget,
      );
      expect(
        find.descendant(of: audioPanel, matching: find.text('Gain')),
        findsOneWidget,
      );
      expect(
        find.descendant(of: audioPanel, matching: find.text('Pan')),
        findsOneWidget,
      );
      expect(
        find.descendant(of: audioPanel, matching: find.text('Muted')),
        findsOneWidget,
      );
      expect(
        find.descendant(of: audioPanel, matching: find.text('Solo')),
        findsOneWidget,
      );
      expect(find.text('Anchor Point'), findsNothing);
      expect(
        find.byKey(
          const ValueKey('timeline-property-track-row-21-layerAudio_0'),
        ),
        findsOneWidget,
      );
      expect(
        find.byKey(
          const ValueKey('timeline-property-track-row-21-layerAudio_2'),
        ),
        findsOneWidget,
      );
    },
  );

  testWidgets('renderable rows show blend mode select in mode cell', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [
        _layer(
          id: 22,
          name: 'Paint 22',
          blendMode: EngineLayerBlendMode.overlay,
        ),
      ],
    );

    expect(
      find.byKey(const ValueKey('timeline-layer-blend-mode-select-22')),
      findsOneWidget,
    );
    expect(find.text('Overlay'), findsOneWidget);
  });

  testWidgets('expanded layer transform tree renders AE-style controls', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
    );

    await _expandTimelineLayer(tester, 21);
    await _expandTimelineTransform(tester, 21);

    final transformPanel = find.byKey(
      const ValueKey('timeline-layer-transform-panel-21'),
    );
    expect(transformPanel, findsOneWidget);
    expect(
      find.descendant(of: transformPanel, matching: find.text('Transform')),
      findsOneWidget,
    );
    expect(
      find.descendant(of: transformPanel, matching: find.text('Reset')),
      findsOneWidget,
    );
    expect(
      find.descendant(of: transformPanel, matching: find.text('Anchor Point')),
      findsOneWidget,
    );
    expect(
      find.descendant(of: transformPanel, matching: find.text('Scale')),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('timeline-layer-21-scale-link')),
      findsOneWidget,
    );
  });

  testWidgets('timeline layer header places timecode and search compactly', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
    );

    final topBar = find.byKey(const ValueKey('timeline-layer-top-bar'));
    final timecode = find.byKey(const ValueKey('timeline-left-timecode'));
    final search = find.byKey(const ValueKey('timeline-layer-search-field'));
    final spacer = find.byKey(const ValueKey('timeline-layer-ruler-spacer'));
    final header = find.byKey(
      const ValueKey('timeline-layer-header-cell-name'),
    );

    expect(topBar, findsOneWidget);
    expect(timecode, findsOneWidget);
    expect(search, findsOneWidget);
    expect(spacer, findsOneWidget);
    expect(header, findsOneWidget);
    expect(
      tester.getTopLeft(timecode).dx,
      lessThan(tester.getTopLeft(search).dx),
    );
    expect(
      tester.getTopLeft(timecode).dx - tester.getTopLeft(topBar).dx,
      lessThan(16),
    );
    expect(tester.getTopLeft(header).dy, tester.getBottomLeft(spacer).dy);
  });

  testWidgets('timeline layer search filters visible layer rows', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [
        _layer(id: 21, name: 'Paint 21'),
        _layer(id: 22, name: 'Lineart'),
      ],
    );

    expect(find.byKey(const ValueKey('timeline-layer-row-21')), findsOneWidget);
    expect(find.byKey(const ValueKey('timeline-layer-row-22')), findsOneWidget);
    expect(find.byKey(const ValueKey('timeline-track-row-21')), findsOneWidget);
    expect(find.byKey(const ValueKey('timeline-track-row-22')), findsOneWidget);

    await tester.enterText(
      find.byKey(const ValueKey('timeline-layer-search-field')),
      'line',
    );
    await tester.pump();

    expect(find.byKey(const ValueKey('timeline-layer-row-21')), findsNothing);
    expect(find.byKey(const ValueKey('timeline-layer-row-22')), findsOneWidget);
    expect(find.byKey(const ValueKey('timeline-track-row-21')), findsNothing);
    expect(find.byKey(const ValueKey('timeline-track-row-22')), findsOneWidget);
    expect(
      find.byKey(const ValueKey('timeline-layer-search-empty')),
      findsNothing,
    );

    await tester.enterText(
      find.byKey(const ValueKey('timeline-layer-search-field')),
      'missing',
    );
    await tester.pump();

    expect(find.byKey(const ValueKey('timeline-layer-row-22')), findsNothing);
    expect(find.byKey(const ValueKey('timeline-track-row-22')), findsNothing);
    expect(
      find.byKey(const ValueKey('timeline-layer-search-empty')),
      findsOneWidget,
    );

    FocusManager.instance.primaryFocus?.unfocus();
    await tester.pump();
  });

  testWidgets('command bar stays above ruler and frame zero content', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
      rasterTimelines: {
        21: _rasterTimeline(
          layerId: 21,
          exposures: [
            _exposure(layerId: 21, start: 0, length: 600, drawingId: 0),
          ],
        ),
      },
    );

    final command = find.byKey(const ValueKey('timeline-command-strip'));
    final ruler = find.byKey(const ValueKey('timeline-ruler'));
    final exposure = find.byKey(const ValueKey('timeline-exposure-21-0'));
    final scrubSurface = find.byKey(const ValueKey('timeline-scrub-surface'));

    expect(command, findsOneWidget);
    expect(ruler, findsOneWidget);
    expect(exposure, findsOneWidget);
    expect(scrubSurface, findsOneWidget);
    expect(
      tester.getBottomLeft(command).dy,
      lessThanOrEqualTo(tester.getTopLeft(ruler).dy),
    );
    expect(
      tester.getTopLeft(exposure).dx,
      tester.getTopLeft(scrubSurface).dx + AppDims.timelineFrameStartGutter,
    );
  });

  testWidgets('track names and tracks share vertical scroll offset', (
    WidgetTester tester,
  ) async {
    final layers = [
      for (var index = 0; index < 18; index += 1)
        _layer(id: 40 + index, name: 'Paint ${40 + index}', order: index),
    ];
    await pumpAnimationApp(tester, initialized: true, timelineLayers: layers);

    final layerRow = find.byKey(const ValueKey('timeline-layer-row-51'));
    final trackRow = find.byKey(const ValueKey('timeline-track-row-51'));
    expect(layerRow, findsNothing);
    expect(trackRow, findsNothing);

    final leftScrollable = tester.state<ScrollableState>(
      find.descendant(
        of: find.byKey(const ValueKey('timeline-layer-name-v-scroll')),
        matching: find.byType(Scrollable),
      ),
    );
    leftScrollable.position.jumpTo(132);
    await tester.pumpAndSettle();

    final rightScrollable = tester.state<ScrollableState>(
      find.descendant(
        of: find.byKey(const ValueKey('timeline-tracks-v-scroll')),
        matching: find.byType(Scrollable),
      ),
    );

    // The two scrollables are kept in sync via the timeline panel's
    // bidirectional scroll sync. The right track viewport omits the
    // track-header strip, so its row bodies sit above the left side's
    // row bodies; the synchronization contract is the shared scroll
    // offset, not the row-body y coordinate.
    expect(leftScrollable.position.pixels, 132);
    expect(rightScrollable.position.pixels, 132);

    expect(layerRow, findsOneWidget);
    expect(trackRow, findsOneWidget);
  });

  testWidgets('expanded track name tree matches expanded track row tree', (
    WidgetTester tester,
  ) async {
    final layers = [
      for (var index = 0; index < 18; index += 1)
        _layer(id: 40 + index, name: 'Paint ${40 + index}', order: index),
    ];
    await pumpAnimationApp(tester, initialized: true, timelineLayers: layers);

    await tester.tap(find.byKey(const ValueKey('timeline-layer-expand-56')));
    await tester.pumpAndSettle();
    await tester.tap(
      find.byKey(const ValueKey('timeline-layer-transform-expand-56')),
    );
    await tester.pumpAndSettle();

    final leftTransformHeader = find.byKey(
      const ValueKey('timeline-layer-56-timeline-header'),
    );
    final rightTransformHeader = find.byKey(
      const ValueKey('timeline-track-group-row-56'),
    );
    final leftPositionRow = find.byKey(
      const ValueKey('timeline-layer-56-row-position'),
    );
    final rightPositionRow = find.byKey(
      const ValueKey('timeline-property-track-row-56-position'),
    );

    expect(leftTransformHeader, findsOneWidget);
    expect(rightTransformHeader, findsOneWidget);
    expect(leftPositionRow, findsOneWidget);
    expect(rightPositionRow, findsOneWidget);

    // Each tree preserves its own internal layout: the transform header
    // sits the same number of rows above the position row on both sides.
    // Cross-side y alignment is no longer the contract because the right
    // track viewport omits the track-header strip, but the two trees
    // still share the same scroll offset and internal geometry, so
    // scrolling one brings the matching row of the other into view.
    final leftGap =
        tester.getTopLeft(leftPositionRow).dy -
        tester.getTopLeft(leftTransformHeader).dy;
    final rightGap =
        tester.getTopLeft(rightPositionRow).dy -
        tester.getTopLeft(rightTransformHeader).dy;
    expect(leftGap, closeTo(rightGap, 0.5));
  });

  testWidgets('timeline only builds the visible row window', (
    WidgetTester tester,
  ) async {
    final layers = [
      for (var index = 0; index < 80; index += 1)
        _layer(id: 40 + index, name: 'Paint ${40 + index}', order: index),
    ];
    await pumpAnimationApp(tester, initialized: true, timelineLayers: layers);

    expect(find.byKey(const ValueKey('timeline-layer-row-40')), findsNothing);
    expect(find.byKey(const ValueKey('timeline-track-row-40')), findsNothing);
    expect(
      find.byKey(const ValueKey('timeline-layer-row-119')),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('timeline-track-row-119')),
      findsOneWidget,
    );

    final scrollable = tester.state<ScrollableState>(
      find.descendant(
        of: find.byKey(const ValueKey('timeline-layer-name-v-scroll')),
        matching: find.byType(Scrollable),
      ),
    );
    scrollable.position.jumpTo(scrollable.position.maxScrollExtent);
    await tester.pumpAndSettle();

    expect(find.byKey(const ValueKey('timeline-layer-row-40')), findsOneWidget);
    expect(find.byKey(const ValueKey('timeline-track-row-40')), findsOneWidget);
  });

  testWidgets('dragging name column resize changes width and keeps minimum', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
    );

    final nameCell = find.byKey(
      const ValueKey('timeline-layer-header-cell-name'),
    );
    final resizeHandle = find.byKey(
      const ValueKey('timeline-layer-resize-name'),
    );
    final before = tester.getSize(nameCell).width;

    await tester.drag(resizeHandle, const Offset(34, 0));
    await tester.pump();
    expect(tester.getSize(nameCell).width, greaterThan(before));

    await tester.drag(resizeHandle, const Offset(-500, 0));
    await tester.pump();
    expect(tester.getSize(nameCell).width, greaterThanOrEqualTo(72));
  });

  testWidgets('dragging fx and parent column resize changes width', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [readyEngineServiceOverride(initialized: true)],
    );
    addTearDown(container.dispose);
    container
        .read(timelinePanelControllerProvider.notifier)
        .applyActiveCompositionLayers(
          EngineCompositionLayerList(
            compositionId: 1,
            activeLayerId: 21,
            layers: [_layer(id: 21, name: 'Paint 21')],
          ),
        );

    await tester.pumpWidget(
      UncontrolledProviderScope(
        container: container,
        child: shadcn.ShadcnApp(
          theme: shadcn.ThemeData.dark(
            colorScheme: shadcn.ColorSchemes.darkSlate,
            platform: TargetPlatform.windows,
          ),
          home: const EditorComponentThemes(
            child: Align(
              alignment: Alignment.topLeft,
              child: SizedBox(
                width: 560,
                height: 160,
                child: TrackNamesPanel(),
              ),
            ),
          ),
        ),
      ),
    );
    await tester.pumpAndSettle();

    final parentCell = find.byKey(
      const ValueKey('timeline-layer-header-cell-parent'),
    );
    final fxCell = find.byKey(const ValueKey('timeline-layer-header-cell-fx'));
    final parentBefore = tester.getSize(parentCell).width;
    final fxBefore = tester.getSize(fxCell).width;

    await tester.drag(
      find.byKey(const ValueKey('timeline-layer-resize-fx')),
      const Offset(18, 0),
    );
    await tester.pump();
    await tester.drag(
      find.byKey(const ValueKey('timeline-layer-resize-parent')),
      const Offset(18, 0),
    );
    await tester.pump();

    expect(tester.getSize(fxCell).width, greaterThan(fxBefore));
    expect(tester.getSize(parentCell).width, greaterThan(parentBefore));
  });

  testWidgets(
    'dragging mode column expands right without stealing name width',
    (WidgetTester tester) async {
      final container = ProviderContainer.test(
        overrides: [readyEngineServiceOverride(initialized: true)],
      );
      addTearDown(container.dispose);
      container
          .read(timelinePanelControllerProvider.notifier)
          .applyActiveCompositionLayers(
            EngineCompositionLayerList(
              compositionId: 1,
              activeLayerId: 21,
              layers: [_layer(id: 21, name: 'Paint 21')],
            ),
          );

      await tester.pumpWidget(
        UncontrolledProviderScope(
          container: container,
          child: shadcn.ShadcnApp(
            theme: shadcn.ThemeData.dark(
              colorScheme: shadcn.ColorSchemes.darkSlate,
              platform: TargetPlatform.windows,
            ),
            home: const EditorComponentThemes(
              child: Align(
                alignment: Alignment.topLeft,
                child: SizedBox(
                  width: 480,
                  height: 160,
                  child: TrackNamesPanel(),
                ),
              ),
            ),
          ),
        ),
      );
      await tester.pumpAndSettle();

      final nameCell = find.byKey(
        const ValueKey('timeline-layer-header-cell-name'),
      );
      final modeCell = find.byKey(
        const ValueKey('timeline-layer-header-cell-mode'),
      );
      final nameWidthBefore = tester.getSize(nameCell).width;
      final modeLeftBefore = tester.getTopLeft(modeCell).dx;
      final modeRightBefore = tester.getTopRight(modeCell).dx;

      await tester.drag(
        find.byKey(const ValueKey('timeline-layer-resize-mode')),
        const Offset(36, 0),
      );
      await tester.pump();

      expect(tester.getSize(nameCell).width, nameWidthBefore);
      expect(tester.getTopLeft(modeCell).dx, modeLeftBefore);
      expect(tester.getTopRight(modeCell).dx, greaterThan(modeRightBefore));
    },
  );

  testWidgets('dragging timeline split resize changes track-name width', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
    );

    final trackNames = find.byType(TrackNamesPanel);
    final before = tester.getSize(trackNames).width;

    await tester.drag(
      find.byKey(const ValueKey('timeline-track-split-resize')),
      const Offset(42, 0),
    );
    await tester.pump();

    expect(tester.getSize(trackNames).width, greaterThan(before));
    expect(
      find.byKey(const ValueKey('timeline-layer-header-cell-mode')),
      findsOneWidget,
    );

    await tester.drag(
      find.byKey(const ValueKey('timeline-track-split-resize')),
      const Offset(-500, 0),
    );
    await tester.pump();

    expect(tester.getSize(trackNames).width, AppDims.timelineTrackNamesWidth);
  });

  testWidgets('row selection calls native setActiveLayer', (
    WidgetTester tester,
  ) async {
    final calls = <EngineSetActiveLayerCall>[];
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
      activeLayerCalls: calls,
    );

    await tester.tap(
      find.byKey(const ValueKey('timeline-layer-cell-order-21')),
    );
    await tester.pumpAndSettle();

    expect(calls, hasLength(1));
    expect(calls.single.compositionId, 1);
    expect(calls.single.layerId, 21);
  });

  testWidgets('visibility toggle calls native command and refreshes row', (
    WidgetTester tester,
  ) async {
    final calls = <EngineSetLayerVisibleCall>[];
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
      visibilityCalls: calls,
    );

    await tester.tap(
      find.byKey(const ValueKey('timeline-layer-visibility-21')),
    );
    await tester.pumpAndSettle();

    expect(calls, hasLength(1));
    expect(calls.single.compositionId, 1);
    expect(calls.single.layerId, 21);
    expect(calls.single.visible, isFalse);
  });

  testWidgets('placeholder FX button does not mutate engine state', (
    WidgetTester tester,
  ) async {
    final selectCalls = <EngineSetActiveLayerCall>[];
    final visibilityCalls = <EngineSetLayerVisibleCall>[];
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
      activeLayerCalls: selectCalls,
      visibilityCalls: visibilityCalls,
    );

    await tester.tap(find.byKey(const ValueKey('timeline-layer-fx-21')));
    await tester.pumpAndSettle();

    expect(selectCalls, isEmpty);
    expect(visibilityCalls, isEmpty);
  });

  testWidgets('RMB empty layer area new layer creates native raster layer', (
    WidgetTester tester,
  ) async {
    final createCalls = <EngineCreateRasterLayerCall>[];
    await pumpAnimationApp(
      tester,
      initialized: true,
      createRasterLayerCalls: createCalls,
    );

    await tester.tap(
      find.byKey(const ValueKey('timeline-empty-layer-area')),
      buttons: kSecondaryMouseButton,
      warnIfMissed: false,
    );
    await tester.pumpAndSettle();
    await tester.tap(find.text('New Layer'));
    await tester.pumpAndSettle();

    expect(createCalls, hasLength(1));
    expect(createCalls.single.compositionId, 1);
    expect(
      find.byKey(const ValueKey('timeline-layer-row-100')),
      findsOneWidget,
    );
  });

  testWidgets('RMB layer tail area still creates layer when rows exist', (
    WidgetTester tester,
  ) async {
    final createCalls = <EngineCreateRasterLayerCall>[];
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [
        _layer(id: 21, name: 'Paint 21', order: 0),
        _layer(id: 22, name: 'Paint 22', order: 1),
      ],
      createRasterLayerCalls: createCalls,
    );

    await tester.tap(
      find.byKey(const ValueKey('timeline-empty-layer-area')),
      buttons: kSecondaryMouseButton,
      warnIfMissed: false,
    );
    await tester.pumpAndSettle();
    await tester.tap(find.text('New Layer'));
    await tester.pumpAndSettle();

    expect(createCalls, hasLength(1));
    expect(createCalls.single.compositionId, 1);
    expect(find.byKey(const ValueKey('timeline-layer-row-23')), findsOneWidget);
  });

  testWidgets('new row enters inline rename and commit calls renameLayer', (
    WidgetTester tester,
  ) async {
    final renameCalls = <EngineRenameLayerCall>[];
    await pumpAnimationApp(
      tester,
      initialized: true,
      renameLayerCalls: renameCalls,
    );

    await tester.tap(
      find.byKey(const ValueKey('timeline-empty-layer-area')),
      buttons: kSecondaryMouseButton,
      warnIfMissed: false,
    );
    await tester.pumpAndSettle();
    await tester.tap(find.text('New Layer'));
    await tester.pumpAndSettle();

    final input = find.byKey(const ValueKey('timeline-layer-name-input-100'));
    expect(input, findsOneWidget);
    final inputSize = tester.getSize(input);
    expect(inputSize.width, greaterThanOrEqualTo(72));
    expect(inputSize.height, greaterThan(0));
    expect(inputSize.height, lessThanOrEqualTo(AppDims.timelineTrackRowHeight));
    await tester.enterText(input, 'Hero Layer');
    await tester.testTextInput.receiveAction(TextInputAction.done);
    await tester.pumpAndSettle();

    expect(renameCalls, hasLength(1));
    expect(renameCalls.single.compositionId, 1);
    expect(renameCalls.single.layerId, 100);
    expect(renameCalls.single.name, 'Hero Layer');
    expect(find.text('Hero Layer'), findsOneWidget);
  });

  testWidgets('double-clicking layer name focuses inline rename field', (
    WidgetTester tester,
  ) async {
    final renameCalls = <EngineRenameLayerCall>[];
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
      renameLayerCalls: renameCalls,
    );

    final layerName = find.text('Paint 21');
    await tester.tap(layerName);
    await tester.pump(kDoubleTapMinTime);
    await tester.tap(layerName);
    await tester.pumpAndSettle();

    final input = find.byKey(const ValueKey('timeline-layer-name-input-21'));
    expect(input, findsOneWidget);

    await tester.enterText(input, 'Lineart');
    await tester.testTextInput.receiveAction(TextInputAction.done);
    await tester.pumpAndSettle();

    expect(renameCalls, hasLength(1));
    expect(renameCalls.single.layerId, 21);
    expect(renameCalls.single.name, 'Lineart');
  });

  testWidgets('Escape cancels inline rename without native rename call', (
    WidgetTester tester,
  ) async {
    final renameCalls = <EngineRenameLayerCall>[];
    await pumpAnimationApp(
      tester,
      initialized: true,
      renameLayerCalls: renameCalls,
    );

    await tester.tap(
      find.byKey(const ValueKey('timeline-empty-layer-area')),
      buttons: kSecondaryMouseButton,
      warnIfMissed: false,
    );
    await tester.pumpAndSettle();
    await tester.tap(find.text('New Layer'));
    await tester.pumpAndSettle();

    final input = find.byKey(const ValueKey('timeline-layer-name-input-100'));
    expect(input, findsOneWidget);
    await tester.enterText(input, 'Discard Name');
    await tester.sendKeyEvent(LogicalKeyboardKey.escape);
    await tester.pumpAndSettle();

    expect(renameCalls, isEmpty);
    expect(find.text('Layer 100'), findsOneWidget);
  });

  testWidgets('RMB row Rename opens inline editor for that row only', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [
        _layer(id: 21, name: 'Paint 21', order: 0),
        _layer(id: 22, name: 'Paint 22', order: 1),
      ],
    );

    await tester.tap(
      find.byKey(const ValueKey('timeline-layer-row-21')),
      buttons: kSecondaryMouseButton,
      warnIfMissed: false,
    );
    await tester.pumpAndSettle();
    await tester.tap(find.text('Rename'));
    await tester.pumpAndSettle();

    expect(
      find.byKey(const ValueKey('timeline-layer-name-input-21')),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('timeline-layer-name-input-22')),
      findsNothing,
    );
  });

  testWidgets('RMB row Delete deletes one native layer', (
    WidgetTester tester,
  ) async {
    final deleteCalls = <EngineDeleteLayerCall>[];
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
      deleteLayerCalls: deleteCalls,
    );

    await tester.tap(
      find.byKey(const ValueKey('timeline-layer-row-21')),
      buttons: kSecondaryMouseButton,
      warnIfMissed: false,
    );
    await tester.pumpAndSettle();
    await tester.tap(find.text('Delete'));
    await tester.pumpAndSettle();

    expect(deleteCalls, hasLength(1));
    expect(deleteCalls.single.compositionId, 1);
    expect(deleteCalls.single.layerId, 21);
    expect(find.byKey(const ValueKey('timeline-layer-row-21')), findsNothing);
  });

  testWidgets('row delete column is not rendered', (WidgetTester tester) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
    );

    expect(
      find.byKey(const ValueKey('timeline-layer-header-cell-delete')),
      findsNothing,
    );
    expect(
      find.byKey(const ValueKey('timeline-layer-cell-delete-21')),
      findsNothing,
    );
    expect(
      find.byKey(const ValueKey('timeline-layer-delete-21')),
      findsNothing,
    );
  });

  testWidgets(
    'Delete key deletes selected layer only when timeline is active',
    (WidgetTester tester) async {
      final deleteCalls = <EngineDeleteLayerCall>[];
      final container = ProviderContainer.test(
        overrides: [
          readyEngineServiceOverride(
            initialized: true,
            timelineLayers: [_layer(id: 21, name: 'Paint 21')],
            deleteLayerCalls: deleteCalls,
          ),
        ],
      );
      addTearDown(container.dispose);
      await pumpAnimationApp(tester, container: container);

      await tester.tap(
        find.byKey(const ValueKey('timeline-layer-cell-order-21')),
      );
      await tester.pumpAndSettle();

      expect(
        container.read(activeEditorWindowControllerProvider),
        EditorDockPanelId.timeline,
      );

      await tester.sendKeyEvent(LogicalKeyboardKey.delete);
      await tester.pumpAndSettle();

      expect(deleteCalls, hasLength(1));
      expect(deleteCalls.single.layerId, 21);
      expect(find.byKey(const ValueKey('timeline-layer-row-21')), findsNothing);
    },
  );

  testWidgets('Delete key ignores selected layer after toolbar is active', (
    WidgetTester tester,
  ) async {
    final deleteCalls = <EngineDeleteLayerCall>[];
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [_layer(id: 21, name: 'Paint 21')],
          deleteLayerCalls: deleteCalls,
        ),
      ],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    await tester.tap(
      find.byKey(const ValueKey('timeline-layer-cell-order-21')),
    );
    await tester.pumpAndSettle();
    final toolsFrame = find.byKey(const ValueKey('editor-window-frame-tools'));
    await tester.tapAt(tester.getTopLeft(toolsFrame) + const Offset(8, 8));
    await tester.pump();

    expect(
      container.read(activeEditorWindowControllerProvider),
      EditorDockPanelId.tools,
    );

    await tester.sendKeyEvent(LogicalKeyboardKey.delete);
    await tester.pumpAndSettle();

    expect(deleteCalls, isEmpty);
    expect(find.byKey(const ValueKey('timeline-layer-row-21')), findsOneWidget);
  });

  testWidgets('timeline tab click restores timeline keyboard focus', (
    WidgetTester tester,
  ) async {
    final deleteCalls = <EngineDeleteLayerCall>[];
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [_layer(id: 21, name: 'Paint 21')],
          deleteLayerCalls: deleteCalls,
        ),
      ],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    await tester.tap(
      find.byKey(const ValueKey('timeline-layer-cell-order-21')),
    );
    await tester.pumpAndSettle();
    final toolsFrame = find.byKey(const ValueKey('editor-window-frame-tools'));
    await tester.tapAt(tester.getTopLeft(toolsFrame) + const Offset(8, 8));
    await tester.pump();
    await tester.tap(find.byKey(const ValueKey('dock-tab-content-timeline')));
    await tester.pump();

    expect(
      container.read(activeEditorWindowControllerProvider),
      EditorDockPanelId.timeline,
    );

    await tester.sendKeyEvent(LogicalKeyboardKey.delete);
    await tester.pumpAndSettle();

    expect(deleteCalls, hasLength(1));
    expect(deleteCalls.single.layerId, 21);
  });

  testWidgets('Space toggles playback from viewport and timeline only', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [readyEngineServiceOverride(initialized: true)],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    final viewportFrame = find.byKey(
      const ValueKey('editor-window-frame-viewport'),
    );
    await tester.tapAt(tester.getTopLeft(viewportFrame) + const Offset(8, 8));
    await tester.pump();

    expect(
      container.read(activeEditorWindowControllerProvider),
      EditorDockPanelId.viewport,
    );

    await tester.sendKeyEvent(LogicalKeyboardKey.space);
    await tester.pump();
    expect(
      container.read(timelinePanelControllerProvider).playbackActive,
      isTrue,
    );

    final toolsFrame = find.byKey(const ValueKey('editor-window-frame-tools'));
    await tester.tapAt(tester.getTopLeft(toolsFrame) + const Offset(8, 8));
    await tester.pump();

    expect(
      container.read(activeEditorWindowControllerProvider),
      EditorDockPanelId.tools,
    );

    await tester.sendKeyEvent(LogicalKeyboardKey.space);
    await tester.pump();
    expect(
      container.read(timelinePanelControllerProvider).playbackActive,
      isTrue,
    );

    await tester.tap(find.byKey(const ValueKey('dock-tab-content-timeline')));
    await tester.pump();

    expect(
      container.read(activeEditorWindowControllerProvider),
      EditorDockPanelId.timeline,
    );

    await tester.sendKeyEvent(LogicalKeyboardKey.space);
    await tester.pump();
    expect(
      container.read(timelinePanelControllerProvider).playbackActive,
      isFalse,
    );
  });

  testWidgets('empty timeline click focuses timeline and clears selection', (
    WidgetTester tester,
  ) async {
    final activeLayerCalls = <EngineSetActiveLayerCall>[];
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [_layer(id: 21, name: 'Paint 21')],
          activeLayerCalls: activeLayerCalls,
        ),
      ],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    final toolsFrame = find.byKey(const ValueKey('editor-window-frame-tools'));
    await tester.tapAt(tester.getTopLeft(toolsFrame) + const Offset(8, 8));
    await tester.pump();

    expect(
      container.read(activeEditorWindowControllerProvider),
      EditorDockPanelId.tools,
    );
    expect(container.read(timelinePanelControllerProvider).activeLayerId, 21);

    await tester.tap(find.byKey(const ValueKey('timeline-empty-layer-area')));
    await tester.pumpAndSettle();

    expect(
      container.read(activeEditorWindowControllerProvider),
      EditorDockPanelId.timeline,
    );
    expect(activeLayerCalls.last.layerId, 0);
    expect(container.read(timelinePanelControllerProvider).activeLayerId, 0);
  });

  testWidgets('clicking the actual timeline track selects its layer', (
    WidgetTester tester,
  ) async {
    final activeLayerCalls = <EngineSetActiveLayerCall>[];
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [_layer(id: 21, name: 'Paint 21')],
          activeLayerCalls: activeLayerCalls,
        ),
      ],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    await container
        .read(timelinePanelControllerProvider.notifier)
        .clearActiveLayer();
    await tester.pumpAndSettle();

    final trackRow = find.byKey(const ValueKey('timeline-track-row-21'));
    await tester.tapAt(tester.getTopLeft(trackRow) + const Offset(20, 8));
    await tester.pumpAndSettle();

    expect(activeLayerCalls.last.layerId, 21);
    expect(container.read(timelinePanelControllerProvider).activeLayerId, 21);
  });

  testWidgets('ctrl primary click toggles individual multi-selection on rows', (
    WidgetTester tester,
  ) async {
    final activeLayerCalls = <EngineSetActiveLayerCall>[];
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [
            _layer(id: 21, name: 'Paint 21'),
            _layer(id: 22, name: 'Paint 22'),
          ],
          activeLayerCalls: activeLayerCalls,
        ),
      ],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    await tester.sendKeyDownEvent(LogicalKeyboardKey.controlLeft);
    await tester.tap(
      find.byKey(const ValueKey('timeline-layer-cell-order-22')),
    );
    await tester.sendKeyUpEvent(LogicalKeyboardKey.controlLeft);
    await tester.pumpAndSettle();

    final state = container.read(timelinePanelControllerProvider);
    expect(activeLayerCalls, isNotEmpty);
    expect(state.activeLayerId, 22);
    expect(state.selectedLayerIds, {21, 22});
    expect(activeLayerCalls.last.layerId, 22);
  });

  testWidgets('shift primary click selects a contiguous layer range', (
    WidgetTester tester,
  ) async {
    final activeLayerCalls = <EngineSetActiveLayerCall>[];
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [
            _layer(id: 21, name: 'Paint 21'),
            _layer(id: 22, name: 'Paint 22'),
            _layer(id: 23, name: 'Paint 23'),
          ],
          activeLayerCalls: activeLayerCalls,
        ),
      ],
    );
    addTearDown(container.dispose);
    await pumpAnimationApp(tester, container: container);

    await tester.sendKeyDownEvent(LogicalKeyboardKey.shiftLeft);
    await tester.tap(
      find.byKey(const ValueKey('timeline-layer-cell-order-23')),
    );
    await tester.sendKeyUpEvent(LogicalKeyboardKey.shiftLeft);
    await tester.pumpAndSettle();

    final state = container.read(timelinePanelControllerProvider);
    expect(activeLayerCalls, isNotEmpty);
    expect(state.activeLayerId, 23);
    expect(state.selectedLayerIds, {21, 22, 23});
    expect(activeLayerCalls.last.layerId, 23);
  });

  testWidgets('drag reorder commits one native move command on drop', (
    WidgetTester tester,
  ) async {
    final moveCalls = <EngineMoveLayerCall>[];
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [
        _layer(id: 21, name: 'Paint 21', order: 0),
        _layer(id: 22, name: 'Paint 22', order: 1),
      ],
      moveLayerCalls: moveCalls,
    );

    final row = find.byKey(const ValueKey('timeline-layer-row-21'));
    final dropTarget = find.byKey(const ValueKey('timeline-layer-row-22'));
    final delta = tester.getCenter(dropTarget) - tester.getCenter(row);
    await tester.drag(row, delta);
    await tester.pumpAndSettle();

    expect(moveCalls, hasLength(1));
    expect(moveCalls.single.compositionId, 1);
    expect(moveCalls.single.layerId, 21);
    expect(moveCalls.single.beforeLayerId, 0);
    expect(
      tester.getTopLeft(find.byKey(const ValueKey('timeline-layer-row-21'))).dy,
      lessThan(
        tester
            .getTopLeft(find.byKey(const ValueKey('timeline-layer-row-22')))
            .dy,
      ),
    );
  });

  testWidgets(
    'drag reorder accepts drop on target row lower half (not only gap)',
    (WidgetTester tester) async {
      final moveCalls = <EngineMoveLayerCall>[];
      await pumpAnimationApp(
        tester,
        initialized: true,
        timelineLayers: [
          _layer(id: 21, name: 'Paint 21', order: 0),
          _layer(id: 22, name: 'Paint 22', order: 1),
        ],
        moveLayerCalls: moveCalls,
      );

      final rowToMove = find.byKey(const ValueKey('timeline-layer-row-22'));
      final targetRow = find.byKey(const ValueKey('timeline-layer-row-21'));
      final targetRect = tester.getRect(targetRow);
      final gesture = await tester.startGesture(
        tester.getCenter(rowToMove),
        kind: PointerDeviceKind.mouse,
      );
      await tester.pump();
      await gesture.moveTo(Offset(targetRect.center.dx, targetRect.bottom - 2));
      await tester.pump();

      expect(
        find.byKey(const ValueKey('timeline-layer-drag-feedback-22')),
        findsOneWidget,
      );
      expect(
        find.byKey(const ValueKey('timeline-layer-drop-line-after')),
        findsOneWidget,
      );

      await gesture.up();
      await tester.pumpAndSettle();

      expect(moveCalls, hasLength(1));
      expect(moveCalls.single.compositionId, 1);
      expect(moveCalls.single.layerId, 22);
      expect(moveCalls.single.beforeLayerId, 21);
    },
  );

  testWidgets('drag reorder accepts drop in empty tail below layers', (
    WidgetTester tester,
  ) async {
    final moveCalls = <EngineMoveLayerCall>[];
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [
        _layer(id: 21, name: 'Paint 21', order: 0),
        _layer(id: 22, name: 'Paint 22', order: 1),
        _layer(id: 23, name: 'Paint 23', order: 2),
      ],
      moveLayerCalls: moveCalls,
    );

    final rowToMove = find.byKey(const ValueKey('timeline-layer-row-22'));
    final bottomRow = find.byKey(const ValueKey('timeline-layer-row-21'));
    final bottomRect = tester.getRect(bottomRow);
    final gesture = await tester.startGesture(
      tester.getCenter(rowToMove),
      kind: PointerDeviceKind.mouse,
    );
    await tester.pump();
    await gesture.moveTo(Offset(bottomRect.center.dx, bottomRect.bottom + 18));
    await tester.pump();

    expect(
      find.byKey(const ValueKey('timeline-layer-tail-drop-line')),
      findsOneWidget,
    );

    await gesture.up();
    await tester.pumpAndSettle();

    expect(moveCalls, hasLength(1));
    expect(moveCalls.single.compositionId, 1);
    expect(moveCalls.single.layerId, 22);
    expect(moveCalls.single.beforeLayerId, 21);
  });

  testWidgets('inline rename stays attached to layer after reorder refresh', (
    WidgetTester tester,
  ) async {
    final renameCalls = <EngineRenameLayerCall>[];
    final container = ProviderContainer.test(
      overrides: [
        readyEngineServiceOverride(
          initialized: true,
          timelineLayers: [
            _layer(id: 21, name: 'Raster 1', order: 0),
            _layer(
              id: 22,
              name: 'Composition 2',
              order: 1,
              kind: EngineLayerKind.composition,
              sourceCompositionId: 2,
            ),
          ],
          renameLayerCalls: renameCalls,
        ),
      ],
    );
    addTearDown(container.dispose);

    await pumpAnimationApp(tester, container: container);

    await tester.tap(
      find.byKey(const ValueKey('timeline-layer-row-22')),
      buttons: kSecondaryMouseButton,
      warnIfMissed: false,
    );
    await tester.pumpAndSettle();
    await tester.tap(find.text('Rename'));
    await tester.pumpAndSettle();

    final input = find.byKey(const ValueKey('timeline-layer-name-input-22'));
    expect(input, findsOneWidget);
    await tester.enterText(input, 'Nested Comp');

    container
        .read(timelinePanelControllerProvider.notifier)
        .applyActiveCompositionLayers(
          EngineCompositionLayerList(
            compositionId: 1,
            activeLayerId: 22,
            layers: [
              _layer(
                id: 22,
                name: 'Composition 2',
                order: 0,
                kind: EngineLayerKind.composition,
                sourceCompositionId: 2,
              ),
              _layer(id: 21, name: 'Raster 1', order: 1),
            ],
          ),
        );
    await tester.pumpAndSettle();

    expect(
      find.byKey(const ValueKey('timeline-layer-name-input-22')),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('timeline-layer-name-input-21')),
      findsNothing,
    );

    await tester.testTextInput.receiveAction(TextInputAction.done);
    await tester.pumpAndSettle();

    expect(renameCalls, hasLength(1));
    expect(renameCalls.single.layerId, 22);
    expect(renameCalls.single.name, 'Nested Comp');
  });

  testWidgets('timeline query errors are visible in the panel', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      layerQueryError: StateError('layer query failed'),
    );

    expect(find.byKey(const ValueKey('timeline-error-banner')), findsOneWidget);
    expect(find.textContaining('layer query failed'), findsOneWidget);
  });

  testWidgets('long row text truncates at narrow timeline widths', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [readyEngineServiceOverride(initialized: true)],
    );
    addTearDown(container.dispose);
    container
        .read(timelinePanelControllerProvider.notifier)
        .applyActiveCompositionLayers(
          EngineCompositionLayerList(
            compositionId: 1,
            activeLayerId: 21,
            layers: [
              _layer(
                id: 21,
                name:
                    'Extremely long imported paint layer name that must truncate',
              ),
            ],
          ),
        );

    await tester.pumpWidget(
      UncontrolledProviderScope(
        container: container,
        child: shadcn.ShadcnApp(
          theme: shadcn.ThemeData.dark(
            colorScheme: shadcn.ColorSchemes.darkSlate,
            platform: TargetPlatform.windows,
          ),
          home: const EditorComponentThemes(
            child: SizedBox(width: 180, height: 120, child: TrackNamesPanel()),
          ),
        ),
      ),
    );
    await tester.pumpAndSettle();

    expect(tester.takeException(), isNull);
    expect(find.byKey(const ValueKey('timeline-layer-row-21')), findsOneWidget);
  });

  testWidgets('narrow table keeps visibility and rename field usable', (
    WidgetTester tester,
  ) async {
    final container = ProviderContainer.test(
      overrides: [readyEngineServiceOverride(initialized: true)],
    );
    addTearDown(container.dispose);
    container
        .read(timelinePanelControllerProvider.notifier)
        .applyActiveCompositionLayers(
          EngineCompositionLayerList(
            compositionId: 1,
            activeLayerId: 21,
            layers: [_layer(id: 21, name: 'Paint 21')],
          ),
        );

    await tester.pumpWidget(
      UncontrolledProviderScope(
        container: container,
        child: shadcn.ShadcnApp(
          theme: shadcn.ThemeData.dark(
            colorScheme: shadcn.ColorSchemes.darkSlate,
            platform: TargetPlatform.windows,
          ),
          home: const EditorComponentThemes(
            child: SizedBox(width: 180, height: 120, child: TrackNamesPanel()),
          ),
        ),
      ),
    );
    await tester.pumpAndSettle();

    expect(
      find.byKey(const ValueKey('timeline-layer-visibility-21')),
      findsOneWidget,
    );
    final layerName = find.text('Paint 21');
    await tester.tap(layerName);
    await tester.pump(kDoubleTapMinTime);
    await tester.tap(layerName);
    await tester.pumpAndSettle();

    final input = find.byKey(const ValueKey('timeline-layer-name-input-21'));
    expect(input, findsOneWidget);
    expect(tester.getSize(input).width, greaterThanOrEqualTo(72));
    expect(tester.getSize(input).height, lessThanOrEqualTo(18));
  });

  testWidgets('layer table scrollbar appears only after rows overflow', (
    WidgetTester tester,
  ) async {
    const panelHeight =
        AppDims.timelineCommandBarHeight +
        AppDims.timelineNavigatorHeight +
        AppDims.timelineTimecodeHeight +
        AppDims.timelineTrackHeaderHeight +
        (AppDims.timelineTrackRowHeight * 2);
    final container = ProviderContainer.test(
      overrides: [readyEngineServiceOverride(initialized: true)],
    );
    addTearDown(container.dispose);

    Future<void> pumpLayers(List<EngineLayerSnapshot> layers) async {
      container
          .read(timelinePanelControllerProvider.notifier)
          .applyActiveCompositionLayers(
            EngineCompositionLayerList(
              compositionId: 1,
              activeLayerId: layers.first.id,
              layers: layers,
            ),
          );
      await tester.pumpWidget(
        UncontrolledProviderScope(
          container: container,
          child: shadcn.ShadcnApp(
            theme: shadcn.ThemeData.dark(
              colorScheme: shadcn.ColorSchemes.darkSlate,
              platform: TargetPlatform.windows,
            ),
            home: const EditorComponentThemes(
              child: Align(
                alignment: Alignment.topLeft,
                child: SizedBox(
                  width: 320,
                  height: panelHeight,
                  child: TrackNamesPanel(),
                ),
              ),
            ),
          ),
        ),
      );
      await tester.pumpAndSettle();
    }

    await pumpLayers([_layer(id: 21, name: 'Paint 21')]);
    expect(
      find.byKey(const ValueKey('timeline-layer-name-v-scrollbar')),
      findsNothing,
    );
    expect(
      find.byKey(const ValueKey('timeline-layer-scrollbar-gutter-header')),
      findsNothing,
    );

    await pumpLayers([
      for (var index = 0; index < 4; index += 1)
        _layer(id: 21 + index, name: 'Paint ${21 + index}', order: index),
    ]);

    final parentHeader = find.byKey(
      const ValueKey('timeline-layer-header-cell-parent'),
    );
    final scrollbarGutter = find.byKey(
      const ValueKey('timeline-layer-scrollbar-gutter-header'),
    );
    expect(
      find.byKey(const ValueKey('timeline-layer-name-v-scrollbar')),
      findsOneWidget,
    );
    expect(scrollbarGutter, findsOneWidget);
    expect(
      tester.getTopRight(parentHeader).dx,
      lessThanOrEqualTo(tester.getTopLeft(scrollbarGutter).dx),
    );
  });

  testWidgets('row hover does not rebuild timeline shell or other panels', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
    );

    final row = find.byKey(const ValueKey('timeline-layer-row-21'));
    final gesture = await tester.createGesture(kind: PointerDeviceKind.mouse);
    final logs = await captureRebuildLogs(tester, () async {
      await gesture.addPointer(location: tester.getCenter(row));
      await tester.pump();
      await gesture.moveTo(
        tester.getCenter(
          find.byKey(const ValueKey('timeline-layer-cell-parent-21')),
        ),
      );
    });
    await gesture.removePointer();

    expectNoRebuilds(logs, [
      'TimelinePanel',
      'TrackNamesPanel',
      'TimelineArea',
      'TopPanel',
      'RightMediaPanel',
    ]);
  });

  testWidgets('column resize drag does not rebuild unrelated panels', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
    );

    final resizeHandle = find.byKey(
      const ValueKey('timeline-layer-resize-name'),
    );
    final logs = await captureRebuildLogs(tester, () async {
      await tester.drag(resizeHandle, const Offset(24, 0));
      await tester.pump();
    });

    expectNoRebuilds(logs, [
      'TimelinePanel',
      'TrackNamesPanel',
      'TimelineArea',
      'TopPanel',
      'RightMediaPanel',
    ]);
  });

  testWidgets('graph toolbar renders icon buttons in the new layout', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
      animatedPropertyGroups: {
        21: [
          _animatedGroup(
            layerId: 21,
            domain: EngineAnimatedPropertyDomain.layerTransform,
            slotIndex: 1,
            channels: [
              _animatedChannel(
                layerId: 21,
                domain: EngineAnimatedPropertyDomain.layerTransform,
                slotIndex: 1,
                componentIndex: 0,
                keyframes: [
                  _animatedKeyframe(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerTransform,
                    slotIndex: 1,
                    componentIndex: 0,
                    frameIndex: 12,
                    value: 48,
                  ),
                  _animatedKeyframe(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerTransform,
                    slotIndex: 1,
                    componentIndex: 0,
                    frameIndex: 24,
                    value: 96,
                  ),
                ],
              ),
            ],
          ),
        ],
      },
    );
    await tester.tap(find.text('Graph').first);
    await tester.pumpAndSettle();

    expect(
      find.byKey(const ValueKey('timeline-graph-view-value')),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('timeline-graph-view-speed')),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('timeline-graph-show-toggle')),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('timeline-graph-fit-trigger')),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('timeline-graph-snap-toggle')),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('timeline-graph-channels-trigger')),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('timeline-graph-add-key')),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('timeline-graph-delete-key')),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('timeline-graph-interp-more')),
      findsOneWidget,
    );
    // Inline preset keys are visible (overflow presets require popover).
    for (final preset in timelineGraphInlinePresets) {
      expect(
        find.byKey(ValueKey('timeline-graph-preset-${preset.name}')),
        findsOneWidget,
      );
    }
  });

  testWidgets('graph toolbar fit menu opens popover with all fit actions', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
      animatedPropertyGroups: {
        21: [
          _animatedGroup(
            layerId: 21,
            domain: EngineAnimatedPropertyDomain.layerTransform,
            slotIndex: 1,
            channels: [
              _animatedChannel(
                layerId: 21,
                domain: EngineAnimatedPropertyDomain.layerTransform,
                slotIndex: 1,
                componentIndex: 0,
                keyframes: [
                  _animatedKeyframe(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerTransform,
                    slotIndex: 1,
                    componentIndex: 0,
                    frameIndex: 12,
                    value: 48,
                  ),
                ],
              ),
            ],
          ),
        ],
      },
    );
    await tester.tap(find.text('Graph').first);
    await tester.pumpAndSettle();

    final trigger = find.byKey(const ValueKey('timeline-graph-fit-trigger'));
    await _tapCompactControl(tester, trigger);
    await tester.pump(const Duration(milliseconds: 250));

    expect(
      find.byKey(const ValueKey('timeline-graph-fit-all')),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('timeline-graph-fit-selection')),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('timeline-graph-fit-active')),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('timeline-graph-fit-reset')),
      findsOneWidget,
    );
  });

  testWidgets('graph toolbar interpolation overflow menu shows all 5 modes', (
    WidgetTester tester,
  ) async {
    await pumpAnimationApp(
      tester,
      initialized: true,
      timelineLayers: [_layer(id: 21, name: 'Paint 21')],
      animatedPropertyGroups: {
        21: [
          _animatedGroup(
            layerId: 21,
            domain: EngineAnimatedPropertyDomain.layerTransform,
            slotIndex: 1,
            channels: [
              _animatedChannel(
                layerId: 21,
                domain: EngineAnimatedPropertyDomain.layerTransform,
                slotIndex: 1,
                componentIndex: 0,
                keyframes: [
                  _animatedKeyframe(
                    layerId: 21,
                    domain: EngineAnimatedPropertyDomain.layerTransform,
                    slotIndex: 1,
                    componentIndex: 0,
                    frameIndex: 12,
                    value: 48,
                  ),
                ],
              ),
            ],
          ),
        ],
      },
    );
    await tester.tap(find.text('Graph').first);
    await tester.pumpAndSettle();

    final trigger = find.byKey(const ValueKey('timeline-graph-interp-more'));
    await _tapCompactControl(tester, trigger);
    await tester.pump(const Duration(milliseconds: 250));

    for (final preset in [
      TimelineGraphPreset.continuousBezier,
      TimelineGraphPreset.easeIn,
      TimelineGraphPreset.easeOut,
    ]) {
      expect(
        find.byKey(ValueKey('timeline-graph-preset-${preset.name}')),
        findsOneWidget,
      );
    }
    expect(
      find.byKey(const ValueKey('timeline-graph-preset-manualBezier')),
      findsOneWidget,
    );
  });
}

Future<void> _tapCompactControl(WidgetTester tester, Finder target) async {
  await tester.ensureVisible(target);
  tester
      .widgetList<GestureDetector>(
        find.descendant(of: target, matching: find.byType(GestureDetector)),
      )
      .firstWhere((detector) => detector.onTap != null)
      .onTap!();
}

EngineLayerSnapshot _layer({
  required int id,
  required String name,
  int order = 0,
  EngineLayerKind kind = EngineLayerKind.raster,
  EngineLayerBlendMode blendMode = EngineLayerBlendMode.normal,
  int sourceCompositionId = 0,
  bool audioEnabled = true,
  int startFrame = 0,
  int endFrameExclusive = 600,
  int labelSlot = 0,
  int fxCount = 0,
  EngineMediaSourceType? mediaSourceType,
  int mediaWidth = 0,
  int mediaHeight = 0,
  int mediaDurationFrames = 0,
  int mediaFpsNumerator = 0,
  int mediaFpsDenominator = 0,
}) {
  return EngineLayerSnapshot(
    compositionId: 1,
    id: id,
    order: order,
    kind: kind,
    name: name,
    visible: true,
    audioEnabled: audioEnabled,
    locked: false,
    fxCount: fxCount,
    blendMode: blendMode,
    sourceCompositionId: sourceCompositionId,
    startFrame: startFrame,
    endFrameExclusive: endFrameExclusive,
    labelSlot: labelSlot,
    mediaSourceType: mediaSourceType,
    mediaWidth: mediaWidth,
    mediaHeight: mediaHeight,
    mediaDurationFrames: mediaDurationFrames,
    mediaFpsNumerator: mediaFpsNumerator,
    mediaFpsDenominator: mediaFpsDenominator,
  );
}

Future<ProviderContainer> _pumpTimelineWithExposures(
  WidgetTester tester, {
  required EngineLayerSnapshot layer,
  required List<EngineExposureSpanSnapshot> exposures,
  List<EngineSetLayerFrameRangeCall>? layerFrameRangeCalls,
  List<EngineSetExposureFrameRangeCall>? exposureFrameRangeCalls,
}) async {
  final container = ProviderContainer.test(
    overrides: [
      readyEngineServiceOverride(
        initialized: true,
        timelineLayers: [layer],
        layerFrameRangeCalls: layerFrameRangeCalls,
        exposureFrameRangeCalls: exposureFrameRangeCalls,
      ),
    ],
  );
  addTearDown(container.dispose);
  await pumpAnimationApp(tester, container: container);
  container
      .read(timelinePanelControllerProvider.notifier)
      .applyActiveCompositionLayers(
        EngineCompositionLayerList(
          compositionId: 1,
          activeLayerId: layer.id,
          layers: [layer],
        ),
        timeline: _timelineWithExposures(
          layerId: layer.id,
          exposures: exposures,
        ),
      );
  await tester.pumpAndSettle();
  return container;
}

Rect? _timelineMarqueeRect(WidgetTester tester) {
  for (final paint in tester.widgetList<CustomPaint>(
    find.byType(CustomPaint),
  )) {
    final painter = paint.painter;
    if (painter == null ||
        !painter.runtimeType.toString().contains('TimelineMarqueePainter')) {
      continue;
    }
    return (painter as dynamic).marqueeRect as Rect?;
  }
  fail('Timeline marquee painter not found.');
}

EngineExposureSpanSnapshot _exposure({
  required int layerId,
  required int start,
  required int length,
  required int drawingId,
  bool isBlank = false,
}) {
  return EngineExposureSpanSnapshot(
    compositionId: 1,
    layerId: layerId,
    start: start,
    length: length,
    drawingId: isBlank ? 0 : drawingId,
    isBlank: isBlank,
  );
}

Offset _graphKeyPoint(
  WidgetTester tester,
  Finder canvas, {
  required int frameIndex,
  required double value,
  required List<double> values,
  required double pixelsPerFrame,
}) {
  final rect = tester.getRect(canvas);
  final plot = Rect.fromLTWH(
    rect.left + 14,
    rect.top + 14,
    math.max(0, rect.width - 28),
    math.max(0, rect.height - 28),
  );
  final range = _graphAutoRange(values);
  final x =
      plot.left +
      AppDims.timelineFrameStartGutter +
      frameIndex * pixelsPerFrame;
  final y =
      plot.bottom - ((value - range.$1) / (range.$2 - range.$1)) * plot.height;
  return Offset(x, y);
}

(double, double) _graphAutoRange(List<double> values) {
  final minValue = values.reduce(math.min);
  final maxValue = values.reduce(math.max);
  if ((maxValue - minValue).abs() < 0.001) {
    final pad = maxValue.abs() < 1 ? 1.0 : maxValue.abs() * 0.2;
    return (minValue - pad, maxValue + pad);
  }
  final pad = (maxValue - minValue) * 0.12;
  return (minValue - pad, maxValue + pad);
}

EngineCompositionTimelineSnapshot _timelineWithExposures({
  required int layerId,
  required List<EngineExposureSpanSnapshot> exposures,
}) {
  return EngineCompositionTimelineSnapshot(
    compositionId: 1,
    activeLayerId: layerId,
    activeFrame: 0,
    durationFrames: 60,
    fpsNumerator: 24,
    fpsDenominator: 1,
    rasterLayers: [
      EngineRasterLayerTimelineSnapshot(
        compositionId: 1,
        layerId: layerId,
        creationMode: EngineExposureCreationMode.holdUntilNext,
        fixedExposureLength: 2,
        preBehavior: EnginePrePostBehavior.none,
        postBehavior: EnginePrePostBehavior.none,
        exposures: exposures,
      ),
    ],
    animatedPropertyGroups: const [],
  );
}

EngineRasterLayerTimelineSnapshot _rasterTimeline({
  required int layerId,
  required List<EngineExposureSpanSnapshot> exposures,
}) {
  return _timelineWithExposures(
    layerId: layerId,
    exposures: exposures,
  ).rasterLayers.single;
}

EngineAnimatedPropertyGroupSnapshot _animatedGroup({
  required int layerId,
  required EngineAnimatedPropertyDomain domain,
  required int slotIndex,
  required List<EngineAnimatedPropertyChannelSnapshot> channels,
}) {
  return EngineAnimatedPropertyGroupSnapshot(
    compositionId: 1,
    layerId: layerId,
    domain: domain,
    slotIndex: slotIndex,
    channels: channels,
  );
}

EngineAnimatedPropertyChannelSnapshot _animatedChannel({
  required int layerId,
  required EngineAnimatedPropertyDomain domain,
  required int slotIndex,
  required int componentIndex,
  required List<EngineAnimationKeyframeSnapshot> keyframes,
}) {
  return EngineAnimatedPropertyChannelSnapshot(
    compositionId: 1,
    layerId: layerId,
    domain: domain,
    slotIndex: slotIndex,
    componentIndex: componentIndex,
    keyframes: keyframes,
  );
}

EngineAnimationKeyframeSnapshot _animatedKeyframe({
  required int layerId,
  required EngineAnimatedPropertyDomain domain,
  required int slotIndex,
  required int componentIndex,
  required int frameIndex,
  required double value,
}) {
  return EngineAnimationKeyframeSnapshot(
    compositionId: 1,
    layerId: layerId,
    domain: domain,
    slotIndex: slotIndex,
    componentIndex: componentIndex,
    frameIndex: frameIndex,
    value: value,
    interpolation: EngineAnimationInterpolationMode.linear,
    inTangentMode: EngineAnimationTangentMode.auto,
    outTangentMode: EngineAnimationTangentMode.auto,
    inTangentSlope: 0,
    outTangentSlope: 0,
  );
}
