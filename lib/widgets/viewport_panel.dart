import 'package:animation_app/theme/app_colors.dart';
import 'package:animation_app/theme/app_dimensions.dart';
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
                children: [
                  Icon(Icons.close, size: 16),
                  SizedBox(width: 4),
                  const Text(
                    'Composition 1',
                    textAlign: TextAlign.center,
                  ).xSmall.foreground,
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

    return SizedBox(
      width: 96,
      height: 25,
      child: Button(
        onPressed: onPressed,
        style: ButtonStyle(
          variance: ButtonVariance.ghost.copyWith(
            decoration: (context, states, decoration) => BoxDecoration(
              color: selected || states.hovered ? colors.compTab : colors.muted,
              borderRadius: BorderRadius.circular(AppDims.radius),
            ),
            padding: (context, states, padding) =>
                const EdgeInsets.symmetric(horizontal: 8),
          ),
          density: ButtonDensity.compact,
        ),
        alignment: Alignment.center,
        child: child,
      ),
    );
  }
}
