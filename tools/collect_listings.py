from __future__ import annotations

import argparse
import os
import re
import sys
from pathlib import Path


LISTING_FILES: list[tuple[str, str]] = [
    # Composition / rendering core
    ("EngineCore/src/rendering/composition/composition_renderer.cpp", "composition_renderer.cpp"),

    # Paint / brush engine
    ("EngineCore/assets/shaders/brush.frag", "brush.frag"),

    # Media import / export
    ("EngineCore/src/io/media/media_decode_session.cpp", "media_decode_session.cpp"),
    ("EngineCore/src/io/media/media_export_session.cpp", "media_export_session.cpp"),
    ("EngineCore/assets/shaders/nv12_to_rgba.frag", "nv12_to_rgba.frag"),

    # Preview / interaction
    ("EngineCore/src/gpu/readback_pbo_ring.cpp", "readback_pbo_ring.cpp"),

    # Flutter UI / timeline
    ("lib/features/timeline/application/keyframes/timeline_panel_keyframe_actions.dart", "timeline_panel_keyframe_actions.dart"),

    # Project persistence
    ("EngineCore/src/io/project/project_io.cpp", "project_io.cpp"),

    # Flutter viewport UI
    ("lib/features/viewport/presentation/viewport_panel.dart", "viewport_panel.dart"),
]


# This is intentionally not a real clang-format / dart format replacement.
# It is a listing compressor: it keeps code readable for an appendix while reducing
# line count by collapsing short wrappers, short control blocks, and short wrapped
# argument/parameter lists.
COMPACT_SOURCE_EXTENSIONS = {
    ".c",
    ".cc",
    ".cpp",
    ".cxx",
    ".h",
    ".hh",
    ".hpp",
    ".hxx",
    ".dart",
}

DEFAULT_COMPACT_WIDTH = 118
MAX_WRAPPED_RUN_LINES = 12


_CPP_DART_KEYWORDS_THAT_ARE_NOT_FUNCTIONS = {
    "if",
    "for",
    "while",
    "switch",
    "catch",
    "return",
    "throw",
    "sizeof",
    "alignof",
    "new",
    "delete",
    "case",
}


# Tokens that usually mean a block body is structural and should stay multiline.
_STRUCTURAL_BLOCK_RE = re.compile(r"^(?:class|struct|enum|union|namespace|switch)\b")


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


def strip_c_style_comments(text: str) -> str:
    """Remove C/C++/Dart style comments while preserving strings.

    This is still lightweight, but safer than a regex:
    - keeps regular string/char literals intact;
    - keeps C++ raw strings intact;
    - keeps Dart triple-quoted strings intact;
    - drops full lines that became only comment whitespace.
    """
    text = text.replace("\r\n", "\n").replace("\r", "\n")
    output_lines: list[str] = []
    current_line: list[str] = []
    in_block_comment = False
    in_line_comment = False
    in_single_quote = False
    in_double_quote = False
    in_triple_single = False
    in_triple_double = False
    in_raw_string = False
    raw_string_end = ""
    escaped = False
    line_has_comment = in_block_comment

    def flush_line() -> None:
        nonlocal current_line, line_has_comment
        line_text = "".join(current_line).rstrip()
        if line_text.strip() or not line_has_comment:
            output_lines.append(line_text)
        current_line = []
        line_has_comment = in_block_comment

    def starts_cpp_raw_string(pos: int) -> str | None:
        if text[pos] != "R" or pos + 1 >= len(text) or text[pos + 1] != '"':
            return None
        open_paren = text.find("(", pos + 2, pos + 20)
        if open_paren == -1:
            return None
        delimiter = text[pos + 2 : open_paren]
        # C++ raw string delimiter cannot contain spaces, parentheses or backslashes.
        if any(ch.isspace() or ch in "()\\" for ch in delimiter):
            return None
        return ")" + delimiter + '"'

    i = 0
    while i < len(text):
        if in_block_comment:
            if text[i : i + 2] == "*/":
                in_block_comment = False
                i += 2
            else:
                if text[i] == "\n":
                    flush_line()
                i += 1
            continue

        if in_line_comment:
            if text[i] == "\n":
                in_line_comment = False
                flush_line()
            i += 1
            continue

        if in_raw_string:
            if raw_string_end and text.startswith(raw_string_end, i):
                current_line.append(raw_string_end)
                i += len(raw_string_end)
                in_raw_string = False
                raw_string_end = ""
                continue
            current_line.append(text[i])
            if text[i] == "\n":
                flush_line()
            i += 1
            continue

        if in_triple_single or in_triple_double:
            end = "'''" if in_triple_single else '"""'
            if text.startswith(end, i):
                current_line.append(end)
                i += 3
                in_triple_single = False
                in_triple_double = False
                continue
            current_line.append(text[i])
            if text[i] == "\n":
                flush_line()
            i += 1
            continue

        if in_single_quote:
            current_line.append(text[i])
            if escaped:
                escaped = False
            elif text[i] == "\\":
                escaped = True
            elif text[i] == "'":
                in_single_quote = False
            i += 1
            continue

        if in_double_quote:
            current_line.append(text[i])
            if escaped:
                escaped = False
            elif text[i] == "\\":
                escaped = True
            elif text[i] == '"':
                in_double_quote = False
            i += 1
            continue

        cpp_raw_end = starts_cpp_raw_string(i)
        if cpp_raw_end is not None:
            in_raw_string = True
            raw_string_end = cpp_raw_end
            current_line.append(text[i])
            i += 1
            continue

        if text.startswith("'''", i):
            in_triple_single = True
            current_line.append("'''")
            i += 3
            continue

        if text.startswith('"""', i):
            in_triple_double = True
            current_line.append('"""')
            i += 3
            continue

        if text[i : i + 2] == "//":
            in_line_comment = True
            line_has_comment = True
            i += 2
            continue

        if text[i : i + 2] == "/*":
            in_block_comment = True
            line_has_comment = True
            i += 2
            continue

        if text[i] == "'":
            in_single_quote = True
            current_line.append(text[i])
            i += 1
            continue

        if text[i] == '"':
            in_double_quote = True
            current_line.append(text[i])
            i += 1
            continue

        if text[i] == "\n":
            flush_line()
            i += 1
            continue

        current_line.append(text[i])
        i += 1

    flush_line()
    return "\n".join(output_lines) + ("\n" if text.endswith("\n") else "")


def leading_ws(line: str) -> str:
    return line[: len(line) - len(line.lstrip())]


def is_preprocessor_line(line: str) -> bool:
    return line.lstrip().startswith("#")


def is_probably_multiline_string_line(line: str) -> bool:
    stripped = line.strip()
    return "'''" in stripped or '"""' in stripped or 'R"' in stripped


def mask_strings(line: str) -> str:
    """Return a same-length line with string/char contents replaced by spaces."""
    result: list[str] = []
    in_single = False
    in_double = False
    escaped = False
    i = 0
    while i < len(line):
        ch = line[i]
        if in_single:
            result.append(" ")
            if escaped:
                escaped = False
            elif ch == "\\":
                escaped = True
            elif ch == "'":
                in_single = False
            i += 1
            continue
        if in_double:
            result.append(" ")
            if escaped:
                escaped = False
            elif ch == "\\":
                escaped = True
            elif ch == '"':
                in_double = False
            i += 1
            continue
        if ch == "'":
            in_single = True
            result.append(" ")
            i += 1
            continue
        if ch == '"':
            in_double = True
            result.append(" ")
            i += 1
            continue
        result.append(ch)
        i += 1
    return "".join(result)


def syntax_counts(line: str) -> tuple[int, int, int, int, int, int]:
    masked = mask_strings(line)
    return (
        masked.count("("),
        masked.count(")"),
        masked.count("["),
        masked.count("]"),
        masked.count("{"),
        masked.count("}"),
    )


def has_code_brace(line: str) -> bool:
    masked = mask_strings(line)
    return "{" in masked or "}" in masked


def normalize_inline_spaces(text: str) -> str:
    text = re.sub(r"\s+", " ", text.strip())

    # Remove whitespace just inside brackets.
    text = re.sub(r"([\(\[\{])\s+", r"\1", text)
    text = re.sub(r"\s+([\)\]\}])", r"\1", text)

    # Normalize punctuation common in wrapped argument lists.
    text = re.sub(r"\s+([,;])", r"\1", text)
    text = re.sub(r",\s*", ", ", text)
    text = re.sub(r",\s*([\)\]\}])", r"\1", text)
    text = re.sub(r"\s*::\s*", "::", text)
    text = re.sub(r"\s*->\s*", "->", text)
    text = re.sub(r"\s*\.\s*", ".", text)

    # Keep Dart arrow functions readable. Do not normalize plain `=` here: a
    # blind regex would corrupt `==`, `>=`, `<=`, `!=`, `=>`, and C++ operators.
    text = re.sub(r"\s*=>\s*", " => ", text)
    text = re.sub(r"\s+", " ", text).strip()
    return text


def collapse_empty_lines(lines: list[str]) -> list[str]:
    result: list[str] = []
    empty_seen = 0
    for line in lines:
        if line.strip():
            empty_seen = 0
            result.append(line.rstrip())
        else:
            empty_seen += 1
            if empty_seen <= 1:
                result.append("")
    while result and not result[0].strip():
        result.pop(0)
    while result and not result[-1].strip():
        result.pop()
    return result


def should_keep_line_boundary(left: str, right: str) -> bool:
    left_s = left.strip()
    right_s = right.strip()
    if not left_s or not right_s:
        return True
    if is_preprocessor_line(left_s) or is_preprocessor_line(right_s):
        return True
    if left_s.endswith("\\") or right_s.endswith("\\"):
        return True
    if is_probably_multiline_string_line(left_s) or is_probably_multiline_string_line(right_s):
        return True
    return False


def collapse_next_line_open_braces(lines: list[str], max_width: int) -> list[str]:
    """Convert Allman-style `header` + `{` into `header {` when short."""
    result: list[str] = []
    i = 0
    while i < len(lines):
        if (
            i + 1 < len(lines)
            and lines[i].strip()
            and lines[i + 1].strip() == "{"
            and not should_keep_line_boundary(lines[i], lines[i + 1])
        ):
            combined = f"{lines[i].rstrip()} {{"
            if len(combined) <= max_width:
                result.append(combined)
                i += 2
                continue
        result.append(lines[i])
        i += 1
    return result


def collapse_else_catch_boundaries(lines: list[str], max_width: int) -> list[str]:
    """Convert `}` + `else/catch/finally` into `} else/catch/finally`."""
    result: list[str] = []
    i = 0
    boundary_re = re.compile(r"^(else\b|catch\b|finally\b)")
    while i < len(lines):
        if (
            i + 1 < len(lines)
            and lines[i].strip() == "}"
            and boundary_re.match(lines[i + 1].strip())
            and not should_keep_line_boundary(lines[i], lines[i + 1])
        ):
            indent = leading_ws(lines[i])
            combined = f"{indent}}} {lines[i + 1].strip()}"
            if len(combined) <= max_width:
                result.append(combined)
                i += 2
                continue
        result.append(lines[i])
        i += 1
    return result


def is_simple_statement(line: str) -> bool:
    stripped = line.strip()
    if not stripped:
        return False
    if is_preprocessor_line(stripped):
        return False
    if stripped in {"{", "}"}:
        return False
    if stripped.startswith(("case ", "default:", "public:", "private:", "protected:")):
        return False
    if has_code_brace(stripped):
        return False
    if is_probably_multiline_string_line(stripped):
        return False
    return True


def looks_like_collapsible_block_header(line: str) -> bool:
    stripped = line.strip()
    if not stripped.endswith("{"):
        return False
    head = stripped[:-1].strip()
    if not head:
        return False
    if is_preprocessor_line(head):
        return False
    if _STRUCTURAL_BLOCK_RE.match(head):
        return False
    if head.startswith(("case ", "default:")):
        return False

    # Common control blocks.
    if re.match(r"^(?:if|for|while|else|do|try|catch|finally)\b", head):
        return True

    # Function / method / constructor style block. This is what removes many tiny
    # wrapper methods from the appendix without deleting them from source.
    if ")" in head and not head.startswith(tuple(_CPP_DART_KEYWORDS_THAT_ARE_NOT_FUNCTIONS)):
        return True

    return False


def collapse_simple_blocks(lines: list[str], max_width: int) -> list[str]:
    result: list[str] = []
    i = 0
    while i < len(lines):
        # Empty block: `foo() {` + `}` -> `foo() {}`.
        if (
            i + 1 < len(lines)
            and looks_like_collapsible_block_header(lines[i])
            and lines[i + 1].strip() == "}"
        ):
            combined = f"{lines[i].rstrip()} }}"
            combined = combined.replace("{ }", "{}")
            if len(combined) <= max_width:
                result.append(combined)
                i += 2
                continue

        # Single-statement block: `foo() {` + `return x;` + `}` -> one line.
        if (
            i + 2 < len(lines)
            and looks_like_collapsible_block_header(lines[i])
            and is_simple_statement(lines[i + 1])
            and lines[i + 2].strip() == "}"
        ):
            combined = f"{lines[i].rstrip()} {lines[i + 1].strip()} }}"
            if len(combined) <= max_width:
                result.append(combined)
                i += 3
                continue

        result.append(lines[i])
        i += 1
    return result


def can_start_wrapped_run(line: str) -> bool:
    stripped = line.strip()
    if not stripped:
        return False
    if is_preprocessor_line(stripped):
        return False
    if stripped.endswith("\\"):
        return False
    if is_probably_multiline_string_line(stripped):
        return False

    opens, closes, sq_opens, sq_closes, brace_opens, brace_closes = syntax_counts(stripped)
    paren_delta = opens - closes
    square_delta = sq_opens - sq_closes

    if brace_opens or brace_closes:
        # Allow function/control headers ending in `{` to be collapsed with their
        # parameter list, but do not collapse collection/object bodies.
        return False

    return paren_delta > 0 or square_delta > 0


def can_continue_wrapped_run(line: str) -> bool:
    stripped = line.strip()
    if not stripped:
        return False
    if is_preprocessor_line(stripped):
        return False
    if stripped.endswith("\\"):
        return False
    if is_probably_multiline_string_line(stripped):
        return False
    return True


def is_collapsible_wrapped_run(run: list[str], max_width: int) -> tuple[bool, str]:
    if len(run) < 2 or len(run) > MAX_WRAPPED_RUN_LINES:
        return False, ""

    # Do not turn large widget trees / array literals into unreadable noodles.
    non_empty = [line.strip() for line in run if line.strip()]
    if len(non_empty) < 2:
        return False, ""

    # Braces are only accepted on the last line when it is a function/control
    # header like `) {`. Braced literals stay multiline.
    for idx, line in enumerate(non_empty):
        masked = mask_strings(line)
        if "{" in masked or "}" in masked:
            if idx != len(non_empty) - 1 or not masked.rstrip().endswith("{"):
                return False, ""

    # Avoid collapsing long fluent chains into one painful line.
    if sum(1 for line in non_empty if line.startswith(".")) >= 2:
        return False, ""

    indent = leading_ws(run[0])
    joined = normalize_inline_spaces(" ".join(line.strip() for line in run))
    combined = indent + joined
    if len(combined) > max_width:
        return False, ""

    # Require that parens and square brackets are balanced after the join.
    opens, closes, sq_opens, sq_closes, _brace_opens, _brace_closes = syntax_counts(joined)
    if opens != closes or sq_opens != sq_closes:
        return False, ""

    return True, combined


def collapse_wrapped_expressions(lines: list[str], max_width: int) -> list[str]:
    result: list[str] = []
    i = 0
    while i < len(lines):
        if not can_start_wrapped_run(lines[i]):
            result.append(lines[i])
            i += 1
            continue

        run = [lines[i]]
        opens, closes, sq_opens, sq_closes, _brace_opens, _brace_closes = syntax_counts(lines[i])
        paren_depth = opens - closes
        square_depth = sq_opens - sq_closes
        j = i + 1

        while j < len(lines) and j - i < MAX_WRAPPED_RUN_LINES:
            if not can_continue_wrapped_run(lines[j]):
                break
            run.append(lines[j])
            opens, closes, sq_opens, sq_closes, _brace_opens, _brace_closes = syntax_counts(lines[j])
            paren_depth += opens - closes
            square_depth += sq_opens - sq_closes
            j += 1
            if paren_depth <= 0 and square_depth <= 0:
                # Include a following `{` for multiline function/control headers.
                if j < len(lines) and lines[j].strip() == "{":
                    run.append(lines[j])
                    j += 1
                break

        if paren_depth == 0 and square_depth == 0:
            ok, combined = is_collapsible_wrapped_run(run, max_width)
            if ok:
                result.append(combined)
                i = j
                continue

        result.append(lines[i])
        i += 1

    return result


def compact_source_text(text: str, max_width: int = DEFAULT_COMPACT_WIDTH) -> str:
    lines = [line.rstrip() for line in text.replace("\r\n", "\n").replace("\r", "\n").split("\n")]
    if lines and lines[-1] == "":
        lines.pop()

    lines = collapse_empty_lines(lines)

    # A few rounds are useful because collapsing a wrapped function header may
    # make the whole one-statement wrapper collapsible on the next pass.
    for _ in range(4):
        before = lines
        lines = collapse_next_line_open_braces(lines, max_width)
        lines = collapse_else_catch_boundaries(lines, max_width)
        lines = collapse_wrapped_expressions(lines, max_width)
        lines = collapse_simple_blocks(lines, max_width)
        lines = collapse_else_catch_boundaries(lines, max_width)
        lines = collapse_empty_lines(lines)
        if lines == before:
            break

    return "\n".join(lines).rstrip() + "\n"


def should_compact_file(relative_path: str, compact_all: bool) -> bool:
    if compact_all:
        return True
    return Path(relative_path).suffix.lower() in COMPACT_SOURCE_EXTENSIONS


def normalize_code_text(
    text: str,
    *,
    relative_path: str,
    compact: bool,
    compact_width: int,
    compact_all: bool,
) -> str:
    # Normalize line endings for stable output.
    text = text.replace("\r\n", "\n").replace("\r", "\n")

    if compact and should_compact_file(relative_path, compact_all):
        text = compact_source_text(text, max_width=compact_width)

    # Avoid excessive trailing empty lines in each listing.
    return text.rstrip() + "\n"


def make_listing_title(index: int, display_name: str, relative_path: str) -> str:
    # Format close to the diploma example.
    # Keeps basename readable, but also includes path so the file is identifiable.
    if "/" in relative_path:
        return f"Лістинг А.{index} – {display_name} ({os.path.dirname(relative_path)})"
    return f"Лістинг А.{index} – {display_name}"


def generate_appendix_text(
    repo_root: Path,
    *,
    strip_comments: bool,
    compact: bool,
    compact_width: int,
    compact_all: bool,
    print_line_counts: bool,
) -> tuple[str, list[str]]:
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

        raw = read_text_file(file_path)
        without_comments = strip_c_style_comments(raw) if strip_comments else raw
        content = normalize_code_text(
            without_comments,
            relative_path=relative_path,
            compact=compact,
            compact_width=compact_width,
            compact_all=compact_all,
        )
        chunks.append(content)
        chunks.append("")

        if print_line_counts:
            original_lines = len(raw.splitlines())
            final_lines = len(content.splitlines())
            print(f"{relative_path}: {original_lines} -> {final_lines}")

    return "\n".join(chunks).rstrip() + "\n", missing


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Generate compact diploma appendix listings from selected AnimationAPP source files."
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
    parser.add_argument(
        "--no-strip-comments",
        action="store_true",
        help="Keep source comments in the generated appendix.",
    )
    parser.add_argument(
        "--no-compact",
        action="store_true",
        help="Disable compact reformatting and only normalize line endings.",
    )
    parser.add_argument(
        "--compact-width",
        type=int,
        default=DEFAULT_COMPACT_WIDTH,
        help=f"Maximum line length for collapsed lines. Default: {DEFAULT_COMPACT_WIDTH}.",
    )
    parser.add_argument(
        "--compact-all",
        action="store_true",
        help="Apply compaction to every listed file, including shaders/plain text. By default only C/C++ headers/sources and Dart are compacted.",
    )
    parser.add_argument(
        "--quiet",
        action="store_true",
        help="Do not print per-file line count reductions.",
    )

    args = parser.parse_args()

    if args.compact_width < 60:
        print("Error: --compact-width should be at least 60 to keep listings readable.", file=sys.stderr)
        return 1

    try:
        repo_root = Path(args.root).resolve() if args.root else find_repo_root(Path.cwd())
    except FileNotFoundError as error:
        print(f"Error: {error}", file=sys.stderr)
        return 1

    output_path = Path(args.output)
    if not output_path.is_absolute():
        output_path = repo_root / output_path

    appendix_text, missing = generate_appendix_text(
        repo_root,
        strip_comments=not args.no_strip_comments,
        compact=not args.no_compact,
        compact_width=args.compact_width,
        compact_all=args.compact_all,
        print_line_counts=not args.quiet,
    )

    # utf-8-sig helps Microsoft Word correctly detect Ukrainian text.
    output_path.write_text(appendix_text, encoding="utf-8-sig")

    print(f"Repository root: {repo_root}")
    print(f"Generated: {output_path}")
    print(f"Listings: {len(LISTING_FILES)}")
    print(f"Comments stripped: {not args.no_strip_comments}")
    print(f"Compact formatting: {not args.no_compact}")
    if not args.no_compact:
        print(f"Compact width: {args.compact_width}")

    if missing:
        print()
        print("Missing files:")
        for item in missing:
            print(f"  - {item}")
        return 2

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
