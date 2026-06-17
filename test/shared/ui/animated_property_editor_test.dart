import 'package:animation_app/shared/theme/editor_component_themes.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/ui/animated_property_editor.dart';
import 'package:flutter/gestures.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

void main() {
  testWidgets(
    'active timeline keyframe uses filled diamond without selected background',
    (tester) async {
      await tester.pumpWidget(
        _buildHarness(
          child: AnimatedPropertyEditorRow(
            layout: AnimatedPropertyGroupLayout.timelineTree,
            timelineLeadingWidth: 0,
            label: 'Opacity',
            showStopwatch: true,
            propertyState: const AnimatedPropertyState(
              animated: true,
              keyAtCurrentFrame: true,
            ),
            animationButtonKey: const ValueKey('animation'),
            keyframeButtonKey: const ValueKey('keyframe'),
            onToggleAnimation: () {},
            onToggleKeyframe: () {},
            values: const SizedBox(width: 48, height: 16),
          ),
        ),
      );

      final keyframeButton = find.byKey(const ValueKey('keyframe'));
      final context = tester.element(keyframeButton);
      final colors = ColorScheme.of(context);

      final buttonFrame = tester.widget<AnimatedContainer>(
        find.descendant(
          of: keyframeButton,
          matching: find.byType(AnimatedContainer),
        ),
      );
      final buttonDecoration = buttonFrame.decoration! as BoxDecoration;
      expect(buttonDecoration.color, Colors.transparent);

      final diamondContainer = tester.widget<Container>(
        find.descendant(
          of: find.descendant(
            of: keyframeButton,
            matching: find.byType(Transform),
          ),
          matching: find.byType(Container),
        ),
      );
      final diamondDecoration = diamondContainer.decoration! as BoxDecoration;
      expect(diamondDecoration.color, colors.editorValueText);
      expect(
        diamondDecoration.border!.top.color,
        colors.editorValueText,
      );
    },
  );

  testWidgets(
    'neutral timeline nav buttons reuse stopwatch hover surface and foreground tone',
    (tester) async {
      await tester.pumpWidget(
        _buildHarness(
          child: AnimatedPropertyEditorRow(
            layout: AnimatedPropertyGroupLayout.timelineTree,
            timelineLeadingWidth: 0,
            label: 'Opacity',
            showStopwatch: true,
            propertyState: const AnimatedPropertyState(
              animated: true,
              canJumpToPreviousKey: true,
            ),
            previousButtonKey: const ValueKey('previous'),
            onToggleAnimation: () {},
            onPreviousKey: () {},
            values: const SizedBox(width: 48, height: 16),
          ),
        ),
      );

      final previousButton = find.byKey(const ValueKey('previous'));
      final context = tester.element(previousButton);
      final colors = ColorScheme.of(context);

      final iconTheme = tester.widget<IconTheme>(
        find.descendant(of: previousButton, matching: find.byType(IconTheme)),
      );
      expect(
        iconTheme.data.color,
        colors.foreground.withValues(alpha: 0.88),
      );

      final frameFinder = find.descendant(
        of: previousButton,
        matching: find.byType(AnimatedContainer),
      );
      final idleFrame = tester.widget<AnimatedContainer>(frameFinder);
      expect(
        (idleFrame.decoration! as BoxDecoration).color,
        Colors.transparent,
      );

      final gesture = await tester.createGesture(kind: PointerDeviceKind.mouse);
      addTearDown(gesture.removePointer);
      await gesture.addPointer(location: Offset.zero);
      await tester.pump();
      await gesture.moveTo(tester.getCenter(previousButton));
      await tester.pumpAndSettle();

      final hoveredFrame = tester.widget<AnimatedContainer>(frameFinder);
      expect(
        (hoveredFrame.decoration! as BoxDecoration).color,
        colors.editorControlSurfaceRaised.withValues(alpha: 0.95),
      );
    },
  );
}

Widget _buildHarness({required Widget child}) {
  return ShadcnApp(
    theme: ThemeData.dark(colorScheme: ColorSchemes.darkSlate),
    home: EditorComponentThemes(
      child: Center(
        child: SizedBox(width: 320, height: 48, child: child),
      ),
    ),
  );
}
