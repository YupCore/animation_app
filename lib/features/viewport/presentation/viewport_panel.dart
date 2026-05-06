import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/theme/app_typography.dart';
import 'package:animation_app/shared/ui/editor_panel_header.dart';
import 'package:animation_app/shared/ui/editor_tab_button.dart';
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

    return EditorPanelHeader(
      height: AppDims.editorTabBarHeight,
      color: colors.compBar,
      padding: const EdgeInsets.symmetric(
        horizontal: AppDims.gapLg,
        vertical: AppDims.radius,
      ),
      child: Align(
        alignment: Alignment.centerLeft,
        child: EditorTabButton(
          selected: activeTab == 0,
          onPressed: () => onTabChanged(0),
          constraints: const BoxConstraints(
            minWidth: AppDims.compositionTabMinWidth,
            minHeight: AppDims.compositionTabHeight,
            maxHeight: AppDims.compositionTabHeight,
          ),
          borderRadius: AppDims.radius,
          alignment: Alignment.centerLeft,
          padding: const EdgeInsets.symmetric(horizontal: AppDims.panelPadMd),
          activeColor: colors.compTab,
          inactiveColor: colors.muted,
          child: Row(
            mainAxisSize: MainAxisSize.min,
            children: [
              Text(
                'x',
                textAlign: TextAlign.center,
                style: context.tabMutedLabelTextStyle,
              ),
              const SizedBox(width: AppDims.radius),
              Text(
                'Composition 1',
                textAlign: TextAlign.center,
                style: context.tabLabelTextStyle,
              ),
            ],
          ),
        ),
      ),
    );
  }
}
