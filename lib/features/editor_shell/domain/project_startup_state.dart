enum ProjectWindowKind { create, createComposition, compositionSettings }

class ProjectStartupState {
  const ProjectStartupState({
    this.busy = false,
    this.restoreCandidateLoading = false,
    this.lastProjectPath,
    this.errorMessage,
    this.activeWindow,
  });

  final bool busy;
  final bool restoreCandidateLoading;
  final String? lastProjectPath;
  final String? errorMessage;
  final ProjectWindowKind? activeWindow;

  ProjectStartupState copyWith({
    bool? busy,
    bool? restoreCandidateLoading,
    String? Function()? lastProjectPath,
    String? Function()? errorMessage,
    ProjectWindowKind? Function()? activeWindow,
  }) {
    return ProjectStartupState(
      busy: busy ?? this.busy,
      restoreCandidateLoading:
          restoreCandidateLoading ?? this.restoreCandidateLoading,
      lastProjectPath: lastProjectPath != null
          ? lastProjectPath()
          : this.lastProjectPath,
      errorMessage: errorMessage != null ? errorMessage() : this.errorMessage,
      activeWindow: activeWindow != null ? activeWindow() : this.activeWindow,
    );
  }
}
