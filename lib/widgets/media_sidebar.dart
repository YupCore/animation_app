import 'package:animation_app/theme/app_colors.dart';
import 'package:animation_app/theme/icons.dart';
import 'package:animation_app/widgets/shared/app_icon_button.dart';
import 'package:flutter/material.dart';
import 'package:flutter_svg/flutter_svg.dart';

class MediaSidebar extends StatelessWidget {
  const MediaSidebar({super.key});

  @override
  Widget build(BuildContext context) {
    return const SizedBox(
      width: 300,
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          _MediaHeader(),
          Expanded(
            child: ColoredBox(color: kBgPanel, child: SizedBox.expand()),
          ),
        ],
      ),
    );
  }
}

class _MediaHeader extends StatelessWidget {
  const _MediaHeader();

  @override
  Widget build(BuildContext context) {
    return Container(
      height: 28,
      color: kBgMediaHeader,
      padding: const EdgeInsets.symmetric(horizontal: 5, vertical: 2),
      child: Row(
        children: [
          Container(
            height: 28,
            padding: const EdgeInsets.symmetric(horizontal: 8),
            decoration: BoxDecoration(
              color: kMediaTabActive,
              borderRadius: BorderRadius.circular(2),
            ),
            child: Row(
              children: [
                SvgPicture.asset(CustomIcon.picture, width: 18, height: 18),
                SizedBox(width: 8),
                Text(
                  'Media',
                  style: TextStyle(
                    color: Colors.white,
                    fontSize: 15,
                    fontWeight: FontWeight.bold,
                  ),
                ),
              ],
            ),
          ),
          const SizedBox(width: 5),
          Container(
            width: 28,
            height: 28,
            decoration: BoxDecoration(
              color: kBgPanel,
              borderRadius: BorderRadius.circular(2),
            ),
            child: AppIconButton(
              CustomIcon.fx,
              tooltip: 'Effect Library',
              hoverGlow: true,
              size: 16,
            ),
          ),
        ],
      ),
    );
  }
}
