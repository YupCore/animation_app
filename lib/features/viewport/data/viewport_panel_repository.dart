import 'package:animation_app/features/viewport/domain/viewport_panel_state.dart';
import 'package:riverpod_annotation/riverpod_annotation.dart';

part 'viewport_panel_repository.g.dart';

@Riverpod(keepAlive: true)
ViewportPanelRepository viewportPanelRepository(Ref ref) =>
    const InMemoryViewportPanelRepository();

abstract interface class ViewportPanelRepository {
  ViewportPanelState initialState();

  ViewportPanelState setActiveTab(ViewportPanelState current, ViewportTabId tab);
}

class InMemoryViewportPanelRepository implements ViewportPanelRepository {
  const InMemoryViewportPanelRepository();

  @override
  ViewportPanelState initialState() => ViewportPanelState.initial();

  @override
  ViewportPanelState setActiveTab(ViewportPanelState current, ViewportTabId tab) {
    if (current.activeTab == tab) {
      return current;
    }
    return current.copyWith(activeTab: tab);
  }
}

