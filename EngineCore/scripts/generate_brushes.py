import os
import math
import struct
import random
try:
    from PIL import Image, ImageDraw, ImageFilter
except ImportError:
    print("This script requires Pillow. Please run: pip install Pillow")
    exit(1)

def ensure_dir(path):
    if not os.path.exists(path):
        os.makedirs(path)

TARGET_DIR = os.path.join(os.path.dirname(__file__), "../assets/textures/brushes")
ensure_dir(TARGET_DIR)

def create_noise_brush():
    # 256x256 Noise Cloud
    size = 256
    img = Image.new("L", (size, size))
    pixels = img.load()
    
    center = size / 2
    max_r = size / 2
    
    for i in range(size):
        for j in range(size):
            # Distance mask
            dx = i - center
            dy = j - center
            dist = math.sqrt(dx*dx + dy*dy)
            mask = 1.0 - min(1.0, dist / max_r)
            mask = mask * mask * (3 - 2 * mask) # Smoothstep-ish
            
            noise = random.randint(0, 255)
            pixels[i, j] = int(noise * mask)
            
    # Blur it a bit to make it less harsh
    img = img.filter(ImageFilter.BoxBlur(1))
    img.save(os.path.join(TARGET_DIR, "noise.png"))
    print(f"Generated {TARGET_DIR}/noise.png")

def create_square_pencil():
    size = 256
    img = Image.new("L", (size, size), 0)
    draw = ImageDraw.Draw(img)
    
    # Rotated square
    draw.rectangle((50, 50, 206, 206), fill=200, outline=None)
    # Add some texture overlay
    pixels = img.load()
    for i in range(50, 206):
        for j in range(50, 206):
            if pixels[i,j] > 0:
                pixels[i,j] = max(0, min(255, pixels[i,j] + random.randint(-50, 50)))

    img.save(os.path.join(TARGET_DIR, "square_pencil.png"))
    print(f"Generated {TARGET_DIR}/square_pencil.png")

if __name__ == "__main__":
    create_noise_brush()
    create_square_pencil()
    print("Done!")
