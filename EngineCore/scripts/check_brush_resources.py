#!/usr/bin/env python3
"""
Script to verify that all brush resources (.gbr, .png, .gih) referenced 
in Krita XML preset files are present and check for duplications.
"""

import os
import re
import xml.etree.ElementTree as ET
from pathlib import Path
from collections import defaultdict

EXPERIMENTS_DIR = Path(__file__).parent.parent / "assets" / "experiments"
RESOURCE_EXTENSIONS = {'.gbr', '.png', '.gih'}

def extract_filenames_from_xml(xml_path: Path) -> set[str]:
    """Extract all referenced brush/texture filenames from a Krita preset XML."""
    referenced = set()
    
    try:
        tree = ET.parse(xml_path)
        root = tree.getroot()
        
        # Search all attributes for resource file references
        for elem in root.iter():
            for attr_name, attr_value in elem.attrib.items():
                # Check if value looks like a filename with our extensions
                for ext in RESOURCE_EXTENSIONS:
                    if attr_value.lower().endswith(ext):
                        referenced.add(attr_value)
                        break
                    # Also check for filenames within the value (e.g., "brush:filename.png")
                    matches = re.findall(r'[\w\-\s]+\.(?:gbr|png|gih)', attr_value, re.IGNORECASE)
                    for match in matches:
                        referenced.add(match)
            
            # Also check element text
            if elem.text:
                for ext in RESOURCE_EXTENSIONS:
                    if ext in elem.text.lower():
                        matches = re.findall(r'[\w\-\s]+\.(?:gbr|png|gih)', elem.text, re.IGNORECASE)
                        for match in matches:
                            referenced.add(match)
    except ET.ParseError as e:
        print(f"  ⚠ XML parse error in {xml_path}: {e}")
    except Exception as e:
        print(f"  ⚠ Error reading {xml_path}: {e}")
    
    return referenced

def main():
    print("=" * 70)
    print("Krita Brush Resource Verification")
    print("=" * 70)
    print(f"Scanning: {EXPERIMENTS_DIR}\n")
    
    # Collect all existing resources
    existing_resources: dict[str, list[Path]] = defaultdict(list)
    for root, dirs, files in os.walk(EXPERIMENTS_DIR):
        for file in files:
            ext = Path(file).suffix.lower()
            if ext in RESOURCE_EXTENSIONS:
                full_path = Path(root) / file
                existing_resources[file].append(full_path)
    
    # Collect all referenced resources from XMLs
    all_referenced: dict[str, list[Path]] = defaultdict(list)  # filename -> [xml files that reference it]
    
    for xml_file in EXPERIMENTS_DIR.rglob("*.xml"):
        referenced = extract_filenames_from_xml(xml_file)
        for ref in referenced:
            all_referenced[ref].append(xml_file)
    
    # Analysis
    print("-" * 70)
    print("REFERENCED RESOURCES (from XML files)")
    print("-" * 70)
    
    missing = []
    found = []
    
    for filename, xml_files in sorted(all_referenced.items()):
        if filename in existing_resources:
            found.append((filename, xml_files, existing_resources[filename]))
            status = "✓"
        else:
            missing.append((filename, xml_files))
            status = "✗ MISSING"
        
        print(f"  {status} {filename}")
        for xml_file in xml_files:
            print(f"       └─ referenced by: {xml_file.relative_to(EXPERIMENTS_DIR)}")
    
    # Check for extra resources not referenced
    print("\n" + "-" * 70)
    print("EXISTING RESOURCES (.gbr, .png, .gih files)")
    print("-" * 70)
    
    unreferenced = []
    for filename, paths in sorted(existing_resources.items()):
        if filename in all_referenced:
            print(f"  ✓ {filename}")
        else:
            print(f"  ? UNREFERENCED: {filename}")
            unreferenced.append((filename, paths))
        
        for path in paths:
            print(f"       └─ {path.relative_to(EXPERIMENTS_DIR)}")
    
    # Check for duplications (same filename in multiple locations)
    print("\n" + "-" * 70)
    print("DUPLICATIONS CHECK")
    print("-" * 70)
    
    duplicates = {k: v for k, v in existing_resources.items() if len(v) > 1}
    
    if duplicates:
        print("⚠ Found duplicate filenames:")
        for filename, paths in sorted(duplicates.items()):
            print(f"\n  {filename}:")
            for path in paths:
                print(f"    └─ {path.relative_to(EXPERIMENTS_DIR)}")
    else:
        print("✓ No duplicate filenames found")
    
    # Summary
    print("\n" + "=" * 70)
    print("SUMMARY")
    print("=" * 70)
    print(f"  XML preset files scanned:    {len(list(EXPERIMENTS_DIR.rglob('*.xml')))}")
    print(f"  Resources referenced in XML: {len(all_referenced)}")
    print(f"  Resources found on disk:     {len(existing_resources)}")
    print(f"  Missing resources:           {len(missing)}")
    print(f"  Unreferenced resources:      {len(unreferenced)}")
    print(f"  Duplicate filenames:         {len(duplicates)}")
    
    if missing:
        print("\n⚠ MISSING FILES:")
        for filename, xml_files in missing:
            print(f"    {filename}")
    
    if unreferenced:
        print("\n? UNREFERENCED FILES (may be shared resources or leftovers):")
        for filename, paths in unreferenced:
            print(f"    {filename}")
    
    print()
    return 0 if not missing else 1

if __name__ == "__main__":
    exit(main())
