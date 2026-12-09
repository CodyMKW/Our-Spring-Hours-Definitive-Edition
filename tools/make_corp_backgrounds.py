#!/usr/bin/env python3
"""Generates the four Bonus Story II backgrounds (1280x720 jpg) into assets/backgrounds/.
Usage: python3 tools/make_corp_backgrounds.py [name ...]   (needs numpy, Pillow)
Names: corp_plaza corp_lobby server_core penthouse"""
import os, sys, random
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

W, H = 1280, 720
OUT = os.path.join(os.path.dirname(__file__), "..", "assets", "backgrounds")

def grad(top, bot):
    t = np.linspace(0, 1, H)[:, None, None]
    a = np.array(top, float)[None, None, :]; b = np.array(bot, float)[None, None, :]
    return np.repeat(a + (b - a) * t, W, axis=1)

def finish(arr, name, grain=5, vig=0.45):
    y, x = np.mgrid[0:H, 0:W]
    d = np.sqrt(((x - W / 2) / (W / 2)) ** 2 + ((y - H / 2) / (H / 2)) ** 2)
    arr = arr * (1 - vig * np.clip(d - 0.35, 0, 1)[..., None])
    arr += np.random.RandomState(1).normal(0, grain, arr.shape)
    Image.fromarray(np.clip(arr, 0, 255).astype("uint8")).save(os.path.join(OUT, name + ".jpg"), quality=88)
    print("wrote", name)

def skyline(d, rnd, base, layers, colors, lit):
    for li in range(layers):
        x = -40
        while x < W:
            w = rnd.randint(60, 150); h = rnd.randint(120, 330) + li * 60
            col = colors[li]
            d.rectangle([x, base - h, x + w, base], fill=col)
            if lit:
                for wy in range(base - h + 14, base - 10, 18):
                    for wx in range(x + 8, x + w - 8, 14):
                        if rnd.random() < lit:
                            d.rectangle([wx, wy, wx + 5, wy + 8], fill=(255, 214, 120) if rnd.random() < .7 else (150, 200, 255))
            x += w + rnd.randint(-10, 20)

def corp_plaza():
    rnd = random.Random(3); a = grad((12, 10, 30), (70, 40, 70)); im = Image.fromarray(a.astype("uint8")); d = ImageDraw.Draw(im)
    for _ in range(90): d.point((rnd.randint(0, W), rnd.randint(0, 260)), fill=(230, 230, 255))
    skyline(d, rnd, 500, 2, [(34, 28, 56), (22, 18, 40)], 0.18)
    # the tower
    tx, tw, top = 470, 340, 40
    d.polygon([(tx, 560), (tx + 40, top + 80), (tx + tw / 2, top), (tx + tw - 40, top + 80), (tx + tw, 560)], fill=(18, 20, 34))
    for wy in range(top + 100, 540, 16):
        for wx in range(tx + 24, tx + tw - 20, 16):
            if rnd.random() < 0.8: d.rectangle([wx, wy, wx + 8, wy + 9], fill=(120, 230, 255) if rnd.random() < .75 else (255, 90, 90))
    d.rectangle([tx + tw / 2 - 90, 90, tx + tw / 2 + 90, 120], fill=(200, 30, 50))
    d.ellipse([tx + tw / 2 - 12, 96, tx + tw / 2 + 12, 114], fill=(255, 220, 120))
    d.rectangle([0, 560, W, H], fill=(26, 24, 38))
    for i in range(14): d.polygon([(i * 100 - 30, 720), (i * 100 + 20, 560), (i * 100 + 30, 560), (i * 100 + 80, 720)], fill=(40, 38, 54))
    im = im.filter(ImageFilter.GaussianBlur(1.2)); finish(np.array(im, float), "corp_plaza")

def corp_lobby():
    a = grad((24, 26, 40), (60, 62, 78)); im = Image.fromarray(a.astype("uint8")); d = ImageDraw.Draw(im)
    d.rectangle([0, 470, W, H], fill=(36, 36, 50))
    for i in range(-6, 22): d.line([(W / 2 + (i - 8) * 20, 470), (W / 2 + (i - 8) * 230, H)], fill=(52, 52, 70), width=2)
    for k in range(5):
        x = 80 + k * 260; d.rectangle([x, 80, x + 50, 470], fill=(70, 68, 90)); d.rectangle([x + 8, 80, x + 14, 470], fill=(120, 120, 150))
    d.rectangle([420, 330, 860, 440], fill=(30, 28, 44)); d.rectangle([420, 322, 860, 334], fill=(214, 170, 60))
    d.polygon([(W / 2 - 110, 170), (W / 2 + 110, 170), (W / 2 + 70, 270), (W / 2 - 70, 270)], fill=(160, 24, 40))
    d.ellipse([W / 2 - 30, 190, W / 2 + 30, 250], outline=(255, 214, 120), width=6)
    for k in range(7): d.ellipse([90 + k * 180, 28, 130 + k * 180, 48], fill=(255, 240, 200))
    finish(np.array(im.filter(ImageFilter.GaussianBlur(1)), float), "corp_lobby")

def server_core():
    rnd = random.Random(9); a = grad((4, 10, 22), (8, 26, 40)); im = Image.fromarray(a.astype("uint8")); d = ImageDraw.Draw(im)
    for k in range(9):
        x = k * 150 - 20; d.rectangle([x, 70, x + 120, 620], fill=(14, 20, 32), outline=(30, 60, 90))
        for y in range(90, 610, 14):
            d.rectangle([x + 10, y, x + 110, y + 8], fill=(20, 32, 48))
            for lx in range(x + 14, x + 100, 10):
                if rnd.random() < .5: d.rectangle([lx, y + 2, lx + 4, y + 6], fill=rnd.choice([(80, 255, 200), (80, 180, 255), (255, 70, 90)]))
    d.polygon([(0, 620), (W, 620), (W, H), (0, H)], fill=(10, 16, 26)); d.rectangle([0, 618, W, 624], fill=(60, 220, 255))
    d.ellipse([W / 2 - 150, 250, W / 2 + 150, 550], outline=(60, 220, 255), width=4); d.ellipse([W / 2 - 40, 360, W / 2 + 40, 440], fill=(200, 40, 60))
    im = im.filter(ImageFilter.GaussianBlur(1.4)); finish(np.array(im, float) * 1.1, "server_core")

def penthouse():
    rnd = random.Random(5); a = grad((20, 12, 34), (90, 50, 60)); im = Image.fromarray(a.astype("uint8")); d = ImageDraw.Draw(im)
    skyline(d, rnd, 450, 3, [(58, 40, 70), (40, 28, 56), (26, 18, 42)], 0.22)
    d.rectangle([0, 0, 90, H], fill=(46, 30, 36)); d.rectangle([W - 90, 0, W, H], fill=(46, 30, 36))
    d.rectangle([0, 450, W, H], fill=(70, 40, 36))
    for i in range(0, W, 80): d.line([(i, 450), (i - 60, H)], fill=(90, 56, 46), width=3)
    d.rectangle([340, 470, 940, 540], fill=(36, 22, 26)); d.rectangle([340, 460, 940, 474], fill=(214, 170, 60))
    d.ellipse([W / 2 - 30, 400, W / 2 + 30, 460], fill=(214, 170, 60)); d.rectangle([W / 2 - 4, 360, W / 2 + 4, 410], fill=(214, 170, 60))
    d.rectangle([90, 0, 100, 450], fill=(214, 170, 60)); d.rectangle([W - 100, 0, W - 90, 450], fill=(214, 170, 60))
    finish(np.array(im.filter(ImageFilter.GaussianBlur(1.1)), float), "penthouse")

ALL = dict(corp_plaza=corp_plaza, corp_lobby=corp_lobby, server_core=server_core, penthouse=penthouse)
for n in (sys.argv[1:] or ALL): ALL[n]()
