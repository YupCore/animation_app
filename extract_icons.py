#!/usr/bin/env python3
"""
Extract tool button icons from AA_window.svg into individual SVG files.

Structure per tool group in the SVG:
  <g id="ToolName">
    <g id="SelectionBg_N">           <- background rect, tells us the viewBox
      <rect x="..." y="..." w="40" h="40" .../>
    </g>
    ... icon elements ...            <- what we actually want
  </g>
"""

import xml.etree.ElementTree as ET
import os

SVG_NS = "http://www.w3.org/2000/svg"
XLINK_NS = "http://www.w3.org/1999/xlink"

ET.register_namespace("", SVG_NS)
ET.register_namespace("xlink", XLINK_NS)

INPUT_SVG = os.path.join(os.path.dirname(__file__), "AA_window.svg")
OUTPUT_DIR = os.path.join(os.path.dirname(__file__), "lib", "assets", "icons")

# (svg-group-id, output-filename)
TOOLS = [
    ("Selection",           "ic_selection"),
    ("Transform",           "ic_transform"),
    ("Crop",                "ic_crop"),
    ("Paint",               "ic_paint"),
    ("PaintVector",         "ic_pen"),
    ("Eraser",              "ic_eraser"),
    ("Color_Picker",        "ic_color_picker"),
    ("Fill_Bucket_Tool",    "ic_fill_bucket"),
    ("Gradient_Tool",       "ic_gradient"),
    ("Shapes",              "ic_shapes"),
    ("Text_Tool",           "ic_text"),
    ("FX",                  "ic_fx"),
    ("Lasso",               "ic_lasso"),
    ("Area_Selector",       "ic_area_selector"),
    ("Zoom",                "ic_zoom"),
    ("Blur",                "ic_blur"),
    ("Smudge",              "ic_smudge"),
    ("Auto-Lighting_Mode",  "ic_lighting"),
    ("Skeletal_Mesh_Mode",  "ic_skeleton"),
    ("Ruler_Mode",          "ic_ruler"),
]


def local(tag):
    """Strip namespace prefix from a tag string."""
    return tag.split("}")[-1] if "}" in tag else tag


def find_by_id(root, elem_id):
    for elem in root.iter():
        if elem.get("id") == elem_id:
            return elem
    return None


def get_button_rect(tool_group):
    """
    Find the SelectionBg child group and return (x, y, w, h) of its rect.
    Returns None if not found.
    """
    for child in tool_group:
        if "SelectionBg" in child.get("id", ""):
            for desc in child.iter():
                if local(desc.tag) == "rect":
                    return (
                        float(desc.get("x", 0)),
                        float(desc.get("y", 0)),
                        float(desc.get("width", 40)),
                        float(desc.get("height", 40)),
                    )
    return None


def get_icon_children(tool_group):
    """Return all direct children that are NOT the SelectionBg group."""
    return [c for c in tool_group if "SelectionBg" not in c.get("id", "")]


def elem_to_str(elem):
    return ET.tostring(elem, encoding="unicode")


def build_svg(vx, vy, vw, vh, defs_str, icon_elements_str):
    return (
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        f'<svg xmlns="http://www.w3.org/2000/svg" '
        f'xmlns:xlink="http://www.w3.org/1999/xlink" '
        f'viewBox="{vx} {vy} {vw} {vh}" '
        f'width="{vw}" height="{vh}">\n'
        f"{defs_str}\n"
        f"{icon_elements_str}\n"
        "</svg>\n"
    )


def main():
    os.makedirs(OUTPUT_DIR, exist_ok=True)

    tree = ET.parse(INPUT_SVG)
    root = tree.getroot()

    # Grab full <defs> block (style + clipPaths + gradients) as a string.
    # We embed it verbatim so all CSS classes and clipPath refs still resolve.
    defs_elem = root.find(f"{{{SVG_NS}}}defs")
    defs_str = elem_to_str(defs_elem) if defs_elem is not None else "<defs/>"

    button_group = find_by_id(root, "ButtonGroup")
    if button_group is None:
        raise RuntimeError("ButtonGroup not found in SVG")

    ok = 0
    for tool_id, filename in TOOLS:
        tool_group = find_by_id(button_group, tool_id)
        if tool_group is None:
            print(f"  [SKIP] '{tool_id}' not found")
            continue

        rect = get_button_rect(tool_group)
        if rect is None:
            print(f"  [WARN] no SelectionBg rect in '{tool_id}', skipping")
            continue
        vx, vy, vw, vh = rect

        icon_children = get_icon_children(tool_group)
        if not icon_children:
            print(f"  [WARN] no icon elements in '{tool_id}'")
            continue

        icons_str = "\n".join(elem_to_str(c) for c in icon_children)
        svg_text = build_svg(vx, vy, vw, vh, defs_str, icons_str)

        out_path = os.path.join(OUTPUT_DIR, f"{filename}.svg")
        with open(out_path, "w", encoding="utf-8") as f:
            f.write(svg_text)

        print(f"  [OK]   {filename}.svg  viewBox={vx} {vy} {vw} {vh}")
        ok += 1

    print(f"\nDone — {ok}/{len(TOOLS)} icons extracted to {OUTPUT_DIR}")


if __name__ == "__main__":
    main()
