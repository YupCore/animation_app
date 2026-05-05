import 'package:animation_app/screens/main_window.dart';
import 'package:flutter/material.dart';

class AnimationApp extends StatelessWidget {
  const AnimationApp({super.key});

  @override
  Widget build(BuildContext context) {
    return MaterialApp(
      title: 'Animation App',
      debugShowCheckedModeBanner: false,
      theme: ThemeData.dark(useMaterial3: false).copyWith(
        scaffoldBackgroundColor: const Color(0xFF2D2D2D),
      ),
      home: const MainWindow(),
    );
  }
}
