import 'package:animation_app/theme/app_colors.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class TopPanel extends StatelessWidget {
  const TopPanel({super.key});

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);

    return SizedBox(
      height: 35,
      child: ColoredBox(
        color: colors.topBar,
        child: Row(
          children: [
            Container(
              width: 35,
              color: colors.primary,
              alignment: Alignment.center,
              child: const Text('AA').black.small.primaryForeground,
            ),
            Expanded(
              child: Menubar(
                border: false,
                children: [
                  MenuButton(
                    subMenu: [
                      MenuButton(
                        onPressed: (ctx) {},
                        child: const Text('New Composition'),
                      ),
                      MenuButton(
                        onPressed: (ctx) {},
                        child: const Text('Open...'),
                      ),
                      const MenuDivider(),
                      MenuButton(
                        trailing: Text('Ctrl+S').textSmall().muted(),
                        onPressed: (ctx) {},
                        child: const Text('Save'),
                      ),
                      MenuButton(
                        trailing: Text('Ctrl+Shift+S').textSmall().muted(),
                        onPressed: (ctx) {},
                        child: const Text('Save As...'),
                      ),
                      const MenuDivider(),
                      MenuButton(
                        onPressed: (ctx) {},
                        child: const Text('Export'),
                      ),
                    ],
                    child: const Text('File'),
                  ),
                  MenuButton(
                    subMenu: [
                      MenuButton(
                        trailing: Text('Ctrl+Z').textSmall().muted(),
                        onPressed: (ctx) {},
                        child: const Text('Undo'),
                      ),
                      MenuButton(
                        trailing: Text('Ctrl+Y').textSmall().muted(),
                        onPressed: (ctx) {},
                        child: const Text('Redo'),
                      ),
                      const MenuDivider(),
                      MenuButton(
                        trailing: Text('Ctrl+X').textSmall().muted(),
                        onPressed: (ctx) {},
                        child: const Text('Cut'),
                      ),
                      MenuButton(
                        trailing: Text('Ctrl+C').textSmall().muted(),
                        onPressed: (ctx) {},
                        child: const Text('Copy'),
                      ),
                      MenuButton(
                        trailing: Text('Ctrl+V').textSmall().muted(),
                        onPressed: (ctx) {},
                        child: const Text('Paste'),
                      ),
                    ],
                    child: const Text('Edit'),
                  ),
                  MenuButton(
                    subMenu: [
                      MenuButton(
                        onPressed: (ctx) {},
                        child: const Text('New Layer'),
                      ),
                      MenuButton(
                        onPressed: (ctx) {},
                        child: const Text('Duplicate Layer'),
                      ),
                      MenuButton(
                        onPressed: (ctx) {},
                        child: const Text('Delete Layer'),
                      ),
                      const MenuDivider(),
                      MenuButton(
                        onPressed: (ctx) {},
                        child: const Text('Merge Down'),
                      ),
                    ],
                    child: const Text('Layer'),
                  ),
                  MenuButton(
                    subMenu: [
                      MenuButton(
                        trailing: Text('Ctrl+A').textSmall().muted(),
                        onPressed: (ctx) {},
                        child: const Text('Select All'),
                      ),
                      MenuButton(
                        trailing: Text('Ctrl+D').textSmall().muted(),
                        onPressed: (ctx) {},
                        child: const Text('Deselect All'),
                      ),
                      MenuButton(
                        onPressed: (ctx) {},
                        child: const Text('Invert Selection'),
                      ),
                    ],
                    child: const Text('Selection'),
                  ),
                  MenuButton(
                    subMenu: [
                      MenuButton(
                        onPressed: (ctx) {},
                        child: const Text('Blur'),
                      ),
                      MenuButton(
                        onPressed: (ctx) {},
                        child: const Text('Glow'),
                      ),
                      MenuButton(
                        onPressed: (ctx) {},
                        child: const Text('Color Correction'),
                      ),
                    ],
                    child: const Text('Effects'),
                  ),
                  MenuButton(
                    subMenu: [
                      MenuButton(
                        onPressed: (ctx) {},
                        child: const Text('Timeline'),
                      ),
                      MenuButton(
                        onPressed: (ctx) {},
                        child: const Text('Media Library'),
                      ),
                      MenuButton(
                        onPressed: (ctx) {},
                        child: const Text('Properties'),
                      ),
                    ],
                    child: const Text('Windows'),
                  ),
                  MenuButton(
                    subMenu: [
                      MenuButton(
                        onPressed: (ctx) {},
                        child: const Text('Documentation'),
                      ),
                      MenuButton(
                        onPressed: (ctx) {},
                        child: const Text('About'),
                      ),
                    ],
                    child: const Text('Help'),
                  ),
                ],
              ),
            ),
          ],
        ),
      ),
    );
  }
}
