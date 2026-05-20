enum ProjectWindowKind { create, createComposition, compositionSettings }

class ProjectStartupState {
  const ProjectStartupState({
    this.busy = false,
    this.errorMessage,
    this.activeWindow,
  });

  final bool busy;
  final String? errorMessage;
  final ProjectWindowKind? activeWindow;

  ProjectStartupState copyWith({
    bool? busy,
    String? Function()? errorMessage,
    ProjectWindowKind? Function()? activeWindow,
  }) {
    return ProjectStartupState(
      busy: busy ?? this.busy,
      errorMessage: errorMessage != null ? errorMessage() : this.errorMessage,
      activeWindow: activeWindow != null ? activeWindow() : this.activeWindow,
    );
  }
}
