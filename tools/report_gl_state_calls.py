#!/usr/bin/env python3
"""Report direct OpenGL state mutation and object lifetime calls.

This is a Phase 0 guardrail for docs/gl_state_cache_refactor_plan.md. It is
reporting-only by default: it prints current call sites and exits successfully
so the migration can tighten the allowlist later without blocking local work.
"""

from __future__ import annotations

import argparse
import re
from dataclasses import dataclass
from pathlib import Path


STATE_CALLS = (
    "glBindFramebuffer",
    "glBindBuffer",
    "glUseProgram",
    "glViewport",
    "glActiveTexture",
    "glGetIntegerv",
    "glGetBooleanv",
    "glIsEnabled",
    "glDrawBuffers",
)

LIFETIME_CALLS = (
    "glDeleteProgram",
    "glDeleteFramebuffers",
    "glDeleteTextures",
    "glDeleteBuffers",
    "glDeleteVertexArrays",
)

SOURCE_SUFFIXES = {
    ".c",
    ".cc",
    ".cpp",
    ".cxx",
    ".h",
    ".hh",
    ".hpp",
    ".hxx",
}

DEFAULT_SCAN_ROOTS = (
    "EngineCore/include",
    "EngineCore/src",
    "EngineCore/tests",
)

DEFAULT_APPROVED_PREFIXES = (
    "EngineCore/include/gpu/",
    "EngineCore/src/gpu/",
    "EngineCore/tests/",
)

DEFAULT_APPROVED_FILES = (
    "EngineCore/src/rendering/render_debug.cpp",
)


@dataclass(frozen=True)
class Match:
    path: Path
    line: int
    call: str
    text: str
    approved: bool


def repo_root_from_script() -> Path:
    return Path(__file__).resolve().parents[1]


def normalize_rel(path: Path) -> str:
    return path.as_posix()


def is_approved(
    rel_path: str,
    approved_prefixes: tuple[str, ...],
    approved_files: tuple[str, ...],
) -> bool:
    return rel_path in approved_files or any(
        rel_path.startswith(prefix) for prefix in approved_prefixes
    )


def iter_source_files(repo_root: Path, roots: tuple[str, ...]) -> list[Path]:
    files: list[Path] = []
    for root in roots:
        root_path = repo_root / root
        if root_path.is_file() and root_path.suffix in SOURCE_SUFFIXES:
            files.append(root_path)
            continue
        if not root_path.exists():
            continue
        files.extend(
            path
            for path in root_path.rglob("*")
            if path.is_file() and path.suffix in SOURCE_SUFFIXES
        )
    return sorted(set(files))


def strip_block_comments(line: str, in_block_comment: bool) -> tuple[str, bool]:
    output = []
    index = 0
    while index < len(line):
        if in_block_comment:
            end = line.find("*/", index)
            if end == -1:
                return "".join(output), True
            index = end + 2
            in_block_comment = False
            continue

        start = line.find("/*", index)
        if start == -1:
            output.append(line[index:])
            break
        output.append(line[index:start])
        index = start + 2
        in_block_comment = True
    return "".join(output), in_block_comment


def strip_line_comment(line: str) -> str:
    index = line.find("//")
    return line[:index] if index != -1 else line


def collect_matches(
    repo_root: Path,
    roots: tuple[str, ...],
    calls: tuple[str, ...],
    approved_prefixes: tuple[str, ...],
    approved_files: tuple[str, ...],
) -> list[Match]:
    call_pattern = re.compile(r"\b(" + "|".join(re.escape(call) for call in calls) + r")\s*\(")
    matches: list[Match] = []

    for path in iter_source_files(repo_root, roots):
        rel_path = normalize_rel(path.relative_to(repo_root))
        approved = is_approved(rel_path, approved_prefixes, approved_files)
        in_block_comment = False
        for line_number, raw_line in enumerate(
            path.read_text(encoding="utf-8", errors="replace").splitlines(),
            start=1,
        ):
            without_blocks, in_block_comment = strip_block_comments(
                raw_line,
                in_block_comment,
            )
            searchable = strip_line_comment(without_blocks)
            for match in call_pattern.finditer(searchable):
                matches.append(
                    Match(
                        path=Path(rel_path),
                        line=line_number,
                        call=match.group(1),
                        text=raw_line.strip(),
                        approved=approved,
                    )
                )

    return matches


def print_matches(title: str, matches: list[Match]) -> None:
    print(title)
    print("-" * len(title))
    if not matches:
        print("  none")
        print()
        return

    by_path: dict[Path, list[Match]] = {}
    for match in matches:
        by_path.setdefault(match.path, []).append(match)

    for path in sorted(by_path):
        print(f"  {path.as_posix()}")
        for match in by_path[path]:
            print(f"    {match.line}: {match.call}: {match.text}")
    print()


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Report GL state calls that need GpuStateCache migration review.",
    )
    parser.add_argument(
        "--root",
        default=None,
        help="Repository root. Defaults to the parent of this script's directory.",
    )
    parser.add_argument(
        "--scan-root",
        action="append",
        dest="scan_roots",
        help="Repo-relative file or directory to scan. Can be passed multiple times.",
    )
    parser.add_argument(
        "--approved-prefix",
        action="append",
        dest="approved_prefixes",
        help="Repo-relative approved path prefix. Replaces the default allowlist.",
    )
    parser.add_argument(
        "--approved-file",
        action="append",
        dest="approved_files",
        help="Repo-relative approved file. Replaces the default file allowlist.",
    )
    parser.add_argument(
        "--show-approved",
        action="store_true",
        help="Also print state mutation calls already inside approved paths.",
    )
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    repo_root = Path(args.root).resolve() if args.root else repo_root_from_script()
    scan_roots = tuple(args.scan_roots or DEFAULT_SCAN_ROOTS)
    approved_prefixes = tuple(
        prefix.replace("\\", "/").rstrip("/") + "/"
        for prefix in (args.approved_prefixes or DEFAULT_APPROVED_PREFIXES)
    )
    approved_files = tuple(
        file.replace("\\", "/") for file in (args.approved_files or DEFAULT_APPROVED_FILES)
    )

    state_matches = collect_matches(
        repo_root,
        scan_roots,
        STATE_CALLS,
        approved_prefixes,
        approved_files,
    )
    lifetime_matches = collect_matches(
        repo_root,
        scan_roots,
        LIFETIME_CALLS,
        approved_prefixes,
        approved_files,
    )

    unapproved_state = [match for match in state_matches if not match.approved]
    approved_state = [match for match in state_matches if match.approved]

    print(f"Repository: {repo_root}")
    print(f"Scan roots: {', '.join(scan_roots)}")
    print(f"Approved prefixes: {', '.join(approved_prefixes)}")
    print(f"Approved files: {', '.join(approved_files)}")
    print()

    print_matches(
        "Raw GL state calls outside approved paths",
        unapproved_state,
    )

    if args.show_approved:
        print_matches(
            "Raw GL state calls inside approved paths",
            approved_state,
        )

    print_matches(
        "GL object deletion/recreation sites for targeted invalidation review",
        lifetime_matches,
    )

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
