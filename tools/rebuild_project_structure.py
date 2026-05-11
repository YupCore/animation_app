#!/usr/bin/env python3
"""Rebuild a condensed, LLM-friendly project structure index."""

from __future__ import annotations

import argparse
import subprocess
from dataclasses import dataclass, field
from pathlib import Path
from typing import Iterable


DEFAULT_MAX_DEPTH = 5
DEFAULT_MAX_DIRS = 12
DEFAULT_MAX_FILES = 12

ALWAYS_EXCLUDE_PREFIXES = (
    ".git/",
    ".claude/",
    ".dart_tool/",
    "build/",
    "coverage/",
    "EngineCore/out/",
    "EngineCore/build/",
    "EngineCore/include/generated/",
    "ios/",
    "linux/",
    "macos/",
    "lib/shared/proto/generated/",
    "windows/flutter/ephemeral/",
    "windows/flutter/generated_",
    "windows/x64/",
)

ALWAYS_EXCLUDE_MARKERS = (
    "/CMakeFiles/",
    "/Testing/",
)

ALWAYS_EXCLUDE_SUFFIXES = (
    ".g.dart",
    ".pb.dart",
    ".pbenum.dart",
    ".pbjson.dart",
    ".obj",
    ".o",
    ".a",
    ".lib",
    ".dll",
    ".so",
    ".dylib",
    ".exe",
    ".pdb",
    ".pyc",
)

PRIORITY_FILE_NAMES = {
    "AGENTS.md",
    "CLAUDE.md",
    "README.md",
    "README",
    "pubspec.yaml",
    "CMakeLists.txt",
    "main.dart",
}

PREFERRED_EXTENSIONS = {
    ".md",
    ".dart",
    ".yaml",
    ".yml",
    ".json",
    ".toml",
    ".txt",
    ".py",
    ".ps1",
    ".cmake",
    ".h",
    ".hpp",
    ".c",
    ".cc",
    ".cpp",
    ".m",
    ".mm",
    ".bat",
    ".sh",
}

SUMMARY_ONLY_DIRS = {
    "android",
    "EngineCore/assets/brush_resources",
    "assets/icons",
}

ROOT_NOTES = {
    "EngineCore/": "native renderer, brush engine, bridge ABI, tests, shaders, scripts",
    "lib/": "Flutter editor shell, feature modules, shared engine service, UI tokens",
    "windows/": "current wired host path and Flutter/native plugin glue",
    "assets/": "Flutter app assets",
    "android/": "deferred Flutter host scaffold",
    "test/": "Flutter widget and controller tests",
    "docs/": "repo guidance and generated project index",
    "llms/": "local reference docs used by agents",
}


@dataclass
class Node:
    dirs: dict[str, "Node"] = field(default_factory=dict)
    files: list[str] = field(default_factory=list)
    file_count: int = 0


def run_command(args: list[str], cwd: Path) -> str:
    try:
        result = subprocess.run(
            args,
            cwd=str(cwd),
            check=True,
            capture_output=True,
            text=True,
        )
    except subprocess.CalledProcessError as exc:
        stderr = (exc.stderr or "").strip()
        stdout = (exc.stdout or "").strip()
        details = stderr or stdout or "<no stdout/stderr>"
        cmd = " ".join(args)
        raise RuntimeError(
            f"Command failed (exit {exc.returncode}) in {cwd}: {cmd}\n{details}"
        ) from exc
    return result.stdout.strip()


def detect_repo_root(script_path: Path) -> Path:
    # script_path points to <repo>/tools/rebuild_project_structure.py
    # so parent[1] is the repository root.
    fallback = script_path.parents[1]
    try:
        top = run_command(["git", "rev-parse", "--show-toplevel"], cwd=fallback)
    except RuntimeError:
        return fallback
    return Path(top).resolve()


def collect_paths(repo_root: Path) -> list[str]:
    output = run_command(
        ["git", "ls-files", "--cached", "--others", "--exclude-standard", "--full-name"],
        cwd=repo_root,
    )
    paths = []
    for line in output.splitlines():
        path = line.strip().replace("\\", "/")
        if path and (repo_root / path).exists():
            paths.append(path)
    return paths


def is_noise(path: str) -> bool:
    if path.startswith(ALWAYS_EXCLUDE_PREFIXES):
        return True
    if any(marker in f"/{path}" for marker in ALWAYS_EXCLUDE_MARKERS):
        return True
    if path.endswith(ALWAYS_EXCLUDE_SUFFIXES):
        return True
    return False


def build_tree(paths: Iterable[str]) -> Node:
    root = Node()
    for raw in paths:
        path = raw.strip("/")
        if not path or is_noise(path):
            continue
        parts = path.split("/")
        node = root
        for part in parts[:-1]:
            node = node.dirs.setdefault(part, Node())
        node.files.append(parts[-1])
    compute_counts(root)
    return root


def compute_counts(node: Node) -> int:
    total = len(node.files)
    for child in node.dirs.values():
        total += compute_counts(child)
    node.file_count = total
    return total


def file_rank(name: str) -> tuple[int, int, str]:
    extension = Path(name).suffix.lower()
    return (
        0 if name in PRIORITY_FILE_NAMES else 1,
        0 if extension in PREFERRED_EXTENSIONS else 1,
        name.lower(),
    )


def summarize_roots(tree: Node, max_items: int = 20) -> list[str]:
    entries: list[tuple[str, int, bool]] = []
    for dirname, child in tree.dirs.items():
        entries.append((f"{dirname}/", child.file_count, True))
    for filename in tree.files:
        entries.append((filename, 1, False))

    entries.sort(key=lambda item: (-item[1], item[0].lower()))
    rendered = []
    for name, count, _ in entries[:max_items]:
        note = ROOT_NOTES.get(name)
        suffix = f": {note}" if note else ""
        rendered.append(f"- `{name}` ({count}){suffix}")
    hidden = max(0, len(entries) - max_items)
    if hidden:
        rendered.append(f"- `...` (+{hidden} root entries)")
    return rendered


def render_tree(
    node: Node,
    path: str,
    depth: int,
    max_depth: int,
    max_dirs: int,
    max_files: int,
    output: list[str],
) -> None:
    indent = "  " * depth

    if depth >= max_depth:
        extra_dirs = len(node.dirs)
        extra_files = len(node.files)
        if extra_dirs or extra_files:
            output.append(f"{indent}- `...` ({extra_dirs} dirs, {extra_files} files)")
        return

    dir_items = sorted(node.dirs.items(), key=lambda item: (-item[1].file_count, item[0].lower()))
    file_items = sorted(node.files, key=file_rank)

    shown_dirs = dir_items[:max_dirs]
    shown_files = file_items[:max_files]

    for dirname, child in shown_dirs:
        child_path = f"{path}/{dirname}" if path else dirname
        output.append(f"{indent}- `{dirname}/` ({child.file_count})")
        if child_path not in SUMMARY_ONLY_DIRS:
            render_tree(child, child_path, depth + 1, max_depth, max_dirs, max_files, output)

    for filename in shown_files:
        output.append(f"{indent}- `{filename}`")

    hidden_dirs = len(dir_items) - len(shown_dirs)
    hidden_files = len(file_items) - len(shown_files)
    if hidden_dirs or hidden_files:
        output.append(f"{indent}- `...` (+{hidden_dirs} dirs, +{hidden_files} files)")


def build_markdown(
    repo_root: Path,
    tree: Node,
    max_depth: int,
    max_dirs: int,
    max_files: int,
) -> str:
    lines: list[str] = []
    lines.append("# AnimationAPP Project Index")
    lines.append("")
    lines.append(
        "Condensed navigation map for agents. Built from tracked and unignored files; ignored/build output, generated code, large vendor internals, and deferred iOS/macOS/Linux host scaffolds are omitted. Deferred Android host scaffolding is summarized only."
    )
    lines.append("")
    lines.append("## Agent Entrypoints")
    lines.append("- `AGENTS.md`: required repo instructions and ownership boundaries")
    lines.append("- `docs/flutter_guidance.md`: Flutter architecture and UI guidance")
    lines.append("- `docs/native_core.md`: native engine internals guidance")
    lines.append("- `docs/cpp_flutter_bridge.md`: Flutter/native bridge guidance")
    lines.append("- `llms/shadcdn_flutter/llms-full.txt`: shadcn Flutter reference for shadcn-heavy UI")
    lines.append("")
    lines.append("## Roots")
    lines.extend(summarize_roots(tree))
    lines.append("")
    lines.append("## Tree")
    lines.append(f"_Limits: depth {max_depth}, {max_dirs} dirs/level, {max_files} files/level._")
    lines.append("")
    rendered_tree: list[str] = []
    render_tree(
        node=tree,
        path="",
        depth=0,
        max_depth=max_depth,
        max_dirs=max_dirs,
        max_files=max_files,
        output=rendered_tree,
    )
    lines.extend(rendered_tree or ["- _(no files indexed)_"])
    lines.append("")
    return "\n".join(lines)


def write_outputs(paths: Iterable[Path], content: str) -> None:
    for path in paths:
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8", newline="\n")


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Rebuild condensed project structure docs for LLM agents."
    )
    parser.add_argument("--max-depth", type=int, default=DEFAULT_MAX_DEPTH)
    parser.add_argument("--max-dirs", type=int, default=DEFAULT_MAX_DIRS)
    parser.add_argument("--max-files", type=int, default=DEFAULT_MAX_FILES)
    parser.add_argument(
        "--output",
        action="append",
        default=[],
        help="Custom output path relative to repo root. Can be passed multiple times.",
    )
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    script_path = Path(__file__).resolve()
    repo_root = detect_repo_root(script_path)
    raw_paths = collect_paths(repo_root)
    kept_paths = [path for path in raw_paths if not is_noise(path)]
    tree = build_tree(kept_paths)

    default_outputs = [repo_root / "docs/index.md"]
    if args.output:
        outputs = [repo_root / Path(p) for p in args.output]
    else:
        outputs = default_outputs

    markdown = build_markdown(
        repo_root=repo_root,
        tree=tree,
        max_depth=args.max_depth,
        max_dirs=args.max_dirs,
        max_files=args.max_files,
    )
    write_outputs(outputs, markdown)

    output_list = ", ".join(path.as_posix() for path in outputs)
    print(f"Project structure index rebuilt: {output_list}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
