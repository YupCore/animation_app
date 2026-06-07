from __future__ import annotations

import argparse
import sys
from pathlib import Path


LISTING_FILES: list[tuple[str, str]] = [
    # Infrastructure / bridge
    ("EngineCore/CMakeLists.txt", "CMakeLists.txt"),
    
    # Composition / rendering core
    ("EngineCore/src/rendering/composition/composition_renderer.cpp", "composition_renderer.cpp"),
    ("EngineCore/src/rendering/composition/layer_composite_pass.cpp", "layer_composite_pass.cpp"),

    # Paint / brush engine
    ("EngineCore/src/rendering/raster/paint_layer_runtime.cpp", "paint_layer_runtime.cpp"),
    ("EngineCore/src/brush_engine/stroke_pipeline.cpp", "stroke_pipeline.cpp"),
    ("EngineCore/assets/shaders/brush.frag", "brush.frag"),

    # Media import / export
    ("EngineCore/src/io/media/media_decode_session.cpp", "media_decode_session.cpp"),
    ("EngineCore/src/io/media/media_export_session.cpp", "media_export_session.cpp"),
    ("EngineCore/assets/shaders/nv12_to_rgba.frag", "nv12_to_rgba.frag"),

    # Preview / interaction
    ("EngineCore/src/gpu/readback_pbo_ring.cpp", "readback_pbo_ring.cpp"),
    ("EngineCore/src/rendering/overlays/transform_overlay_controller.cpp", "transform_overlay_controller.cpp"),

    # Flutter UI / timeline
    ("lib/app.dart", "app.dart"),
    ("lib/features/timeline/application/timeline_panel_controller.dart", "timeline_panel_controller.dart"),

    # Engine core / lifecycle
    ("EngineCore/src/engine/engine_instance.cpp", "engine_instance.cpp"),

    # Renderer orchestrator
    ("EngineCore/src/rendering/renderer.cpp", "renderer.cpp"),

    # Project persistence
    ("EngineCore/src/io/project/project_io.cpp", "project_io.cpp"),

    # Flutter viewport UI
    ("lib/features/viewport/presentation/viewport_panel.dart", "viewport_panel.dart"),

    # Gizmo overlay / interaction
    ("EngineCore/src/rendering/overlays/gizmo_overlay.cpp", "gizmo_overlay.cpp"),
]


def looks_like_repo_root(path: Path) -> bool:
    return (
        (path / "EngineCore").is_dir()
        and (path / "lib").is_dir()
        and (path / "windows").is_dir()
    )


def find_repo_root(start: Path) -> Path:
    start = start.resolve()

    # Case 1: launched from repository root.
    if looks_like_repo_root(start):
        return start

    # Case 2: launched from EngineCore root.
    if start.name == "EngineCore" and looks_like_repo_root(start.parent):
        return start.parent

    # Case 3: launched from a subdirectory.
    for parent in [start, *start.parents]:
        if looks_like_repo_root(parent):
            return parent

    raise FileNotFoundError(
        "Could not find repository root. Run this script from the repository root "
        "or from the EngineCore directory."
    )


def read_text_file(path: Path) -> str:
    # utf-8-sig removes BOM if present, useful for some CMake/text files.
    try:
        return path.read_text(encoding="utf-8-sig")
    except UnicodeDecodeError:
        # Fallback for accidental Windows-encoded text.
        return path.read_text(encoding="cp1251", errors="replace")


def normalize_code_text(text: str) -> str:
    # Normalize line endings for stable output.
    text = text.replace("\r\n", "\n").replace("\r", "\n")

    # Avoid excessive trailing empty lines in each listing.
    return text.rstrip() + "\n"


def make_listing_title(index: int, display_name: str, relative_path: str) -> str:
    # Format close to the diploma example.
    # Keeps basename readable, but also includes path so the file is identifiable.
    if "/" in relative_path:
        return f"Лістинг А.{index}  –\t{display_name} ({relative_path})"
    return f"Лістинг А.{index}  –\t{display_name}"


def generate_appendix_text(repo_root: Path) -> tuple[str, list[str]]:
    chunks: list[str] = []
    missing: list[str] = []

    for index, (relative_path, display_name) in enumerate(LISTING_FILES, start=1):
        file_path = repo_root / relative_path
        title = make_listing_title(index, display_name, relative_path)

        chunks.append(title)
        chunks.append("")

        if not file_path.is_file():
            missing.append(relative_path)
            chunks.append(f"[ФАЙЛ НЕ ЗНАЙДЕНО: {relative_path}]")
            chunks.append("")
            continue

        content = normalize_code_text(read_text_file(file_path))
        chunks.append(content)
        chunks.append("")
        print(len(content.splitlines()))

    return "\n".join(chunks).rstrip() + "\n", missing


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Generate diploma appendix listings from selected AnimationAPP source files."
    )
    parser.add_argument(
        "-o",
        "--output",
        default="appendix_a_listings.txt",
        help="Output .txt file path. Default: appendix_a_listings.txt",
    )
    parser.add_argument(
        "--root",
        default=None,
        help="Repository root path. Optional; auto-detected by default.",
    )

    args = parser.parse_args()

    try:
        repo_root = Path(args.root).resolve() if args.root else find_repo_root(Path.cwd())
    except FileNotFoundError as error:
        print(f"Error: {error}", file=sys.stderr)
        return 1

    output_path = Path(args.output)
    if not output_path.is_absolute():
        output_path = repo_root / output_path

    appendix_text, missing = generate_appendix_text(repo_root)

    # utf-8-sig helps Microsoft Word correctly detect Ukrainian text.
    output_path.write_text(appendix_text, encoding="utf-8-sig")

    print(f"Repository root: {repo_root}")
    print(f"Generated: {output_path}")
    print(f"Listings: {len(LISTING_FILES)}")

    if missing:
        print()
        print("Missing files:")
        for item in missing:
            print(f"  - {item}")
        return 2

    return 0


if __name__ == "__main__":
    raise SystemExit(main())