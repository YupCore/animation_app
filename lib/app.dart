import 'package:animation_app/features/editor_shell/presentation/main_window.dart';
import 'package:animation_app/shared/ui/keyboard_state_guard.dart';
import 'package:animation_app/shared/theme/editor_component_themes.dart';
import 'package:google_fonts/google_fonts.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class AnimationApp extends StatelessWidget {
  const AnimationApp({super.key});

  @override
  Widget build(BuildContext context) {
    return ShadcnApp(
      title: 'Animation App',
      debugShowCheckedModeBanner: false,
      theme: ThemeData.dark(
        colorScheme: ColorSchemes.darkSlate,
        platform: TargetPlatform.windows,
        radius: 0.35,
        scaling: 1.0,
        density: Density.compactDensity,
        surfaceOpacity: 0.96,
        surfaceBlur: 4,
        typography: Typography.geist(
          sans: GoogleFonts.inter(fontSize: 15, fontWeight: FontWeight.w400),
          base: GoogleFonts.inter(fontSize: 15, fontWeight: FontWeight.w400),
          textSmall: GoogleFonts.inter(
            fontSize: 13,
            fontWeight: FontWeight.w500,
          ),
        ),
      ),
      home: Builder(
        builder: (context) => const KeyboardStateGuard(
          child: EditorComponentThemes(child: MainWindow()),
        ),
      ),
    );
  }
}
