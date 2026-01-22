import json
import logging
import random
import sys
import tkinter
from PIL import Image, ImageTk

# Configuration file path
CONFIG_FILE = "./config.json"

def load_config():
    # Load configuration from JSON file (required).
    with open(CONFIG_FILE, "r") as f:
        return json.load(f)

def setup_logging(config_logging):
    # Configure logging based on config settings.
    log_config = config_logging["logging"]
    level_str = log_config["min_level"]
    level = getattr(logging, level_str.upper(), logging.DEBUG)
    logging.basicConfig(
        filename=log_config["frontend_log_file"],
        level=level,
        format=log_config["format"],
        datefmt=log_config["date_format"]
    )

# Load configuration and setup logging
try:
    config = load_config()
except (FileNotFoundError, json.JSONDecodeError) as e:
    print(f"Error: Could not load {CONFIG_FILE}: {e}", file=sys.stderr)
    sys.exit(1)

setup_logging(config)

logging.info("=== Frontend started ===")
logging.debug("Loaded configuration from %s", CONFIG_FILE)

# Extract config values
window_config = config["window"]
image_config = config["image"]
text_config = config["text"]

# Create main window
logging.debug("Creating main window")
root = tkinter.Tk()
root.title(window_config["title"])
root.attributes("-topmost", window_config["topmost"])

# Randomize window position on screen
screen_width = root.winfo_screenwidth()
screen_height = root.winfo_screenheight()
x = random.randint(0, max(0, screen_width - window_config["width"]))
y = random.randint(0, max(0, screen_height - window_config["height"]))
root.geometry(f"+{x}+{y}")
logging.debug("Window position randomized to (%d, %d)", x, y)

# Load image
logging.debug("Loading image from %s with size %d", image_config["path"], image_config["size"])
img = Image.open(image_config["path"])
img = img.resize((image_config["size"], image_config["size"]))
photo = ImageTk.PhotoImage(img)
logging.info("Image loaded successfully: %s", image_config["path"])

# Layout: image on left, text on right
frame = tkinter.Frame(root)
frame.pack(padx=window_config["padding"], pady=window_config["padding"])

tkinter.Label(frame, image=photo).grid(row=0, column=0, padx=window_config["element_padding"], pady=window_config["element_padding"])
tkinter.Label(frame, text=text_config["content"], font=(text_config["font_family"], text_config["font_size"])).grid(row=0, column=1, padx=window_config["element_padding"], pady=window_config["element_padding"])

logging.info("Window ready, entering main loop")
root.mainloop()
logging.info("=== Frontend exited ===")
