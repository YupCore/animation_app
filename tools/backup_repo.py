#!/usr/bin/env python3
"""Zip the whole repository, skipping anything matched by .gitignore.

For ad-hoc backups. Reads .gitignore from the repo root and any nested
.gitignore files, then excludes anything they match - same semantics as
git itself, so a backup is roughly equivalent to a clean working tree.

Usage:
    python tools/backup_repo.py
    python tools/backup_repo.py -o my_backup.zip
    python tools/backup_repo.py --dry-run --show-skipped
"""

from __future__ import annotations

import argparse
import sys
import zipfile
from datetime import datetime
from pathlib import Path

import pathspec


REPO_ROOT = Path(__file__).resolve().parents[1]
BACKUP_DIR = REPO_ROOT / "backups"
ALWAYS_IGNORE: tuple[str, ...] = (".git/",)


def load_patterns(repo_root: Path) -> list[str]:
    """Read every .gitignore, prefixing nested ones with their dir.

    Returns a flat list of gitwildmatch patterns usable by pathspec.
    """
    patterns: list[str] = list(ALWAYS_IGNORE)
    seen: set[Path] = set()
    candidates = [repo_root / ".gitignore", *repo_root.rglob(".gitignore")]
    for gi in candidates:
        if not gi.is_file():
            continue
        rp = gi.resolve()
        if rp in seen:
            continue
        seen.add(rp)

        rel_dir = gi.relative_to(repo_root).parent.as_posix()
        for raw in gi.read_text(encoding="utf-8").splitlines():
            line = raw.rstrip().strip()
            if not line or line.startswith("#"):
                continue
            if rel_dir and rel_dir != ".":
                # A pattern in a nested .gitignore is relative to that dir.
                # Prefix it so it matches against full repo-relative paths.
                if line.startswith("!"):
                    patterns.append(f"!{rel_dir}/{line[1:]}")
                elif line.startswith("/"):
                    patterns.append(f"{rel_dir}/{line[1:]}")
                else:
                    patterns.append(f"{rel_dir}/{line}")
            else:
                patterns.append(line)
    return patterns


def iter_repo_files(
    repo_root: Path,
    skip_dirs: set[Path],
    skip_files: set[Path],
):
    """Yield every regular file under repo_root, ordered, skipping the
    requested subtrees and files. Skipping at the directory level means we
    never even descend into, e.g., a previous backup folder.
    """
    for path in sorted(repo_root.rglob("*")):
        rp = path.resolve()
        if rp in skip_files:
            continue
        if any(parent in skip_dirs for parent in path.parents):
            continue
        if not path.is_file():
            continue
        yield path


def make_output_path(output: Path | None) -> Path:
    if output is not None:
        return output
    BACKUP_DIR.mkdir(exist_ok=True)
    stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    return BACKUP_DIR / f"animation_app_{stamp}.zip"


def parse_args() -> argparse.Namespace:
    p = argparse.ArgumentParser(
        description="Zip the whole repository, skipping anything in .gitignore."
    )
    p.add_argument(
        "-o", "--output", type=Path, default=None,
        help="Output zip path (default: backups/animation_app_<timestamp>.zip).",
    )
    p.add_argument(
        "--dry-run", action="store_true",
        help="Print what would be included; don't write the archive.",
    )
    p.add_argument(
        "--show-skipped", action="store_true",
        help="With --dry-run, also list the ignored paths.",
    )
    p.add_argument(
        "--compression", type=int, default=6, choices=range(0, 10),
        help="ZIP_DEFLATED level 0-9 (default 6).",
    )
    return p.parse_args()


def main() -> int:
    args = parse_args()

    patterns = load_patterns(REPO_ROOT)
    spec = pathspec.PathSpec.from_lines("gitwildmatch", patterns)

    output = make_output_path(args.output)

    # Never include a previous backup sitting in the default backup dir,
    # and never include the archive we are about to write.
    skip_dirs: set[Path] = set()
    skip_files: set[Path] = set()
    if BACKUP_DIR.is_dir():
        skip_dirs.add(BACKUP_DIR.resolve())
    if not args.dry_run:
        skip_files.add(output.resolve())

    included: list[Path] = []
    skipped = 0
    bytes_raw = 0
    for path in iter_repo_files(REPO_ROOT, skip_dirs, skip_files):
        rel = path.relative_to(REPO_ROOT).as_posix()
        if spec.match_file(rel):
            if args.dry_run and args.show_skipped:
                print(f"  skip  {rel}")
            skipped += 1
            continue
        if args.dry_run:
            print(f"  add   {rel}")
        included.append(path)
        bytes_raw += path.stat().st_size

    if args.dry_run:
        print(
            f"\nWould include {len(included)} files "
            f"({bytes_raw / 1024 / 1024:.1f} MB raw), "
            f"skip {skipped} paths."
        )
        return 0

    output.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(
        output, "w", zipfile.ZIP_DEFLATED, compresslevel=args.compression
    ) as zf:
        for path in included:
            zf.write(path, path.relative_to(REPO_ROOT).as_posix())

    size_mb = output.stat().st_size / 1024 / 1024
    print(f"Backed up {len(included)} files, skipped {skipped} ignored paths")
    print(f"Raw size:    {bytes_raw / 1024 / 1024:.1f} MB")
    print(f"Archive:     {output}  ({size_mb:.1f} MB)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
