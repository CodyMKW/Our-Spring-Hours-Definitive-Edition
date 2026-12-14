#!/usr/bin/env python3
"""Draws the pictures for the Blossom Drop 3ds-Achievements pack.
Usage: make_ach_art.py OUT_DIR   -> OUT_DIR/hero.png, trophy.png, trophy_locked.png, icons/<ID>.png
IDs come from bd_ach.c with the same rule as gen_ach_defs.py. Needs Pillow."""
import os, re, sys
from PIL import Image, ImageDraw, ImageFilter, ImageOps
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
out = sys.argv[1]; os.makedirs(os.path.join(out, "icons"), exist_ok=True)
src = open(os.path.join(R, "3ds/bd/source/bd_ach.c")).read()
names = [m[0] for m in re.findall(r'\{\s*"([^"]+)",\s*"([^"]+)",\s*(\d+)\s*\}', src)]
ids = [re.sub(r"[^A-Z0-9]+", "_", n.upper()).strip("_") for n in names]
def orb(n): return os.path.join(R, "3ds/assets/orbs/orb128_%d.png" % n)
def chibi(c): return os.path.join(R, "assets/blossom/chibi/%s.png" % c)
PIC = {  # achievement name -> image
 "First Bloom": orb(1), "Green Thumb": orb(5), "Big Bloom": orb(8), "Cherry Tree": orb(10),
 "Chain Reaction": orb(3), "Blossom Storm": orb(6), "Unstoppable": orb(9),
 "Warming Up": orb(2), "Petal Pusher": orb(4), "Garden Master": orb(7),
 "Green Fingers": orb(5), "Orchard Keeper": orb(8),
 "Rival Beaten": chibi("maki"), "Halfway There": chibi("uraraka"), "Story Complete": chibi("light"),
 "First Victory": chibi("cody"), "Rival Slayer": chibi("shigaraki"), "Insane Challenge": chibi("aiboss"),
 "Stone Thrower": chibi("minion"), "Avalanche": chibi("cementoss"),
 "Growing Cast": chibi("joseph"), "Full Roster": chibi("falcon"),
 "Friendly Match": chibi("nagant"), "Online Champion": chibi("bigbird")}
PINK, GOLD = (255, 143, 180), (255, 205, 90)
def badge(path, size=96):
    im = Image.new("RGBA", (size, size), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    g = Image.new("RGBA", (size, size)); gd = ImageDraw.Draw(g)
    for y in range(size): gd.line([(0, y), (size, y)], fill=(255, int(214 - 60 * y / size), int(232 - 40 * y / size), 255))
    m = Image.new("L", (size, size), 0); ImageDraw.Draw(m).ellipse([2, 2, size - 3, size - 3], fill=255)
    im.paste(g, (0, 0), m); d.ellipse([2, 2, size - 3, size - 3], outline=GOLD, width=5)
    if path and os.path.exists(path):
        p = Image.open(path).convert("RGBA"); p.thumbnail((int(size * .74), int(size * .74)), Image.LANCZOS)
        im.alpha_composite(p, ((size - p.width) // 2, (size - p.height) // 2 + 1))
    return im
atlas = Image.new("RGBA", (8 * 64, ((len(ids) + 7) // 8) * 64), (0, 0, 0, 0))
for k, (n, i) in enumerate(zip(names, ids)):
    b = badge(PIC.get(n)); b.save(os.path.join(out, "icons", i + ".png"))
    atlas.alpha_composite(b.resize((64, 64), Image.LANCZOS), ((k % 8) * 64, (k // 8) * 64))
atlas.save(os.path.join(out, "ach_icons.png"))   # in-game picture: 64px cells, 8 per row
logo = os.path.join(R, "assets/blossom/icon.jpg")
t = badge(None, 192); lg = Image.open(os.path.join(R, "assets/blossom/logo.png")).convert("RGBA"); lg.thumbnail((140, 140), Image.LANCZOS)
t.alpha_composite(lg, ((192 - lg.width) // 2, (192 - lg.height) // 2)); t.save(os.path.join(out, "trophy.png"))
ImageOps.grayscale(t.convert("RGB")).point(lambda v: v * 6 // 10).convert("RGB").save(os.path.join(out, "trophy_locked.png"))
bg = Image.open(os.path.join(R, "assets/backgrounds/courtyard_bloom.jpg")).convert("RGB")
W, H = 1000, 480; s = max(W / bg.width, H / bg.height); bg = bg.resize((int(bg.width * s) + 1, int(bg.height * s) + 1), Image.LANCZOS)
bg = bg.crop(((bg.width - W) // 2, (bg.height - H) // 2, (bg.width + W) // 2, (bg.height + H) // 2)).filter(ImageFilter.GaussianBlur(2))
ov = Image.new("RGBA", (W, H), (60, 20, 70, 110)); bg = Image.alpha_composite(bg.convert("RGBA"), ov)
L = Image.open(os.path.join(R, "assets/blossom/logo.png")).convert("RGBA"); L.thumbnail((380, 380), Image.LANCZOS)
bg.alpha_composite(L, ((W - L.width) // 2, (H - L.height) // 2))
for k, x in enumerate((120, 250, 750, 880)):
    o = Image.open(orb(3 + 2 * k % 8 + 1)).convert("RGBA"); o.thumbnail((110, 110)); bg.alpha_composite(o, (x - 55, 170 + (k % 2) * 60))
bg.convert("RGB").save(os.path.join(out, "hero.png"))
print("art for", len(ids), "achievements in", out)
