import 'package:animation_app/theme/app_colors.dart';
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
      height: 33,
      child: ColoredBox(
        color: colors.compBar,
        child: Padding(
          padding: const EdgeInsets.symmetric(horizontal: 8, vertical: 4),
          child: TabList(
            index: activeTab,
            onChanged: onTabChanged,
            children: const [TabItem(child: Text('Composition 1'))],
          ),
        ),
      ),
    );
  }
}
