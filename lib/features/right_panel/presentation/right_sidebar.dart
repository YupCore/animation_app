import 'package:animation_app/features/right_panel/application/right_panel_controller.dart';
import 'package:animation_app/features/right_panel/application/right_panel_brush_controller.dart';
import 'package:animation_app/features/right_panel/domain/right_panel_state.dart';
import 'package:animation_app/features/right_panel/presentation/brush_properties_panel.dart';
import 'package:animation_app/features/toolbar/application/toolbar_controller.dart';
import 'package:animation_app/features/toolbar/domain/toolbar_models.dart';
import 'package:animation_app/shared/engine/engine_service.dart';
import 'package:animation_app/shared/theme/app_colors.dart';
import 'package:animation_app/shared/theme/app_dimensions.dart';
import 'package:animation_app/shared/theme/app_typography.dart';
import 'package:animation_app/shared/theme/icons.dart';
import 'package:animation_app/shared/ui/editor_panel_header.dart';
import 'package:animation_app/shared/ui/editor_tab_button.dart';
import 'package:flutter_svg/flutter_svg.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:shadcn_flutter/shadcn_flutter.dart';

enum ToolPropertiesKind { brush, eraser, generic }

ToolPropertiesKind resolveToolPropertiesKind(ToolId tool) {
  switch (tool) {
    case ToolId.brush:
      return ToolPropertiesKind.brush;
    case ToolId.eraser:
      return ToolPropertiesKind.eraser;
    default:
      return ToolPropertiesKind.generic;
  }
}

class RightSidebar extends ConsumerStatefulWidget {
  const RightSidebar({super.key, this.width});

  final double? width;

  @override
  ConsumerState<RightSidebar> createState() => _RightSidebarState();
}

class _RightSidebarState extends ConsumerState<RightSidebar> {
  @override
  void initState() {
    super.initState();
    ref.listenManual(
      engineServiceProvider.select((state) => state.initialized),
      (_, initialized) {
        if (initialized) {
          ref
              .read(rightPanelBrushControllerProvider.notifier)
              .initializeIfReady();
        }
      },
    );

    ref.listenManual(
      toolbarControllerProvider.select((state) => state.primary),
      (_, color) {
        ref
            .read(rightPanelBrushControllerProvider.notifier)
            .syncPrimaryColor(color);
      },
    );
  }

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);
    final activeTab = ref.watch(
      rightPanelControllerProvider.select((state) => state.activeTab),
    );
    final selectedTool = ref.watch(
      toolbarControllerProvider.select((state) => state.selectedTool),
    );
    ref.read(rightPanelBrushControllerProvider.notifier).initializeIfReady();

    return SizedBox(
      width: widget.width,
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.stretch,
        children: [
          _RightPanelHeader(
            activeTab: activeTab,
            onTabChanged: (tab) => ref
                .read(rightPanelControllerProvider.notifier)
                .setActiveTab(tab),
          ),
          Expanded(
            child: ColoredBox(
              color: colors.panel,
              child: _RightPanelBody(
                activeTab: activeTab,
                selectedTool: selectedTool,
              ),
            ),
          ),
        ],
      ),
    );
  }
}

class _RightPanelBody extends StatelessWidget {
  const _RightPanelBody({required this.activeTab, required this.selectedTool});

  final RightPanelTab activeTab;
  final ToolId selectedTool;

  @override
  Widget build(BuildContext context) {
    if (activeTab == RightPanelTab.media) {
      return const Center(child: Text('Media panel content scaffold'));
    }
    if (activeTab == RightPanelTab.effects) {
      return const Center(child: Text('Effects properties scaffold'));
    }

    final kind = resolveToolPropertiesKind(selectedTool);
    if (kind == ToolPropertiesKind.brush) {
      return const BrushPropertiesPanel();
    }
    if (kind == ToolPropertiesKind.eraser) {
      return const Center(child: Text('Eraser properties scaffold'));
    }
    return Center(
      child: Text('No properties mapped for ${selectedTool.name} yet'),
    );
  }
}

class _RightPanelHeader extends StatelessWidget {
  final RightPanelTab activeTab;
  final ValueChanged<RightPanelTab> onTabChanged;

  const _RightPanelHeader({
    required this.activeTab,
    required this.onTabChanged,
  });

  @override
  Widget build(BuildContext context) {
    final colors = ColorScheme.of(context);

    return EditorPanelHeader(
      height: AppDims.editorTabBarHeight,
      color: colors.rightPanelHeader,
      padding: const EdgeInsets.symmetric(
        horizontal: AppDims.panelPad,
        vertical: AppDims.gapSm / 2,
      ),
      child: Row(
        children: [
          EditorTabButton(
            selected: activeTab == RightPanelTab.properties,
            height: AppDims.rightPanelTabHeight,
            padding: const EdgeInsets.only(
              left: AppDims.panelPadMd,
              right: AppDims.panelPad,
            ),
            alignment: Alignment.centerLeft,
            borderRadius: AppDims.radiusSm,
            activeColor: colors.rightPanelTabActive,
            inactiveColor: colors.rightPanelTabInactive,
            onPressed: () => onTabChanged(RightPanelTab.properties),
            child: Row(
              mainAxisSize: MainAxisSize.min,
              children: [
                Icon(Icons.settings_input_component, size: 22),
                const SizedBox(width: AppDims.panelPadLg),
                Text(
                  'Properties',
                  style: context.rightPanelHeaderTextStyle.copyWith(
                    fontSize: 14,
                  ),
                ),
              ],
            ),
          ),
          const SizedBox(width: AppDims.gapSm),
          EditorTabButton(
            selected: activeTab == RightPanelTab.media,
            width: AppDims.rightPanelTabHeight,
            height: AppDims.rightPanelTabHeight,
            borderRadius: AppDims.radiusSm,
            activeColor: colors.rightPanelTabActive,
            inactiveColor: colors.rightPanelTabInactive,
            onPressed: () => onTabChanged(RightPanelTab.media),
            child: SvgPicture.asset(CustomIcon.picture, width: 22, height: 22),
          ),
          const SizedBox(width: AppDims.gapSm),
          EditorTabButton(
            selected: activeTab == RightPanelTab.effects,
            width: AppDims.rightPanelTabHeight,
            height: AppDims.rightPanelTabHeight,
            borderRadius: AppDims.radiusSm,
            activeColor: colors.rightPanelTabActive,
            inactiveColor: colors.rightPanelTabInactive,
            onPressed: () => onTabChanged(RightPanelTab.effects),
            child: SvgPicture.asset(CustomIcon.fx, width: 16, height: 16),
          ),
        ],
      ),
    );
  }
}
