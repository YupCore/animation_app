import 'package:animation_app/features/editor_shell/presentation/main_window.dart';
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
        colorScheme: ColorSchemes.darkZinc,
        platform: TargetPlatform.windows,
        typography: Typography.geist(
          sans: GoogleFonts.inter(fontSize: 16, fontWeight: FontWeight.w400),
          base: GoogleFonts.inter(fontSize: 16, fontWeight: FontWeight.w400),
          textSmall: GoogleFonts.inter(
            fontSize: 16,
            fontWeight: FontWeight.w400,
          ),
        ),
      ),
      home: const MainWindow(),
    );
  }
}

