import 'package:animation_app/theme/app_colors.dart';
import 'package:flutter/material.dart';

class ViewportPanel extends StatelessWidget {
  const ViewportPanel({super.key});

  @override
  Widget build(BuildContext context) {
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        const _CompositionBar(),
        const Expanded(
          child: ColoredBox(
            color: kViewport,
            child: SizedBox.expand(),
          ),
        ),
      ],
    );
  }
}

class _CompositionBar extends StatelessWidget {
  const _CompositionBar();

  @override
  Widget build(BuildContext context) {
    return Container(
      height: 33,
      color: kBgCompBar,
      padding: const EdgeInsets.symmetric(horizontal: 8, vertical: 4),
      child: Row(
        children: [
          Container(
            height: 25,
            padding: const EdgeInsets.symmetric(horizontal: 6),
            decoration: BoxDecoration(
              color: kCompBtn,
              borderRadius: BorderRadius.circular(4),
            ),
            child: Row(
              mainAxisSize: MainAxisSize.min,
              children: [
                Text(
                  'x',
                  style: TextStyle(color: Colors.grey[300], fontSize: 12),
                ),
                const SizedBox(width: 4),
                const Text(
                  'Composition 1',
                  style: TextStyle(color: Colors.white, fontSize: 12),
                ),
              ],
            ),
          ),
        ],
      ),
    );
  }
}
