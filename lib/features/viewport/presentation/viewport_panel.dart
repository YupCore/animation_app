import 'package:animation_app/features/viewport/application/viewport_panel_controller.dart';
import 'package:animation_app/features/viewport/application/viewport_panel_state.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/theme/app_typography.dart';
import 'package:animation_app/shared/ui/editor_panel_header.dart';
import 'package:animation_app/shared/ui/editor_tab_button.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class ViewportPanel extends ConsumerWidget {
  const ViewportPanel({super.key});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    final activeTab = ref.watch(
      viewportPanelControllerProvider.select((state) => state.activeTab),
    );

    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        _CompositionBar(
          activeTab: activeTab,
          onTabChanged: (tab) => ref
              .read(viewportPanelControllerProvider.notifier)
              .setActiveTab(tab),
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
  final ViewportTabId activeTab;
  final ValueChanged<ViewportTabId> onTabChanged;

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
          selected: activeTab == ViewportTabId.composition1,
          onPressed: () => onTabChanged(ViewportTabId.composition1),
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
