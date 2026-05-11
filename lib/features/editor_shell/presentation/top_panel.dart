import 'package:animation_app/features/editor_shell/application/top_menu_controller.dart';
import 'package:animation_app/features/editor_shell/application/editor_dock_controller.dart';
import 'package:animation_app/features/editor_shell/domain/top_menu_models.dart';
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
    final dockState = ref.watch(editorDockControllerProvider);
    final actions = ref.read(topMenuControllerProvider);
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
                      for (final group in topMenuGroups)
                        _buildMenuGroup(group, actions),
                      MenuButton(
                        subMenu: [
                          MenuButton(
                            trailing: dockState.toolsVisible
                                ? const Icon(Icons.check, size: 16)
                                : null,
                            onPressed: (ctx) =>
                                actions.run(TopMenuActionId.toggleToolsPanel),
                            child: const Text('Tools'),
                          ),
                          MenuButton(
                            trailing: dockState.viewportVisible
                                ? const Icon(Icons.check, size: 16)
                                : null,
                            onPressed: (ctx) => actions.run(
                              TopMenuActionId.toggleViewportPanel,
                            ),
                            child: const Text('Viewport'),
                          ),
                          MenuButton(
                            trailing: dockState.timelineVisible
                                ? const Icon(Icons.check, size: 16)
                                : null,
                            onPressed: (ctx) => actions.run(
                              TopMenuActionId.toggleTimelinePanel,
                            ),
                            child: const Text('Timeline'),
                          ),
                          MenuButton(
                            trailing: dockState.propertiesVisible
                                ? const Icon(Icons.check, size: 16)
                                : null,
                            onPressed: (ctx) => actions.run(
                              TopMenuActionId.togglePropertiesPanel,
                            ),
                            child: const Text('Properties'),
                          ),
                          MenuButton(
                            trailing: dockState.mediaVisible
                                ? const Icon(Icons.check, size: 16)
                                : null,
                            onPressed: (ctx) =>
                                actions.run(TopMenuActionId.toggleMediaPanel),
                            child: const Text('Media'),
                          ),
                          MenuButton(
                            trailing: dockState.effectsVisible
                                ? const Icon(Icons.check, size: 16)
                                : null,
                            onPressed: (ctx) =>
                                actions.run(TopMenuActionId.toggleEffectsPanel),
                            child: const Text('Effects'),
                          ),
                          const MenuDivider(),
                          MenuButton(
                            onPressed: (ctx) =>
                                actions.run(TopMenuActionId.resetLayout),
                            child: const Text('Reset Layout'),
                          ),
                        ],
                        child: _TopMenuText('Windows', scale: scale),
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

  MenuButton _buildMenuGroup(TopMenuGroup group, TopMenuController actions) {
    return MenuButton(
      subMenu: [for (final item in group.items) _buildMenuItem(item, actions)],
      child: _TopMenuText(group.label, scale: scale),
    );
  }

  MenuItem _buildMenuItem(TopMenuItem item, TopMenuController actions) {
    if (item.divider) {
      return const MenuDivider();
    }

    final action = item.action;
    final trailing = item.shortcut != null
        ? Text(item.shortcut!).textSmall().muted()
        : null;
    return MenuButton(
      trailing: trailing,
      onPressed: item.enabled && action != null
          ? (ctx) => actions.run(action)
          : null,
      child: Text(item.label ?? ''),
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
