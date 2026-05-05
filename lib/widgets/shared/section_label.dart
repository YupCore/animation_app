import 'package:flutter/material.dart';

/// Small all-caps section header used in panel sidebars.
class SectionLabel extends StatelessWidget {
  final String text;
  final TextAlign textAlign;

  const SectionLabel(this.text, {this.textAlign = TextAlign.center, super.key});

  @override
  Widget build(BuildContext context) {
    return Text(
      text,
      textAlign: textAlign,
      style: const TextStyle(
        color: Colors.white,
        fontSize: 13,
        fontWeight: FontWeight.bold,
      ),
    );
  }
}
