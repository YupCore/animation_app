import 'package:animation_app/screens/main_window.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class AnimationApp extends StatelessWidget {
  const AnimationApp({super.key});

  @override
  Widget build(BuildContext context) {
    return ShadcnApp(
      title: 'Animation App',
      debugShowCheckedModeBanner: false,
      theme: ThemeData.dark(colorScheme: ColorSchemes.darkZinc),
      home: const MainWindow(),
    );
  }
}
