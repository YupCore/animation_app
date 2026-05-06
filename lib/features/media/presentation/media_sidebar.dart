import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/theme/icons.dart';
import 'package:flutter_svg/flutter_svg.dart';
import 'package:google_fonts/google_fonts.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class MediaSidebar extends StatefulWidget {
  const MediaSidebar({super.key});

  @override
  State<MediaSidebar> createState() => _MediaSidebarState();
}

class _MediaSidebarState extends State<MediaSidebar> {
  int _activeTab = 0;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);

    return SizedBox(
      width: 500,
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          _MediaHeader(
            activeTab: _activeTab,
            onTabChanged: (i) => setState(() => _activeTab = i),
          ),
          Expanded(
            child: ColoredBox(
              color: colors.panel,
              child: const SizedBox.expand(),
            ),
          ),
        ],
      ),
    );
  }
}

class _MediaHeader extends StatelessWidget {
  final int activeTab;
  final ValueChanged<int> onTabChanged;

  const _MediaHeader({required this.activeTab, required this.onTabChanged});

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);

    return SizedBox(
      height: AppDims.editorTabBarHeight,
      child: ColoredBox(
        color: colors.mediaHeader,
        child: Padding(
          padding: const EdgeInsets.symmetric(horizontal: 5, vertical: 2.5),
          child: Row(
            children: [
              _MediaTab(
                selected: activeTab == 0,
                width: 114,
                padding: const EdgeInsets.only(left: 7, right: 5),
                alignment: Alignment.centerLeft,
                onPressed: () => onTabChanged(0),
                child: Row(
                  mainAxisSize: MainAxisSize.min,
                  children: [
                    SvgPicture.asset(CustomIcon.picture, width: 22, height: 22),
                    const SizedBox(width: 12),
                    Text(
                      'Media',
                      style: GoogleFonts.inter(
                        color: colors.foreground,
                        fontSize: 20,
                        fontWeight: FontWeight.w700,
                      ),
                    ),
                  ],
                ),
              ),
              const SizedBox(width: 5),
              _MediaTab(
                selected: activeTab == 1,
                width: 28,
                padding: EdgeInsets.zero,
                alignment: Alignment.center,
                onPressed: () => onTabChanged(1),
                child: SvgPicture.asset(CustomIcon.fx, width: 16, height: 16),
              ),
            ],
          ),
        ),
      ),
    );
  }
}

class _MediaTab extends StatelessWidget {
  final bool selected;
  final double width;
  final EdgeInsetsGeometry padding;
  final AlignmentGeometry alignment;
  final VoidCallback onPressed;
  final Widget child;

  const _MediaTab({
    required this.selected,
    required this.width,
    required this.padding,
    required this.alignment,
    required this.onPressed,
    required this.child,
  });

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);

    return SizedBox(
      width: width,
      height: 28,
      child: Button(
        onPressed: onPressed,
        style: ButtonStyle(
          variance: ButtonVariance.ghost.copyWith(
            decoration: (context, states, decoration) => BoxDecoration(
              color: selected || states.hovered
                  ? colors.mediaTabActive
                  : colors.mediaTabInactive,
              borderRadius: BorderRadius.circular(AppDims.radiusSm),
            ),
            padding: (context, states, padding) => this.padding,
          ),
          density: ButtonDensity.normal,
        ),
        alignment: alignment,
        child: child,
      ),
    );
  }
}

