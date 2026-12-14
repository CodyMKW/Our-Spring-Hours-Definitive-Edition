#!/usr/bin/env python3
"""Pictures for the Wii U .wuhb: OUT/icon.png (128x128 HOME-menu icon), OUT/tv.png (1280x720 launch splash), OUT/drc.png (854x480 GamePad splash).
Usage: make_wiiu_art.py OUT_DIR   (needs Pillow)"""
import os, sys
from PIL import Image, ImageFilter
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
out = sys.argv[1]; os.makedirs(out, exist_ok=True)
Image.open(os.path.join(R, "assets/blossom/icon.jpg")).convert("RGB").resize((128, 128), Image.LANCZOS).save(os.path.join(out, "icon.png"))
bg0 = Image.open(os.path.join(R, "assets/backgrounds/courtyard_bloom.jpg")).convert("RGB")
logo = Image.open(os.path.join(R, "assets/blossom/logo.png")).convert("RGBA")
def splash(w, h, name):
    s = max(w / bg0.width, h / bg0.height); bg = bg0.resize((int(bg0.width * s) + 1, int(bg0.height * s) + 1), Image.LANCZOS)
    bg = bg.crop(((bg.width - w) // 2, (bg.height - h) // 2, (bg.width + w) // 2, (bg.height + h) // 2)).filter(ImageFilter.GaussianBlur(3)).convert("RGBA")
    bg = Image.alpha_composite(bg, Image.new("RGBA", (w, h), (60, 20, 70, 110)))
    l = logo.copy(); l.thumbnail((int(h * .8), int(h * .8)), Image.LANCZOS); bg.alpha_composite(l, ((w - l.width) // 2, (h - l.height) // 2))
    bg.convert("RGB").save(os.path.join(out, name))
splash(1280, 720, "tv.png"); splash(854, 480, "drc.png"); print("wii u art in", out)
