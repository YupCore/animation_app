import 'dart:async';

import 'package:animation_app/features/editor_shell/application/top_menu_controller.dart';
import 'package:animation_app/features/editor_shell/application/editor_dock_controller.dart';
import 'package:animation_app/features/editor_shell/application/project_startup_controller.dart';
import 'package:animation_app/features/editor_shell/domain/editor_dock_models.dart';
import 'package:animation_app/features/editor_shell/domain/top_menu_models.dart';
import 'package:animation_app/features/editor_shell/presentation/project_settings_dialog.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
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
    final menuGroups = ref.watch(topMenuGroupsProvider);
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
                      for (final group in menuGroups)
                        _buildMenuGroup(
                          context,
                          ref,
                          group,
                          actions,
                          dockState,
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

  MenuButton _buildMenuGroup(
    BuildContext context,
    WidgetRef ref,
    TopMenuGroup group,
    TopMenuController actions,
    EditorDockState dockState,
  ) {
    return MenuButton(
      subMenu: [
        for (final item in group.items)
          _buildMenuItem(context, ref, item, actions, dockState),
      ],
      child: _TopMenuText(group.label, scale: scale),
    );
  }

  MenuItem _buildMenuItem(
    BuildContext context,
    WidgetRef ref,
    TopMenuItem item,
    TopMenuController actions,
    EditorDockState dockState,
  ) {
    if (item.divider) {
      return const MenuDivider();
    }

    final action = item.action;
    final trailing = switch (action) {
      TopMenuActionId.toggleToolsPanel =>
        dockState.toolsVisible ? const Icon(Icons.check, size: 16) : null,
      TopMenuActionId.toggleViewportPanel =>
        dockState.viewportVisible ? const Icon(Icons.check, size: 16) : null,
      TopMenuActionId.toggleTimelinePanel =>
        dockState.timelineVisible ? const Icon(Icons.check, size: 16) : null,
      TopMenuActionId.togglePropertiesPanel =>
        dockState.propertiesVisible ? const Icon(Icons.check, size: 16) : null,
      TopMenuActionId.toggleMediaPanel =>
        dockState.mediaVisible ? const Icon(Icons.check, size: 16) : null,
      TopMenuActionId.toggleEffectsPanel =>
        dockState.effectsVisible ? const Icon(Icons.check, size: 16) : null,
      _ when item.shortcut != null => Text(item.shortcut!).textSmall().muted(),
      _ => null,
    };
    return MenuButton(
      trailing: trailing,
      onPressed: item.enabled && action != null
          ? (ctx) {
              if (action == TopMenuActionId.projectSettings) {
                final settings = ref
                    .read(engineServiceProvider)
                    .projectSettings;
                if (settings == null) {
                  return;
                }
                ref
                    .read(projectStartupControllerProvider.notifier)
                    .clearError();
                showDialog<void>(
                  context: context,
                  builder: (context) =>
                      ProjectSettingsDialog(initialSettings: settings),
                );
                return;
              }
              unawaited(actions.run(action));
            }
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
