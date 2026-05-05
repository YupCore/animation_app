import 'package:animation_app/theme/app_colors.dart';
import 'package:flutter/material.dart';

class TimelineArea extends StatelessWidget {
  const TimelineArea({super.key});

  @override
  Widget build(BuildContext context) {
    return Container(
      color: kBgTimeline,
      child: Stack(
        children: [
          // Playhead stripe
          const Positioned(
            left: 0,
            top: 0,
            bottom: 0,
            width: 9,
            child: ColoredBox(color: kTimelineStripe),
          ),
          // Work area bar
          const Positioned(
            left: 9,
            top: 31,
            right: 50,
            height: 18,
            child: ColoredBox(color: kWorkArea),
          ),
          // Work area start handle
          Positioned(
            left: 0,
            top: 31,
            width: 9,
            height: 18,
            child: Container(
              decoration: const BoxDecoration(
                color: kAccentBlue,
                borderRadius: BorderRadius.all(Radius.circular(2)),
              ),
            ),
          ),
          // Work area end handle — positioned dynamically in real impl
          Positioned(
            right: 50,
            top: 31,
            width: 9,
            height: 18,
            child: Container(
              decoration: const BoxDecoration(
                color: kAccentBlue,
                borderRadius: BorderRadius.all(Radius.circular(2)),
              ),
            ),
          ),
          // Track content bars
          Positioned(
            left: 9,
            top: 50,
            right: 0,
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.stretch,
              children: const [
                SizedBox(height: 18, child: ColoredBox(color: Color(0xFFD9D9D9))),
                SizedBox(height: 4),
                SizedBox(height: 18, child: ColoredBox(color: Color(0xFFD9D9D9))),
              ],
            ),
          ),
          // Vertical scrollbar
          Positioned(
            right: 4,
            top: 3,
            bottom: 3,
            width: 16,
            child: const _TimelineScrollbar(),
          ),
        ],
      ),
    );
  }
}

class _TimelineScrollbar extends StatelessWidget {
  const _TimelineScrollbar();

  @override
  Widget build(BuildContext context) {
    return Container(
      decoration: BoxDecoration(
        color: kScrollbarBg,
        borderRadius: BorderRadius.circular(20),
        border: Border.all(color: const Color(0xFF848484)),
      ),
      child: Align(
        alignment: Alignment.topCenter,
        child: FractionallySizedBox(
          heightFactor: 0.12,
          widthFactor: 0.75,
          child: Container(
            decoration: BoxDecoration(
              color: kScrollbarThumb,
              borderRadius: BorderRadius.circular(20),
              boxShadow: const [
                BoxShadow(
                  color: Color(0x73000000),
                  blurRadius: 3,
                  offset: Offset(0, 6),
                ),
              ],
            ),
          ),
        ),
      ),
    );
  }
}
