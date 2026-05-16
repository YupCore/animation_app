import 'package:animation_app/features/editor_shell/presentation/project_settings_form.dart';
import 'package:animation_app/shared/engine/engine_project_settings.dart';
import 'package:animation_app/shared/ui/color_picker/color_picker_panel.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

void main() {
  testWidgets('project settings form submits picker alpha', (tester) async {
    await tester.binding.setSurfaceSize(const Size(900, 1400));
    addTearDown(() => tester.binding.setSurfaceSize(null));

    EngineProjectSettings? submitted;

    await tester.pumpWidget(
      ShadcnApp(
        home: Center(
          child: SizedBox(
            width: 720,
            child: ProjectSettingsForm(
              initialSettings: const EngineProjectSettings(
                width: 1920,
                height: 1080,
                fpsNumerator: 60,
                fpsDenominator: 1,
                durationFrames: 600,
                backgroundR: 0.0,
                backgroundG: 0.0,
                backgroundB: 0.0,
                backgroundA: 1.0,
              ),
              submitLabel: 'Create',
              showPresets: true,
              onCancel: () {},
              onSubmit: (settings) async {
                submitted = settings;
              },
            ),
          ),
        ),
      ),
    );
    await tester.pumpAndSettle();

    expect(find.byType(ColorPickerPanel), findsOneWidget);
    expect(find.text('HD 1080p / 60 fps'), findsWidgets);

    final alphaInput = find.descendant(
      of: find.byKey(const Key('color-input-a')),
      matching: find.byType(TextField),
    );
    await tester.tap(alphaInput);
    await tester.pump();
    await tester.enterText(alphaInput, '128');
    await tester.pump();

    await tester.tap(find.byKey(const ValueKey('project-settings-submit')));
    await tester.pumpAndSettle();

    expect(submitted, isNotNull);
    expect(submitted!.backgroundA, closeTo(128 / 255.0, 0.001));
  });
}
