import os
from PIL import Image

def extract_presets():
    # Get current working directory
    current_dir = os.getcwd()
    
    # List all files in the directory
    files = [f for f in os.listdir(current_dir) if f.lower().endswith('.png')]
    
    if not files:
        print("No PNG files found in the current directory.")
        return

    print(f"Found {len(files)} PNG files. Processing...")

    for filename in files:
        try:
            # Open the image
            img_path = os.path.join(current_dir, filename)
            
            with Image.open(img_path) as img:
                # Load metadata (text chunks are usually in img.info or img.text)
                # Krita usually stores the XML in a text chunk named 'preset'
                metadata = img.info
                
                preset_content = metadata.get('preset')

                if preset_content:
                    # Determine folder name (filename without extension)
                    folder_name = os.path.splitext(filename)[0]
                    target_folder = os.path.join(current_dir, folder_name)
                    
                    # Create the folder
                    os.makedirs(target_folder, exist_ok=True)
                    
                    # Save the preset.xml
                    xml_path = os.path.join(target_folder, 'preset.xml')
                    with open(xml_path, 'w', encoding='utf-8') as f:
                        f.write(preset_content)
                        
                    print(f"[SUCCESS] Extracted preset from '{filename}' -> '{folder_name}/preset.xml'")
                else:
                    print(f"[SKIP] No 'preset' metadata found in '{filename}'")

        except Exception as e:
            print(f"[ERROR] Could not process '{filename}': {e}")

if __name__ == "__main__":
    extract_presets()