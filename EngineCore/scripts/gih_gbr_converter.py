import os
import struct
import io
from PIL import Image

def get_gbr_header_info(data, offset=0):
    """
    Parses a GBR header from the given data at the specified offset.
    Returns a dict with header info if valid, or None.
    GBR Header Format (Big Endian):
    - Header Size (4 bytes)
    - Version (4 bytes)
    - Width (4 bytes)
    - Height (4 bytes)
    - Depth/BytesPerPixel (4 bytes)
    """
    if offset + 20 > len(data):
        return None
    
    try:
        # Unpack standard GBR header: >IIIII (Big Endian, 5 unsigned ints)
        header_size, version, width, height, depth = struct.unpack('>IIIII', data[offset:offset+20])
        
        # Basic sanity checks for a valid header
        if header_size < 20 or header_size > 10000: # Heuristic: Header usually ~30-300 bytes
            return None
        if width == 0 or height == 0:
            return None
        if depth not in [1, 2, 3, 4]:
            return None
        if version > 10: # GIMP versions are usually low numbers
            return None
            
        return {
            'header_size': header_size,
            'version': version,
            'width': width,
            'height': height,
            'depth': depth,
            'offset': offset
        }
    except Exception:
        return None

def decode_gbr_block(data, offset):
    """
    Decodes a single GBR block starting at offset.
    Returns (PIL.Image, next_offset, info_dict)
    """
    info = get_gbr_header_info(data, offset)
    if not info:
        raise ValueError("Invalid GBR header found.")

    # Description is between byte 20 and header_size
    desc_len = info['header_size'] - 20
    description = ""
    if desc_len > 0:
        desc_bytes = data[offset+20 : offset+20+desc_len]
        # Remove null terminator if present
        if desc_bytes and desc_bytes[-1] == 0:
            desc_bytes = desc_bytes[:-1]
        description = desc_bytes.decode('utf-8', errors='ignore')

    # Bitmap data starts after header
    width = info['width']
    height = info['height']
    depth = info['depth']
    
    data_start = offset + info['header_size']
    data_size = width * height * depth
    
    if data_start + data_size > len(data):
        raise ValueError("Incomplete GBR file data.")
        
    raw_bitmap = data[data_start : data_start + data_size]
    
    # Determine mode
    mode = "L"
    if depth == 1:
        mode = "L" # Grayscale
    elif depth == 2:
        mode = "LA" # Grayscale + Alpha
    elif depth == 3:
        mode = "RGB"
    elif depth == 4:
        mode = "RGBA"
    else:
        raise ValueError(f"Unsupported bit depth: {depth}")

    # Create image
    img = Image.frombytes(mode, (width, height), raw_bitmap)
    
    # Handle "1-bit" requirement check
    # If mode is 'L' but only contains 2 values (usually 0 and 255), convert to '1'
    if mode == "L":
        colors = img.getcolors()
        # If getcolors returns None (too many colors) it's definitely not 1-bit.
        # If it returns a list, check if len <= 2.
        if colors and len(colors) <= 2:
            # Check if values are essentially binary (0 and 255)
            # We don't want to convert a faint gray square to 1-bit blindly, 
            # but usually 1-bit texturing is 0/255.
            is_binary = True
            for count, color in colors:
                if color not in (0, 255, 1): # Allow 0, 1 or 255
                    is_binary = False
                    break
            if is_binary:
                img = img.convert("1")

    next_offset = data_start + data_size
    info['description'] = description
    
    return img, next_offset, info

def process_gbr_file(filepath):
    """Unpacks a single .gbr file to .png"""
    print(f"Processing GBR: {filepath}")
    with open(filepath, 'rb') as f:
        data = f.read()

    try:
        img, _, _ = decode_gbr_block(data, 0)
        
        output_name = os.path.splitext(filepath)[0] + ".png"
        img.save(output_name, "PNG", compress_level=9, optimize=True)
        print(f"  -> Saved {output_name}")
        
    except Exception as e:
        print(f"  -> Error: {e}")

def process_gih_file(filepath):
    """Unpacks a .gih file to a vertically stacked .png and metadata text"""
    print(f"Processing GIH: {filepath}")
    
    with open(filepath, 'rb') as f:
        data = f.read()
    
    # GIH files start with a text header (often starting with "GIMP Image Hose" or generic)
    # The image data is just concatenated GBR blocks.
    # We scan for the first valid GBR header to locate the start of the image data.
    
    first_gbr_offset = -1
    
    # Scan bytes for a valid GBR signature
    # Signature: Big Endian Header Size (usually < 1000) + Version (usually 1 or 2)
    # We stride by 1 byte. It's slow but safe for small headers.
    # Optimization: Scan until we find a potential match.
    
    for i in range(min(len(data), 4096)): # Header unlikely to be > 4KB
        info = get_gbr_header_info(data, i)
        if info:
            first_gbr_offset = i
            break
            
    if first_gbr_offset == -1:
        print("  -> Could not find valid GBR data in GIH file.")
        return

    # Extract Metadata (Text before the binary data)
    metadata_text = data[:first_gbr_offset].decode('utf-8', errors='replace').strip()
    
    # Save Metadata
    base_name = os.path.splitext(filepath)[0]
    meta_name = f"{base_name}.metadata.txt"
    with open(meta_name, 'w', encoding='utf-8') as f:
        f.write(metadata_text)
    print(f"  -> Saved Metadata: {meta_name}")

    # Extract all images
    images = []
    curr_offset = first_gbr_offset
    
    while curr_offset < len(data):
        try:
            img, next_offset, info = decode_gbr_block(data, curr_offset)
            images.append(img)
            curr_offset = next_offset
        except ValueError:
            # We hit junk or end of file that isn't a full GBR
            break
            
    if not images:
        print("  -> No images extracted.")
        return

    # Stack images vertically
    total_height = sum(img.height for img in images)
    max_width = max(img.width for img in images)
    
    # Mode of the final image matches the first image's mode (or safest common denominator)
    # If mix of modes exists, convert all to RGBA. If all match, keep.
    target_mode = images[0].mode
    if any(img.mode != target_mode for img in images):
        target_mode = "RGBA" # Fallback to RGBA if mixed
        images = [img.convert("RGBA") for img in images]

    final_img = Image.new(target_mode, (max_width, total_height))
    
    y_cursor = 0
    for img in images:
        # Center horizontally if widths differ? Or Left align? 
        # Texture arrays usually imply identical size. Left align is safer for strict packing.
        final_img.paste(img, (0, y_cursor))
        y_cursor += img.height

    output_png = base_name + ".png"
    final_img.save(output_png, "PNG", compress_level=9, optimize=True)
    print(f"  -> Saved Texture Array: {output_png} ({len(images)} frames)")

def main():
    current_dir = os.getcwd()
    files = os.listdir(current_dir)
    
    gbr_files = [f for f in files if f.lower().endswith('.gbr')]
    gih_files = [f for f in files if f.lower().endswith('.gih')]
    
    if not gbr_files and not gih_files:
        print("No .gbr or .gih files found in current directory.")
        return

    for f in gbr_files:
        process_gbr_file(f)
        
    for f in gih_files:
        process_gih_file(f)
    
    print("Done.")

if __name__ == "__main__":
    main()