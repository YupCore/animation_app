class ProjectStartupState {
  const ProjectStartupState({this.busy = false, this.errorMessage});

  final bool busy;
  final String? errorMessage;

  ProjectStartupState copyWith({bool? busy, String? Function()? errorMessage}) {
    return ProjectStartupState(
      busy: busy ?? this.busy,
      errorMessage: errorMessage != null ? errorMessage() : this.errorMessage,
    );
  }
}
