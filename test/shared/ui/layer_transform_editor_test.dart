import 'dart:async';

import 'package:animation_app/shared/ui/animated_property_editor.dart';
import 'package:animation_app/features/timeline/domain/timeline_virtualization.dart';
import 'package:animation_app/shared/ui/layer_transform_editor.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

void main() {
  const initialValue = LayerTransformEditorValue(
    anchorX: 0,
    anchorY: 0,
    positionX: 0,
    positionY: 0,
    scaleX: 1,
    scaleY: 1,
    rotationDegrees: 0,
    opacity: 1,
  );

  testWidgets(
    'completed transform commits release local draft so external undo value can win',
    (tester) async {
      var value = initialValue;
      late StateSetter setHostState;
      var commitCompleter = Completer<void>();
      final commits = <LayerTransformEditorValue>[];

      await tester.pumpWidget(
        ShadcnApp(
          home: StatefulBuilder(
            builder: (context, setState) {
              setHostState = setState;
              return Center(
                child: SizedBox(
                  width: 320,
                  child: LayerTransformEditor(
                    keyPrefix: 'test',
                    value: value,
                    onCommit: (next) {
                      commits.add(next);
                      return commitCompleter.future;
                    },
                    onPreview: (_) {},
                  ),
                ),
              );
            },
          ),
        ),
      );

      final positionXField = find.byKey(const ValueKey('test-position-x'));
      final gesture = await tester.startGesture(
        tester.getCenter(positionXField),
      );
      await gesture.moveBy(const Offset(8, 0));
      await tester.pump();
      await gesture.up();
      await tester.pump();

      expect(commits, hasLength(1));
      expect(commits.single.positionX, closeTo(8, 0.0001));
      commitCompleter.complete();
      await tester.pump();

      setHostState(() {
        value = initialValue;
      });
      await tester.pump();

      await tester.tap(positionXField);
      await tester.pump();

      final textField = tester.widget<TextField>(find.byType(TextField));
      expect(textField.controller?.text, '0.0');
    },
  );

  testWidgets('disabled animation hides transform keyframe button', (
    tester,
  ) async {
    await tester.pumpWidget(
      ShadcnApp(
        home: Center(
          child: SizedBox(
            width: 320,
            child: LayerTransformEditor(
              keyPrefix: 'test',
              value: initialValue,
              onCommit: (_) {},
              onTogglePropertyAnimation: (_) {},
              onTogglePropertyKeyframe: (_) {},
              propertyStates: const {
                TimelineTransformPropertyId.position: AnimatedPropertyState(
                  animated: false,
                ),
                TimelineTransformPropertyId.scale: AnimatedPropertyState(
                  animated: true,
                ),
              },
            ),
          ),
        ),
      ),
    );

    final positionKeyframe = tester.widget<Visibility>(
      find.byKey(const ValueKey('test-keyframe-position')),
    );
    final scaleKeyframe = tester.widget<Visibility>(
      find.byKey(const ValueKey('test-keyframe-scale')),
    );

    expect(positionKeyframe.visible, isFalse);
    expect(scaleKeyframe.visible, isTrue);
  });
}
