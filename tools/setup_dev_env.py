#!/usr/bin/env python3
"""Generate local machine-specific dev and agent-tooling config files.

Reads templates from tools/templates/ and writes:
  - clangd-workspaces.json
  - .mcp.json
  - .codex/config.toml
  - opencode.jsonc

All four output files are gitignored so each developer's paths stay local.
"""

from __future__ import annotations

import argparse
import json
import os
import platform
import shutil
import subprocess
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
TEMPLATES_DIR = Path(__file__).resolve().parent / "templates"


def to_posix(path: str | Path) -> str:
    return str(path).replace("\\", "/")


def find_clangd(explicit: str | None) -> str:
    if explicit:
        return to_posix(explicit)
    on_path = shutil.which("clangd")
    if on_path:
        return to_posix(on_path)

    system = platform.system()
    candidates: list[Path] = []
    if system == "Windows":
        candidates = [
            Path("C:/Program Files/LLVM/bin/clangd.exe"),
            Path("D:/LLVM/bin/clangd.exe"),
            Path("H:/LLVM/bin/clangd.exe"),
        ]
    elif system == "Darwin":
        candidates = [
            Path("/opt/homebrew/opt/llvm/bin/clangd"),
            Path("/usr/local/opt/llvm/bin/clangd"),
        ]
    else:
        candidates = [Path("/usr/bin/clangd"), Path("/usr/local/bin/clangd")]

    for candidate in candidates:
        if candidate.is_file():
            return to_posix(candidate)
    return "clangd"


def find_vs_install_path() -> Path | None:
    if platform.system() != "Windows":
        return None
    pf86 = os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)")
    vswhere = Path(pf86) / "Microsoft Visual Studio" / "Installer" / "vswhere.exe"
    if not vswhere.is_file():
        return None
    try:
        out = subprocess.check_output(
            [str(vswhere), "-latest", "-products", "*", "-property", "installationPath"],
            text=True,
            stderr=subprocess.DEVNULL,
        ).strip()
        return Path(out) if out else None
    except (subprocess.SubprocessError, OSError):
        return None


def find_query_drivers(clangd_path: str) -> str:
    drivers: list[str] = []
    vs_path = find_vs_install_path()
    if vs_path:
        drivers.append(f"{to_posix(vs_path)}/VC/Tools/MSVC/*/bin/Hostx64/x64/cl.exe")

    clangd_dir = Path(clangd_path).parent if "/" in clangd_path or "\\" in clangd_path else None
    exe_suffix = ".exe" if platform.system() == "Windows" else ""
    for compiler in (f"clang++{exe_suffix}", f"clang{exe_suffix}"):
        if clangd_dir and (clangd_dir / compiler).is_file():
            drivers.append(to_posix(clangd_dir / compiler))
        else:
            found = shutil.which(compiler)
            if found:
                drivers.append(to_posix(found))

    return ",".join(drivers)


def find_renderdoc_module_path(explicit: str | None) -> str:
    if explicit:
        p = Path(explicit)
        pymodules = p / "pymodules"
        if pymodules.is_dir():
            return f"{to_posix(pymodules)};{to_posix(p)}"
        return to_posix(p)

    env_val = os.environ.get("RENDERDOC_MODULE_PATH", "").strip()
    if env_val:
        return to_posix(env_val)

    if platform.system() == "Windows":
        candidates = [
            Path("C:/Program Files/RenderDoc"),
            Path("D:/renderdoc/x64/Release"),
            Path("C:/renderdoc/x64/Release"),
        ]
        for candidate in candidates:
            pymodules = candidate / "pymodules"
            if pymodules.is_dir():
                return f"{to_posix(pymodules)};{to_posix(candidate)}"

    return ""


def read_existing_minimax_key(explicit: str | None) -> str:
    if explicit:
        return explicit
    env_key = os.environ.get("MINIMAX_API_KEY", "").strip()
    if env_key:
        return env_key
    mcp_file = REPO_ROOT / ".mcp.json"
    if mcp_file.is_file():
        try:
            data = json.loads(mcp_file.read_text(encoding="utf-8"))
            key = (
                data.get("mcpServers", {})
                .get("minimax", {})
                .get("env", {})
                .get("MINIMAX_API_KEY", "")
            )
            if key and key != "YOUR_MINIMAX_API_KEY":
                return key
        except (OSError, json.JSONDecodeError):
            pass
    return "YOUR_MINIMAX_API_KEY"


def render_template(template_name: str, replacements: dict[str, str]) -> str:
    content = (TEMPLATES_DIR / template_name).read_text(encoding="utf-8")
    for key, value in replacements.items():
        content = content.replace(f"{{{{{key}}}}}", value)
    return content


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--clangd", help="Explicit path to clangd executable")
    parser.add_argument("--renderdoc", help="Explicit path to RenderDoc release/install directory")
    parser.add_argument("--minimax-key", help="Minimax API key for .mcp.json")
    parser.add_argument("--dry-run", action="store_true", help="Print detected values without writing files")
    args = parser.parse_args()

    repo_root = to_posix(REPO_ROOT)
    clangd_path = find_clangd(args.clangd)
    query_drivers = find_query_drivers(clangd_path)
    clangd_args = "--background-index"
    if query_drivers:
        clangd_args = f"{clangd_args} --query-driver={query_drivers}"
    renderdoc_path = find_renderdoc_module_path(args.renderdoc)
    minimax_key = read_existing_minimax_key(args.minimax_key)

    replacements = {
        "REPO_ROOT": repo_root,
        "CLANGD_PATH": clangd_path,
        "CLANGD_ARGS": clangd_args,
        "RENDERDOC_MODULE_PATH": renderdoc_path,
        "MINIMAX_API_KEY": minimax_key,
    }

    outputs = {
        REPO_ROOT / "clangd-workspaces.json": "clangd-workspaces.json.tmpl",
        REPO_ROOT / ".mcp.json": "mcp.json.tmpl",
        REPO_ROOT / ".codex" / "config.toml": "codex_config.toml.tmpl",
        REPO_ROOT / "opencode.jsonc": "opencode.jsonc.tmpl",
    }

    print(f"REPO_ROOT             = {repo_root}")
    print(f"CLANGD_PATH           = {clangd_path}")
    print(f"CLANGD_ARGS           = {clangd_args}")
    print(f"RENDERDOC_MODULE_PATH = {renderdoc_path or '(not found)'}")

    if args.dry_run:
        print("\nDry run: no files written.")
        return 0

    for dest, tmpl in outputs.items():
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_text(render_template(tmpl, replacements), encoding="utf-8")
        print(f"Wrote {dest.relative_to(REPO_ROOT)}")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
