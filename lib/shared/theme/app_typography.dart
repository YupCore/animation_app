import 'package:google_fonts/google_fonts.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

extension EditorTypography on BuildContext {
  TextStyle get sectionLabelTextStyle => GoogleFonts.inriaSans(
    color: ColorScheme.of(this).foreground,
    fontSize: 14,
    fontWeight: FontWeight.w700,
  );

  TextStyle get menuLabelTextStyle => GoogleFonts.inter(
    color: ColorScheme.of(this).foreground,
    fontSize: 16,
    fontWeight: FontWeight.w400,
  );

  TextStyle get tabLabelTextStyle => GoogleFonts.inter(
    color: ColorScheme.of(this).foreground,
    fontSize: 12,
    fontWeight: FontWeight.w400,
  );

  TextStyle get tabMutedLabelTextStyle => GoogleFonts.inter(
    color: ColorScheme.of(this).mutedForeground,
    fontSize: 12,
    fontWeight: FontWeight.w400,
  );

  TextStyle get rightPanelHeaderTextStyle => GoogleFonts.inter(
    color: ColorScheme.of(this).foreground,
    fontSize: 20,
    fontWeight: FontWeight.w700,
  );
}
