import 'package:animation_app/features/media/application/media_panel_controller.dart';
import 'package:animation_app/features/media/application/media_panel_state.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/theme/app_typography.dart';
import 'package:animation_app/shared/theme/icons.dart';
import 'package:animation_app/shared/ui/editor_panel_header.dart';
import 'package:animation_app/shared/ui/editor_tab_button.dart';
import 'package:flutter_svg/flutter_svg.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class MediaSidebar extends ConsumerWidget {
  const MediaSidebar({super.key});

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final colors = ColorScheme.of(context);
    final activeTab = ref.watch(
      mediaPanelControllerProvider.select((state) => state.activeTab),
    );

    return SizedBox(
      width: AppDims.mediaSidebarWidth,
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          _MediaHeader(
            activeTab: activeTab,
            onTabChanged: (tab) => ref
                .read(mediaPanelControllerProvider.notifier)
                .setActiveTab(tab),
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
  final MediaPanelTab activeTab;
  final ValueChanged<MediaPanelTab> onTabChanged;

  const _MediaHeader({required this.activeTab, required this.onTabChanged});

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);

    return EditorPanelHeader(
      height: AppDims.editorTabBarHeight,
      color: colors.mediaHeader,
      padding: const EdgeInsets.symmetric(
        horizontal: AppDims.panelPad,
        vertical: AppDims.gapSm / 2,
      ),
      child: Row(
        children: [
          EditorTabButton(
            selected: activeTab == MediaPanelTab.media,
            width: 114,
            height: AppDims.mediaTabHeight,
            padding: const EdgeInsets.only(
              left: AppDims.panelPadMd,
              right: AppDims.panelPad,
            ),
            alignment: Alignment.centerLeft,
            borderRadius: AppDims.radiusSm,
            activeColor: colors.mediaTabActive,
            inactiveColor: colors.mediaTabInactive,
            onPressed: () => onTabChanged(MediaPanelTab.media),
            child: Row(
              mainAxisSize: MainAxisSize.min,
              children: [
                SvgPicture.asset(CustomIcon.picture, width: 22, height: 22),
                const SizedBox(width: AppDims.panelPadLg),
                Text('Media', style: context.mediaHeaderTextStyle),
              ],
            ),
          ),
          const SizedBox(width: AppDims.gapSm),
          EditorTabButton(
            selected: activeTab == MediaPanelTab.effects,
            width: AppDims.mediaTabHeight,
            height: AppDims.mediaTabHeight,
            borderRadius: AppDims.radiusSm,
            activeColor: colors.mediaTabActive,
            inactiveColor: colors.mediaTabInactive,
            onPressed: () => onTabChanged(MediaPanelTab.effects),
            child: SvgPicture.asset(CustomIcon.fx, width: 16, height: 16),
          ),
        ],
      ),
    );
  }
}
