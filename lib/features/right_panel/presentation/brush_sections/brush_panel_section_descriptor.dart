import 'package:animation_app/shared/engine/brush_settings.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

class BrushPanelContext {
  const BrushPanelContext({required this.ref, required this.settings});

  final WidgetRef ref;
  final BrushSettings settings;
}

class BrushPanelSectionDescriptor {
  const BrushPanelSectionDescriptor({required this.id, required this.build});

  final String id;
  final Widget Function(BrushPanelContext context) build;
}
