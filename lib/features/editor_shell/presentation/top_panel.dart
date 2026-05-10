import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/features/editor_shell/application/editor_dock_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_dock_models.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/theme/app_typography.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:google_fonts/google_fonts.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

class TopPanel extends ConsumerWidget {
  const TopPanel({super.key, this.scale = 1.0});

  final double scale;

  @override
  Widget build(BuildContext context, WidgetRef ref) {
    final engine = ref.read(engineServiceProvider.notifier);
    final dockState = ref.watch(editorDockControllerProvider);
    final dockController = ref.read(editorDockControllerProvider.notifier);
    final colors = ColorScheme.of(context);

    return SizedBox(
      height: AppDims.topBarHeight * scale,
      child: ColoredBox(
        color: colors.topBar,
        child: Row(
          children: [
            Container(
              width: AppDims.topBarHeight * scale,
              color: colors.foreground,
              alignment: Alignment.center,
              child: Text(
                'AA',
                textAlign: TextAlign.center,
                style: GoogleFonts.gravitasOne(
                  color: colors.background,
                  fontSize: 16,
                  fontWeight: FontWeight.w400,
                ),
              ),
            ),
            Expanded(
              child: SizedBox(
                height: AppDims.topBarHeight * scale,
                child: ComponentTheme<MenubarButtonTheme>(
                  data: MenubarButtonTheme(
                    padding: (context, states, value) => EdgeInsets.zero,
                    decoration: (context, states, value) {
                      final colors = ColorScheme.of(context);
                      final hovered =
                          states.contains(WidgetState.hovered) ||
                          states.contains(WidgetState.focused) ||
                          states.contains(WidgetState.selected);

                      return BoxDecoration(
                        color: hovered ? colors.toolHovered : colors.menuItem,
                      );
                    },
                  ),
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
                            onPressed: (ctx) => engine.loadWithDialog(),
                            child: const Text('Open...'),
                          ),
                          const MenuDivider(),
                          MenuButton(
                            trailing: Text('Ctrl+S').textSmall().muted(),
                            onPressed: (ctx) => engine.saveWithDialog(),
                            child: const Text('Save'),
                          ),
                          MenuButton(
                            trailing: Text('Ctrl+Shift+S').textSmall().muted(),
                            onPressed: (ctx) => engine.saveAsWithDialog(),
                            child: const Text('Save As...'),
                          ),
                          const MenuDivider(),
                          MenuButton(
                            onPressed: (ctx) {},
                            child: const Text('Export'),
                          ),
                        ],
                        child: _TopMenuText('File', scale: scale),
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
                        child: _TopMenuText('Edit', scale: scale),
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
                        child: _TopMenuText('Layer', scale: scale),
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
                        child: _TopMenuText('Selection', scale: scale),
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
                        child: _TopMenuText('Effects', scale: scale),
                      ),
                      MenuButton(
                        subMenu: [
                          MenuButton(
                            trailing: dockState.toolsVisible
                                ? const Icon(Icons.check, size: 16)
                                : null,
                            onPressed: (ctx) => dockController.togglePanel(
                              EditorDockPanelId.tools,
                            ),
                            child: const Text('Tools'),
                          ),
                          MenuButton(
                            trailing: dockState.viewportVisible
                                ? const Icon(Icons.check, size: 16)
                                : null,
                            onPressed: (ctx) => dockController.togglePanel(
                              EditorDockPanelId.viewport,
                            ),
                            child: const Text('Viewport'),
                          ),
                          MenuButton(
                            trailing: dockState.timelineVisible
                                ? const Icon(Icons.check, size: 16)
                                : null,
                            onPressed: (ctx) => dockController.togglePanel(
                              EditorDockPanelId.timeline,
                            ),
                            child: const Text('Timeline'),
                          ),
                          MenuButton(
                            trailing: dockState.propertiesVisible
                                ? const Icon(Icons.check, size: 16)
                                : null,
                            onPressed: (ctx) => dockController.togglePanel(
                              EditorDockPanelId.properties,
                            ),
                            child: const Text('Properties'),
                          ),
                          const MenuDivider(),
                          MenuButton(
                            onPressed: (ctx) => dockController.resetLayout(),
                            child: const Text('Reset Layout'),
                          ),
                        ],
                        child: _TopMenuText('Windows', scale: scale),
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
                        child: _TopMenuText('Help', scale: scale),
                      ),
                    ],
                  ),
                ),
              ),
            ),
          ],
        ),
      ),
    );
  }
}

class _TopMenuText extends StatelessWidget {
  final String text;
  final double scale;

  const _TopMenuText(this.text, {this.scale = 1.0});

  @override
  Widget build(BuildContext context) {
    return SizedBox(
      height: AppDims.topBarHeight * scale,
      child: Center(
        child: Padding(
          padding: EdgeInsets.symmetric(horizontal: AppDims.panelPadLg * scale),
          child: Text(
            text,
            textAlign: TextAlign.center,
            style: context.menuLabelTextStyle,
          ),
        ),
      ),
    );
  }
}
