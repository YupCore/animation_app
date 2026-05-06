import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:google_fonts/google_fonts.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class ViewportPanel extends StatefulWidget {
  const ViewportPanel({super.key});

  @override
  State<ViewportPanel> createState() => _ViewportPanelState();
}

class _ViewportPanelState extends State<ViewportPanel> {
  int _activeTab = 0;

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);

    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        _CompositionBar(
          activeTab: _activeTab,
          onTabChanged: (i) => setState(() => _activeTab = i),
        ),
        Expanded(
          child: ColoredBox(
            color: colors.viewport,
            child: const SizedBox.expand(),
          ),
        ),
      ],
    );
  }
}

class _CompositionBar extends StatelessWidget {
  final int activeTab;
  final ValueChanged<int> onTabChanged;

  const _CompositionBar({required this.activeTab, required this.onTabChanged});

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);

    return SizedBox(
      height: AppDims.editorTabBarHeight,
      child: ColoredBox(
        color: colors.compBar,
        child: Padding(
          padding: const EdgeInsets.symmetric(horizontal: 8, vertical: 4),
          child: Align(
            alignment: Alignment.centerLeft,
            child: _CompositionTab(
              selected: activeTab == 0,
              onPressed: () => onTabChanged(0),
              child: Row(
                mainAxisSize: MainAxisSize.min,
                children: [
                  Text(
                    'x',
                    textAlign: TextAlign.center,
                    style: GoogleFonts.inter(
                      color: colors.mutedForeground,
                      fontSize: 12,
                      fontWeight: FontWeight.w400,
                    ),
                  ),
                  const SizedBox(width: 4),
                  Text(
                    'Composition 1',
                    textAlign: TextAlign.center,
                    style: GoogleFonts.inter(
                      color: colors.foreground,
                      fontSize: 12,
                      fontWeight: FontWeight.w400,
                    ),
                  ),
                ],
              ),
            ),
          ),
        ),
      ),
    );
  }
}

class _CompositionTab extends StatelessWidget {
  static const double _horizontalPadding = 7;

  final bool selected;
  final VoidCallback onPressed;
  final Widget child;

  const _CompositionTab({
    required this.selected,
    required this.onPressed,
    required this.child,
  });

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);

    return ConstrainedBox(
      constraints: const BoxConstraints(
        minWidth: 96,
        minHeight: 25,
        maxHeight: 25,
      ),
      child: Button(
        onPressed: onPressed,
        style: ButtonStyle(
          variance: ButtonVariance.ghost.copyWith(
            decoration: (context, states, decoration) => BoxDecoration(
              color: selected || states.hovered ? colors.compTab : colors.muted,
              borderRadius: BorderRadius.circular(AppDims.radius),
            ),
            padding: (context, states, padding) =>
                const EdgeInsets.symmetric(horizontal: _horizontalPadding),
          ),
          density: ButtonDensity.normal,
        ),
        alignment: Alignment.centerLeft,
        child: child,
      ),
    );
  }
}

