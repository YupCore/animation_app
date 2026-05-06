import 'package:animation_app/theme/app_colors.dart';
import 'package:animation_app/theme/icons.dart';
import 'package:flutter_svg/flutter_svg.dart';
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
      height: 33,
      child: ColoredBox(
        color: colors.mediaHeader,
        child: Padding(
          padding: const EdgeInsets.symmetric(horizontal: 5, vertical: 2),
          child: TabList(
            index: activeTab,
            onChanged: onTabChanged,
            children: [
              TabItem(
                child: Row(
                  mainAxisSize: MainAxisSize.min,
                  children: [
                    SvgPicture.asset(CustomIcon.picture, width: 16, height: 16),
                    const SizedBox(width: 6),
                    const Text('Media'),
                  ],
                ),
              ),
              TabItem(
                child: SvgPicture.asset(CustomIcon.fx, width: 16, height: 16),
              ),
            ],
          ),
        ),
      ),
    );
  }
}
