import 'package:google_fonts/google_fonts.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

/// Small all-caps section header used in panel sidebars.
class SectionLabel extends StatelessWidget {
  final String text;
  final TextAlign textAlign;

  const SectionLabel(this.text, {this.textAlign = TextAlign.center, super.key});

  @override
  Widget build(BuildContext context) {
    return Text(
      text,
      textAlign: textAlign,
      style: GoogleFonts.inriaSans(
        color: ColorScheme.of(context).foreground,
        fontSize: 14,
        fontWeight: FontWeight.w700,
      ),
    );
  }
}
