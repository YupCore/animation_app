class ProjectSessionState {
  const ProjectSessionState({this.lastProjectPath});

  final String? lastProjectPath;

  bool get hasLastProjectPath =>
      lastProjectPath != null && lastProjectPath!.trim().isNotEmpty;
}
