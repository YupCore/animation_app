import argparse
import base64
import sys
import qrcode
from qrcode.exceptions import DataOverflowError

def create_qr_code(input_file, url_prefix, output_image):
    # 1. Read the binary file
    try:
        with open(input_file, 'rb') as f:
            binary_data = f.read()
            print(f"Read {len(binary_data)} bytes from '{input_file}'.")
    except FileNotFoundError:
        print(f"Error: The file '{input_file}' was not found.")
        sys.exit(1)

    # 2. Encode to Base64 (URL-Safe)
    # We use urlsafe_b64encode to replace '+' with '-' and '/' with '_'
    # This prevents URL parsing issues in browsers/scanners.
    encoded_data = base64.urlsafe_b64encode(binary_data).decode('utf-8')
    
    # 3. Construct the Full Payload
    # We assume url_prefix ends with a parameter like "data="
    # If the user forgot the '=', we add it nicely, though usually user supplies full prefix.
    full_payload = f"{url_prefix}{encoded_data}"
    
    print(f"Payload Length: {len(full_payload)} characters.")
    
    # 4. Generate QR Code
    # version=None and fit=True allows the library to auto-determine size
    qr = qrcode.QRCode(
        version=None, 
        error_correction=qrcode.constants.ERROR_CORRECT_L, # Low error correction to maximize byte capacity
        box_size=10,
        border=4,
    )

    try:
        qr.add_data(full_payload)
        qr.make(fit=True) # This calculates the optimal QR size
        
        img = qr.make_image(fill_color="black", back_color="white")
        img.save(output_image)
        
        print(f"Success! QR code generated: {output_image}")
        print(f"QR Version used: {qr.version}")
        
    except DataOverflowError:
        print("Error: The data is too large to fit in a standard QR code.")
        print(f"Current Size: {len(full_payload)} chars. Max is approx 2953 for binary.")

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description='Encode a binary file into a URL-based QR Code.')
    
    # Argument 1: Input Binary
    parser.add_argument('input_file', help='Path to the binary file (already compressed)')
    
    # Argument 2: Scheme/URL Prefix
    # Example: "myapp://import?data=" or "https://mysite.com/load?p="
    parser.add_argument('url_prefix', help='The URL prefix (e.g., "myapp://?d=" or "https://site.com/?d=")')
    
    # Argument 3: Output Filename
    parser.add_argument('output_image', help='Output filename (e.g., "code.png")')

    args = parser.parse_args()

    create_qr_code(args.input_file, args.url_prefix, args.output_image)