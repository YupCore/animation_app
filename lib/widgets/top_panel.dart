import 'package:animation_app/theme/app_colors.dart';
import 'package:animation_app/widgets/shared/hover_widget.dart';
import 'package:flutter/material.dart';
import 'package:google_fonts/google_fonts.dart';

const _menuItems = [
  'File',
  'Edit',
  'Layer',
  'Selection',
  'Effects',
  'Windows',
  'Help',
];

class TopPanel extends StatelessWidget {
  const TopPanel({super.key});

  @override
  Widget build(BuildContext context) {
    return Container(
      height: 45,
      color: kBgTopBar,
      child: Row(
        children: [
          Container(
            width: 45,
            height: 45,
            color: Colors.white,
            alignment: Alignment.center,
            child: Text(
              'AA',
              style: GoogleFonts.gravitasOne(
                textStyle: const TextStyle(color: Colors.black, fontSize: 16),
              ),
            ),
          ),
          ...List.generate(
            _menuItems.length,
            (i) => _MenuItem(label: _menuItems[i], onClick: () {}),
          ),
        ],
      ),
    );
  }
}

class _MenuItem extends StatelessWidget {
  final String label;
  final VoidCallback onClick;

  const _MenuItem({required this.label, required this.onClick});

  @override
  Widget build(BuildContext context) {
    return HoverWidget(
      onClick: onClick,
      builder: (context, hovered) => Container(
        height: 45,
        padding: const EdgeInsets.symmetric(horizontal: 12),
        color: hovered ? const Color(0xFF7A7A7A) : kBgMenuItem,
        alignment: Alignment.center,
        child: Text(
          label,
          style: const TextStyle(color: Colors.white, fontSize: 14),
        ),
      ),
    );
  }
}
