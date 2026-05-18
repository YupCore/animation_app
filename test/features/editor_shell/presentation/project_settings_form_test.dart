import 'package:animation_app/features/editor_shell/presentation/project_settings_form.dart';
import 'package:animation_app/shared/engine/engine_project_settings.dart';
import 'package:animation_app/shared/ui/color_picker/color_picker_panel.dart';
import 'package:animation_app/shared/ui/drag_input_field.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

void main() {
  testWidgets('project settings form submits optional project name', (
    tester,
  ) async {
    String? submittedName;

    await tester.pumpWidget(
      ShadcnApp(
        home: Center(
          child: SizedBox(
            width: 720,
            height: 620,
            child: ProjectSettingsForm(
              initialSettings: const EngineProjectSettings.defaults(),
              submitLabel: 'Create',
              showProjectName: true,
              onCancel: () {},
              onSubmit: (_, projectName) async {
                submittedName = projectName;
              },
            ),
          ),
        ),
      ),
    );
    await tester.pumpAndSettle();

    final nameInput = find.descendant(
      of: find.byKey(const ValueKey('project-name-field')),
      matching: find.byType(TextField),
    );
    await tester.enterText(nameInput, 'Demo');
    await tester.tap(find.byKey(const ValueKey('project-settings-submit')));
    await tester.pumpAndSettle();

    expect(submittedName, 'Demo');
  });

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
                backgroundR: 1.0,
                backgroundG: 1.0,
                backgroundB: 1.0,
                backgroundA: 1.0,
              ),
              submitLabel: 'Create',
              showPresets: true,
              onCancel: () {},
              onSubmit: (settings, _) async {
                submitted = settings;
              },
            ),
          ),
        ),
      ),
    );
    await tester.pumpAndSettle();

    expect(find.byType(ColorPickerPanel), findsNothing);
    await tester.tap(
      find.byKey(const ValueKey('project-background-color-swatch')),
    );
    await tester.pump();
    await tester.pump(const Duration(milliseconds: 200));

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

  testWidgets('project settings form submits timecode as frames', (
    tester,
  ) async {
    EngineProjectSettings? submitted;

    await tester.pumpWidget(
      ShadcnApp(
        home: Center(
          child: SizedBox(
            width: 720,
            height: 620,
            child: ProjectSettingsForm(
              initialSettings: const EngineProjectSettings(
                width: 1920,
                height: 1080,
                fpsNumerator: 24,
                fpsDenominator: 1,
                durationFrames: 240,
                backgroundR: 0.0,
                backgroundG: 0.0,
                backgroundB: 0.0,
                backgroundA: 1.0,
              ),
              submitLabel: 'Create',
              onCancel: () {},
              onSubmit: (settings, _) async {
                submitted = settings;
              },
            ),
          ),
        ),
      ),
    );
    await tester.pumpAndSettle();

    final durationInput = find.descendant(
      of: find.byKey(const ValueKey('project-duration-field')),
      matching: find.byType(TextField),
    );
    await tester.enterText(durationInput, '0:00:10:12');
    await tester.tap(find.byKey(const ValueKey('project-settings-submit')));
    await tester.pumpAndSettle();

    expect(submitted, isNotNull);
    expect(submitted!.durationFrames, 252);
  });

  testWidgets('project settings form uses draggable numeric inputs', (
    tester,
  ) async {
    EngineProjectSettings? submitted;

    await tester.pumpWidget(
      ShadcnApp(
        home: Center(
          child: SizedBox(
            width: 720,
            height: 620,
            child: ProjectSettingsForm(
              initialSettings: const EngineProjectSettings(
                width: 1920,
                height: 1080,
                fpsNumerator: 60,
                fpsDenominator: 1,
                durationFrames: 600,
                backgroundR: 1.0,
                backgroundG: 1.0,
                backgroundB: 1.0,
                backgroundA: 1.0,
              ),
              submitLabel: 'Create',
              onCancel: () {},
              onSubmit: (settings, _) async {
                submitted = settings;
              },
            ),
          ),
        ),
      ),
    );
    await tester.pumpAndSettle();

    expect(find.byType(DragInputField), findsNWidgets(3));

    final widthDragInput = find.descendant(
      of: find.byKey(const ValueKey('project-width-field')),
      matching: find.byType(DragInputField),
    );
    await tester.drag(widthDragInput, const Offset(10, 0));
    await tester.pump();

    await tester.tap(find.byKey(const ValueKey('project-settings-submit')));
    await tester.pumpAndSettle();

    expect(submitted, isNotNull);
    expect(submitted!.width, 1930);
  });

  testWidgets('project settings form rejects invalid timecode frame', (
    tester,
  ) async {
    EngineProjectSettings? submitted;

    await tester.pumpWidget(
      ShadcnApp(
        home: Center(
          child: SizedBox(
            width: 720,
            height: 620,
            child: ProjectSettingsForm(
              initialSettings: const EngineProjectSettings(
                width: 1920,
                height: 1080,
                fpsNumerator: 24,
                fpsDenominator: 1,
                durationFrames: 240,
                backgroundR: 0.0,
                backgroundG: 0.0,
                backgroundB: 0.0,
                backgroundA: 1.0,
              ),
              submitLabel: 'Create',
              onCancel: () {},
              onSubmit: (settings, _) async {
                submitted = settings;
              },
            ),
          ),
        ),
      ),
    );
    await tester.pumpAndSettle();

    final durationInput = find.descendant(
      of: find.byKey(const ValueKey('project-duration-field')),
      matching: find.byType(TextField),
    );
    await tester.enterText(durationInput, '0:00:10:24');
    await tester.tap(find.byKey(const ValueKey('project-settings-submit')));
    await tester.pumpAndSettle();

    expect(submitted, isNull);
    expect(find.textContaining('frames below the frame rate'), findsOneWidget);
  });

  testWidgets('background picker opens from compact swatch', (tester) async {
    await tester.pumpWidget(
      ShadcnApp(
        home: Center(
          child: SizedBox(
            width: 720,
            height: 620,
            child: ProjectSettingsForm(
              initialSettings: const EngineProjectSettings.defaults(),
              submitLabel: 'Apply',
              onCancel: () {},
              onSubmit: (_, _) async {},
            ),
          ),
        ),
      ),
    );
    await tester.pumpAndSettle();

    expect(
      find.byKey(const ValueKey('project-background-color-control')),
      findsOneWidget,
    );
    expect(
      find.byKey(const ValueKey('project-background-color-swatch')),
      findsOneWidget,
    );
    expect(find.text('Black'), findsNothing);
    expect(find.byType(ColorPickerPanel), findsNothing);

    await tester.tap(
      find.byKey(const ValueKey('project-background-color-swatch')),
    );
    await tester.pump();
    await tester.pump(const Duration(milliseconds: 200));

    expect(find.byType(ColorPickerPanel), findsOneWidget);
  });

  testWidgets('background picker dispose after outside close does not throw', (
    tester,
  ) async {
    await tester.pumpWidget(
      ShadcnApp(
        home: Center(
          child: SizedBox(
            width: 720,
            height: 620,
            child: ProjectSettingsForm(
              initialSettings: const EngineProjectSettings.defaults(),
              submitLabel: 'Apply',
              onCancel: () {},
              onSubmit: (_, _) async {},
            ),
          ),
        ),
      ),
    );
    await tester.pumpAndSettle();

    await tester.tap(
      find.byKey(const ValueKey('project-background-color-swatch')),
    );
    await tester.pump();
    await tester.pump(const Duration(milliseconds: 200));
    expect(find.byType(ColorPickerPanel), findsOneWidget);

    await tester.tapAt(const Offset(5, 5));
    await tester.pump();
    await tester.pump(const Duration(milliseconds: 200));
    await tester.pumpWidget(const SizedBox.shrink());
    await tester.pumpAndSettle();

    expect(tester.takeException(), isNull);
  });
}
