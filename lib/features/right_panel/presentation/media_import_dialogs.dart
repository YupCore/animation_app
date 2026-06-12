import 'package:animation_app/features/right_panel/application/media_panel_controller.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

Future<MediaImportPlacement?> showMediaImportPlacementDialog(
  BuildContext context, {
  required String title,
}) {
  return showDialog<MediaImportPlacement>(
    context: context,
    builder: (context) => AlertDialog(
      title: Text(title),
      content: const Text('Choose how to import this source.'),
      actions: [
        Button.outline(
          onPressed: () => Navigator.pop(context, null),
          child: const Text('Cancel').xSmall,
        ),
        Button.outline(
          onPressed: () =>
              Navigator.pop(context, MediaImportPlacement.mediaLayer),
          child: const Text('Media Layer').xSmall,
        ),
        Button.primary(
          onPressed: () =>
              Navigator.pop(context, MediaImportPlacement.paintCels),
          child: const Text('Paint Cels').xSmall,
        ),
      ],
    ),
  );
}
