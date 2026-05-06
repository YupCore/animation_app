import colorsys
import math

def generate_distinct_colors(n):
    """
    Generate n visually distinct colors using HSV color space
    with perceptual spacing adjustments.
    """
    colors = []
    
    # Generate colors by sampling the HSV space strategically
    # Use golden ratio for hue distribution (better spacing than linear)
    golden_ratio = (1 + math.sqrt(5)) / 2
    
    for i in range(n):
        # Golden angle spiral for hue
        hue = (i * golden_ratio) % 1.0
        
        # Vary saturation and value to increase distinction
        # Use multiple levels to avoid clustering
        sat_levels = 3
        val_levels = 3
        
        sat_idx = (i // (n // sat_levels + 1)) % sat_levels
        val_idx = (i // (n // val_levels + 1)) % val_levels
        
        # Avoid very dark or very light colors for better visibility
        saturation = 0.5 + (sat_idx * 0.5 / sat_levels)
        value = 0.5 + (val_idx * 0.5 / val_levels)
        
        # Convert HSV to RGB
        r, g, b = colorsys.hsv_to_rgb(hue, saturation, value)
        
        # Convert to hex
        hex_color = '#{:02x}{:02x}{:02x}'.format(
            int(r * 255),
            int(g * 255),
            int(b * 255)
        )
        colors.append(hex_color)
    
    return colors

def main():
    # Generate a reasonable number of distinct colors
    # Adjust this number based on your needs:
    # - 100-500: Very distinct, easy to tell apart
    # - 500-2000: Distinct with attention
    # - 2000-5000: Requires careful comparison
    
    num_colors = 1000  # Change this value as needed
    
    print(f"Generating {num_colors} visually distinct colors...\n")
    
    colors = generate_distinct_colors(num_colors)
    
    # Output to file
    with open('distinct_colors.txt', 'w') as f:
        for color in colors:
            f.write(color + '\n')
    
    print(f"Generated {len(colors)} colors and saved to 'distinct_colors.txt'")
    print(f"\nFirst 20 colors:")
    for i, color in enumerate(colors[:20], 1):
        print(f"{i:3d}. {color}")

if __name__ == "__main__":
    main()