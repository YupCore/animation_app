import struct
import zlib
import json
import msgpack
import argparse
import sys
import os

def decode_bytes(obj):
    """
    Recursively traverse the object and convert bytes to strings 
    wherever possible. Essential for clean JSON output.
    """
    if isinstance(obj, dict):
        return {decode_bytes(k): decode_bytes(v) for k, v in obj.items()}
    elif isinstance(obj, list):
        return [decode_bytes(i) for i in obj]
    elif isinstance(obj, bytes):
        try:
            return obj.decode('utf-8')
        except UnicodeDecodeError:
            # If it's actual binary data (like a texture image), keep as hex string
            return f"<Binary Data: {len(obj)} bytes>"
    return obj

def parse_brush_file(file_path, output_path=None):
    try:
        with open(file_path, 'rb') as f:
            # 1. Read and Validate Header (First 4 bytes)
            magic = f.read(4)
            if magic != b'BRSH':
                print(f"❌ Error: Invalid file format. Expected 'BRSH', got {magic}")
                return

            # 2. Read Metadata (Next 9 bytes)
            # Structure seems to be: 5 bytes unknown flags + 4 bytes size
            unknown_flags = f.read(5)
            size_bytes = f.read(4)
            
            # Unpack size (Little Endian Unsigned Int)
            expected_size = struct.unpack('<I', size_bytes)[0]
            
            print(f"✅ Header Validated.")
            print(f"ℹ️  Internal uncompressed size claim: {expected_size} bytes")

            # 3. Read the rest of the file (The Zlib Payload)
            compressed_data = f.read()
            
            if not compressed_data:
                print("❌ Error: File contains no data after header.")
                return

    except FileNotFoundError:
        print(f"❌ Error: File '{file_path}' not found.")
        return

    # 4. Decompress Zlib
    try:
        decompressed_data = zlib.decompress(compressed_data)
    except zlib.error as e:
        print(f"❌ Error during decompression: {e}")
        return

    # 5. Deserialize MessagePack
    try:
        # raw=False tries to decode strings automatically, but fallback to bytes
        # usually handling it manually (as done in decode_bytes) is safer for mixed content
        data = msgpack.unpackb(decompressed_data, raw=True)
        
        # Clean up bytes -> strings for JSON
        clean_data = decode_bytes(data)

    except msgpack.ExtraData:
        print("⚠️  Warning: Extra data found at end of msgpack stream.")
    except Exception as e:
        print(f"❌ Error parsing MessagePack data: {e}")
        return

    # 6. Output to JSON
    if output_path is None:
        output_path = file_path + ".json"

    try:
        with open(output_path, 'w', encoding='utf-8') as json_file:
            json.dump(clean_data, json_file, indent=4, ensure_ascii=False)
        
        print(f"🎉 Success! Decoded data saved to:")
        print(f"   -> {os.path.abspath(output_path)}")
        
    except Exception as e:
        print(f"❌ Error writing JSON file: {e}")

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="Decode 'BRSH' format brush files to JSON.")
    parser.add_argument("file", help="The path to the .brsh file (or binary file)")
    parser.add_argument("-o", "--output", help="Optional output JSON path", default=None)
    
    args = parser.parse_args()
    
    parse_brush_file(args.file, args.output)