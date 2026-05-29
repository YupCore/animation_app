import 'package:animation_app/features/editor_shell/application/editor_preferences_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_preferences_models.dart';
import 'package:animation_app/features/editor_shell/presentation/editor_preferences_window.dart';
import 'package:animation_app/shared/theme/editor_component_themes.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';
import 'package:tabbed_view/tabbed_view.dart' as tv;

void main() {
  testWidgets('preferences window keeps editor tab theme and scrolls labels', (
    tester,
  ) async {
    await tester.binding.setSurfaceSize(const Size(560, 520));
    addTearDown(() => tester.binding.setSurfaceSize(null));

    final container = ProviderContainer(
      overrides: [
        editorPreferencesControllerProvider.overrideWith(
          _OpenPreferencesController.new,
        ),
      ],
    );
    addTearDown(container.dispose);

    await tester.pumpWidget(
      UncontrolledProviderScope(
        container: container,
        child: ShadcnApp(
          theme: ThemeData.dark(
            colorScheme: ColorSchemes.darkSlate,
            platform: TargetPlatform.windows,
            radius: 0.35,
            scaling: 1.0,
            density: Density.compactDensity,
          ),
          home: const EditorComponentThemes(
            child: Stack(children: [EditorPreferencesWindowHost()]),
          ),
        ),
      ),
    );

    await tester.pump();
    await tester.pump();
    await tester.pump(const Duration(milliseconds: 160));
    expect(tester.takeException(), isNull);
    expect(find.byType(tv.TabbedViewTheme), findsOneWidget);

    await tester.tap(find.text('Labels').last);
    await tester.pump();

    expect(tester.takeException(), isNull);
    expect(find.byType(SingleChildScrollView), findsOneWidget);
    expect(find.text('Label Colors'), findsOneWidget);

    await tester.pumpWidget(const SizedBox.shrink());
    await tester.pump();
  });
}

class _OpenPreferencesController extends EditorPreferencesController {
  @override
  Future<EditorPreferencesState> build() async {
    return EditorPreferencesState(
      preferences: EditorPreferences.defaults(),
      preferencesWindowOpen: true,
      preferencesWindowRequestId: 1,
    );
  }
}
