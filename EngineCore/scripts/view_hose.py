import tkinter as tk
from tkinter import filedialog, messagebox
from PIL import Image, ImageTk
import io
import struct

class GimpBrushViewer:
    def __init__(self, root):
        self.root = root
        self.root.title("GIMP Brush Viewer (.gbr/.gih)")
        self.root.geometry("500x600")

        # Data
        self.images = [] # List of PIL Images
        self.current_index = 0
        self.tk_image = None # Keep reference to prevent garbage collection
        
        # UI Elements
        self.setup_ui()

    def setup_ui(self):
        # Top Control Frame
        control_frame = tk.Frame(self.root, pady=10)
        control_frame.pack(fill=tk.X)

        btn_open = tk.Button(control_frame, text="Open File", command=self.open_file)
        btn_open.pack(side=tk.LEFT, padx=10)

        self.lbl_info = tk.Label(control_frame, text="No file loaded")
        self.lbl_info.pack(side=tk.LEFT, padx=10)

        # Image Display Area
        self.canvas_frame = tk.Frame(self.root, bg="#cccccc")
        self.canvas_frame.pack(fill=tk.BOTH, expand=True, padx=10, pady=5)
        
        # FIXED: Changed bg to "white" (valid color)
        self.canvas = tk.Canvas(self.canvas_frame, bg="white") 
        self.canvas.pack(fill=tk.BOTH, expand=True)

        # Slider / Scroll Control
        self.slider_frame = tk.Frame(self.root, pady=10)
        self.slider_frame.pack(fill=tk.X)

        self.slider = tk.Scale(self.slider_frame, from_=0, to=0, orient=tk.HORIZONTAL, 
                               command=self.on_scroll, label="Layer / Brush Index")
        self.slider.pack(fill=tk.X, padx=10)
        
        self.lbl_layer_info = tk.Label(self.slider_frame, text="Layer: 0/0")
        self.lbl_layer_info.pack()

    def open_file(self):
        file_path = filedialog.askopenfilename(
            filetypes=[("GIMP Brushes", "*.gbr *.gih"), ("All Files", "*.*")]
        )
        if not file_path:
            return

        try:
            if file_path.lower().endswith('.gih'):
                self.images = self.parse_gih(file_path)
            else:
                # GBR can be opened directly by Pillow
                img = Image.open(file_path)
                self.images = [img]

            if not self.images:
                raise ValueError("No images found in file.")

            # Reset UI
            self.current_index = 0
            self.slider.config(to=len(self.images) - 1, state=tk.NORMAL if len(self.images) > 1 else tk.DISABLED)
            self.slider.set(0)
            self.lbl_info.config(text=file_path.split('/')[-1])
            self.show_image(0)

        except Exception as e:
            messagebox.showerror("Error", f"Failed to load file:\n{e}")
            self.images = []
            self.canvas.delete("all")

    def create_checkerboard(self, width, height):
        """Creates a checkerboard pattern image for transparency background."""
        cb_img = Image.new('RGB', (width, height), (255, 255, 255))
        pixels = cb_img.load()
        check_size = 10
        for y in range(height):
            for x in range(width):
                if ((x // check_size) + (y // check_size)) % 2 == 1:
                    pixels[x, y] = (200, 200, 200) # Gray square
        return cb_img

    def show_image(self, index):
        if not self.images or index >= len(self.images):
            return

        pil_image = self.images[index]
        self.current_index = index

        # Create a checkerboard background of the same size
        bg = self.create_checkerboard(pil_image.width, pil_image.height)
        
        # Convert brush to RGBA to ensure alpha handling
        brush_rgba = pil_image.convert('RGBA')
        
        # Composite the brush over the checkerboard
        final_img = Image.alpha_composite(bg.convert('RGBA'), brush_rgba)
        
        self.tk_image = ImageTk.PhotoImage(final_img)

        # Center image on canvas
        self.canvas.delete("all")
        
        # Get canvas dimensions (force update if needed)
        cw = self.canvas.winfo_width()
        ch = self.canvas.winfo_height()
        if cw < 10: cw = 400
        if ch < 10: ch = 400

        self.canvas.create_image(cw // 2, ch // 2, image=self.tk_image, anchor=tk.CENTER)
        
        # Update Info text
        self.lbl_layer_info.config(text=f"Layer: {index + 1}/{len(self.images)} | Size: {pil_image.width}x{pil_image.height}")

    def on_scroll(self, val):
        # Only update if we have images loaded
        if self.images:
            self.show_image(int(val))

    def parse_gih(self, filepath):
        """
        Scans binary for GBR magic numbers and extracts them.
        """
        images = []
        with open(filepath, 'rb') as f:
            content = f.read()
            
            # The Magic Number for GBR is "GIMP"
            magic = b'GIMP'
            offset = 0
            
            while True:
                # Find next occurrence of "GIMP"
                loc = content.find(magic, offset)
                if loc == -1:
                    break
                
                # Start of this GBR file is 20 bytes before "GIMP"
                start_of_gbr = loc - 20
                if start_of_gbr < 0:
                    offset = loc + 4
                    continue
                
                try:
                    # Parse GBR header to verify and get size
                    # Bytes 0-3: Header size (big-endian unsigned int)
                    header_size = struct.unpack('>I', content[start_of_gbr:start_of_gbr+4])[0]
                    width = struct.unpack('>I', content[start_of_gbr+8:start_of_gbr+12])[0]
                    height = struct.unpack('>I', content[start_of_gbr+12:start_of_gbr+16])[0]
                    depth = struct.unpack('>I', content[start_of_gbr+16:start_of_gbr+20])[0]
                    
                    # Calculate total size of this brush entry
                    # Image data is Width * Height * Depth
                    image_data_size = width * height * depth
                    total_gbr_size = header_size + image_data_size
                    
                    # Extract the full GBR chunk
                    gbr_data = content[start_of_gbr : start_of_gbr + total_gbr_size]
                    
                    # Load into Pillow
                    img = Image.open(io.BytesIO(gbr_data))
                    images.append(img)
                    
                    # Move offset past this block to avoid re-reading same data
                    offset = start_of_gbr + total_gbr_size
                except Exception:
                    # If parsing fails (e.g. false positive "GIMP" string), just skip ahead
                    offset = loc + 4
                    continue

        return images

if __name__ == "__main__":
    root = tk.Tk()
    app = GimpBrushViewer(root)
    root.mainloop()