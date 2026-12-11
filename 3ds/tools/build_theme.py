#!/usr/bin/env python3
"""Builds a 3DS HOME-menu custom theme (Anemone3DS / Theme Plaza style .zip) for Our Spring Hours.

usage: python3 3ds/tools/build_theme.py [OUT_DIR] [--variant A|B]    (default OUT_DIR = 3ds/theme)

Output (OUT_DIR/OurSpringHours-theme[-B].zip) contains the files Anemone3DS expects:
  body_LZ.bin   LZ11-compressed theme body (see https://www.3dbrew.org/wiki/Home_Menu/Themes)
  preview.png   400x240 preview of the top screen
  info.smdh     name / author / 48x48 icon shown in the theme list
Only the two screen backgrounds are customised (top = tex0 412x240 no-scroll, bottom = tex2 320x240 no-scroll);
folders, cursor, buttons and sounds keep the default HOME menu look.

Texture encoding: RGB565, 8x8 Morton-tiled, 512x256 buffer, rows stored bottom-up (PICA texture order).
VARIANT A puts the picture in the top-left of the buffer (as seen upright), VARIANT B in the bottom-left.
If the picture looks cut off / stretched / upside-down on the console, try the other variant.
"""
import os, struct, sys, zipfile, io, random, math
from PIL import Image, ImageDraw, ImageFilter, ImageEnhance

root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
args = [a for a in sys.argv[1:] if not a.startswith("--")]
variant = "B" if "--variant=B" in sys.argv or ("--variant" in sys.argv and sys.argv[sys.argv.index("--variant") + 1] == "B") else "A"
if "--variant" in sys.argv:
    args = [a for a in args if a not in ("A", "B")]
out = args[0] if args else os.path.join(root, "3ds", "theme")
os.makedirs(out, exist_ok=True)

# ---------------------------------------------------------------- artwork
def cover(im, w, h):
    s = max(w / im.width, h / im.height); im = im.resize((round(im.width * s), round(im.height * s)), Image.LANCZOS)
    l, t = (im.width - w) // 2, (im.height - h) // 2
    return im.crop((l, t, l + w, t + h))

bg = Image.open(os.path.join(root, "assets", "backgrounds", "courtyard_bloom.jpg")).convert("RGB")
logo = Image.open(os.path.join(root, "assets", "logo.png")).convert("RGBA"); logo = logo.crop(logo.getbbox())

def petals(im, n, seed, size=(4, 9)):
    rnd = random.Random(seed); d = ImageDraw.Draw(im, "RGBA")
    for _ in range(n):
        x, y, r = rnd.uniform(0, im.width), rnd.uniform(0, im.height), rnd.uniform(*size)
        d.ellipse((x - r, y - r * .6, x + r, y + r * .6), fill=(255, 205, 222, rnd.randint(110, 200)))

top = cover(bg, 412, 240).filter(ImageFilter.GaussianBlur(1.2)).convert("RGBA")
top.alpha_composite(Image.new("RGBA", top.size, (30, 10, 40, 95)))
k = min(300 / logo.width, 214 / logo.height); lg = logo.resize((round(logo.width * k), round(logo.height * k)), Image.LANCZOS)
top.alpha_composite(lg, ((412 - lg.width) // 2, (240 - lg.height) // 2 + 4)); petals(top, 26, 3)
top = top.convert("RGB")

bot = cover(bg, 320, 240).filter(ImageFilter.GaussianBlur(7)).convert("RGBA")
bot.alpha_composite(Image.new("RGBA", bot.size, (255, 226, 236, 120)))      # soft pink wash so icons stay readable
bot = ImageEnhance.Brightness(bot.convert("RGB")).enhance(0.98).convert("RGBA")
ghost = logo.resize((round(logo.width * 0.3), round(logo.height * 0.3)), Image.LANCZOS)
ghost.putalpha(ghost.getchannel("A").point(lambda v: v * 0.14)); bot.alpha_composite(ghost, (320 - ghost.width - 6, 240 - ghost.height - 4))
petals(bot, 40, 11, (3, 7)); bot = bot.convert("RGB")

# ---------------------------------------------------------------- 3DS texture encoding
def morton(x, y):  # 8x8 tile, z-order
    return (x & 1) | ((y & 1) << 1) | ((x & 2) << 1) | ((y & 2) << 2) | ((x & 4) << 2) | ((y & 4) << 3)

def rgb565(px): r, g, b = px; return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)

def encode_tex(im, W, H, variant):
    """im -> W x H RGB565 tiled texture data. Edge pixels are replicated into the padding."""
    canvas = Image.new("RGB", (W, H))
    canvas.paste(im, (0, 0))
    if im.width < W: canvas.paste(im.crop((im.width - 1, 0, im.width, im.height)).resize((W - im.width, im.height)), (im.width, 0))
    if im.height < H: canvas.paste(canvas.crop((0, im.height - 1, W, im.height)).resize((W, H - im.height)), (0, im.height))
    if variant == "A":   # picture at the top-left of the upright buffer, then flip rows (bottom-up storage)
        pass
    else:                # variant B: picture hugs the bottom-left of the stored (bottom-up) buffer's origin
        canvas = Image.new("RGB", (W, H)); canvas.paste(im, (0, H - im.height))
        if im.height < H: canvas.paste(im.crop((0, 0, im.width, 1)).resize((im.width, H - im.height)), (0, 0))
        if im.width < W: canvas.paste(canvas.crop((im.width - 1, 0, im.width, H)).resize((W - im.width, H)), (im.width, 0))
    canvas = canvas.transpose(Image.FLIP_TOP_BOTTOM)
    px = canvas.load(); buf = bytearray(W * H * 2)
    for ty in range(0, H, 8):
        for tx in range(0, W, 8):
            base = ((ty // 8) * (W // 8) + tx // 8) * 64
            for y in range(8):
                for x in range(8):
                    struct.pack_into("<H", buf, (base + morton(x, y)) * 2, rgb565(px[tx + x, ty + y]))
    return bytes(buf)

# ---------------------------------------------------------------- LZ11
def lz11(data):
    n = len(data); out = bytearray([0x11, n & 255, (n >> 8) & 255, (n >> 16) & 255])
    head = {}; i = 0; flags = 0; bit = 0; chunk = bytearray(); fpos = None
    def put_flag_slot():
        nonlocal fpos, flags, bit, chunk
        out.extend(bytes([flags])); out.extend(chunk); flags = 0; bit = 0; chunk = bytearray()
    while i < n:
        best_len = 0; best_d = 0
        if i + 3 <= n:
            key = data[i:i + 3]; cand = head.get(key, [])
            for j in reversed(cand[-24:]):
                d = i - j
                if d > 4096: break
                L = 3; mx = min(0x10110, n - i)
                while L < mx and data[j + L] == data[i + L]: L += 1
                if L > best_len: best_len, best_d = L, d
                if L >= 256: break
        flags <<= 1
        if best_len >= 3:
            flags |= 1; v = best_d - 1
            if best_len <= 16: chunk += bytes([((best_len - 1) << 4) | (v >> 8), v & 255])
            elif best_len <= 0x110:
                L = best_len - 0x11; chunk += bytes([L >> 4, ((L & 15) << 4) | (v >> 8), v & 255])
            else:
                L = best_len - 0x111; chunk += bytes([0x10 | (L >> 12), (L >> 4) & 255, ((L & 15) << 4) | (v >> 8), v & 255])
            step = best_len
        else:
            chunk.append(data[i]); step = 1
        for t in range(i, min(i + step, n - 2)): head.setdefault(data[t:t + 3], []).append(t)
        i += step; bit += 1
        if bit == 8: put_flag_slot()
    if bit: flags <<= (8 - bit); put_flag_slot()
    while len(out) % 4: out.append(0)
    return bytes(out)

def unlz11(buf):
    n = buf[1] | buf[2] << 8 | buf[3] << 16; out = bytearray(); p = 4
    while len(out) < n:
        fl = buf[p]; p += 1
        for b in range(8):
            if len(out) >= n: break
            if fl & (0x80 >> b):
                b0 = buf[p]; ind = b0 >> 4
                if ind == 0: L = ((b0 & 15) << 4 | buf[p + 1] >> 4) + 0x11; d = ((buf[p + 1] & 15) << 8 | buf[p + 2]) + 1; p += 3
                elif ind == 1: L = ((b0 & 15) << 12 | buf[p + 1] << 4 | buf[p + 2] >> 4) + 0x111; d = ((buf[p + 2] & 15) << 8 | buf[p + 3]) + 1; p += 4
                else: L = ind + 1; d = ((b0 & 15) << 8 | buf[p + 1]) + 1; p += 2
                for _ in range(L): out.append(out[-d])
            else: out.append(buf[p]); p += 1
    return bytes(out)

# ---------------------------------------------------------------- body_LZ.bin
TEX = 512 * 256 * 2
tex0 = encode_tex(top, 512, 256, variant); tex2 = encode_tex(bot, 512, 256, variant)
hdr = bytearray(0xD0)
struct.pack_into("<I", hdr, 0x00, 1)          # version
hdr[0x05] = 0                                  # no custom BGM
struct.pack_into("<I", hdr, 0x0C, 3)          # top draw type: texture
struct.pack_into("<I", hdr, 0x10, 1)          # top frame type: tex0, no scroll
struct.pack_into("<I", hdr, 0x18, 0xD0)       # top texture offset
struct.pack_into("<I", hdr, 0x20, 3)          # bottom draw type: texture
struct.pack_into("<I", hdr, 0x24, 1)          # bottom frame type: tex2, no scroll
struct.pack_into("<I", hdr, 0x28, 0xD0 + TEX) # bottom texture offset
body = bytes(hdr) + tex0 + tex2
assert unlz11(lz11(body[:70000])) == body[:70000], "LZ11 self-test failed"
comp = lz11(body)
assert unlz11(comp) == body, "LZ11 round trip failed"

# ---------------------------------------------------------------- info.smdh
def u16(s, n): b = s.encode("utf-16-le")[: n - 2]; return b + b"\0" * (n - len(b))
icon = Image.open(os.path.join(root, "3ds", "icon.png")).convert("RGB")
def tiled_icon(im, size):
    im = im.resize((size, size), Image.LANCZOS); px = im.load(); buf = bytearray(size * size * 2)
    for ty in range(0, size, 8):
        for tx in range(0, size, 8):
            base = ((ty // 8) * (size // 8) + tx // 8) * 64
            for y in range(8):
                for x in range(8): struct.pack_into("<H", buf, (base + morton(x, y)) * 2, rgb565(px[tx + x, ty + y]))
    return bytes(buf)
name, desc, auth = "Our Spring Hours", "Definitive Edition theme", "CodyMKW"
smdh = bytearray(b"SMDH" + struct.pack("<HH", 0, 0))
for _ in range(16): smdh += u16(name, 0x80) + u16(desc, 0x100) + u16(auth, 0x80)
smdh += bytes(0x10) + struct.pack("<I", 0x7FFFFFFF) + bytes(0xC) + struct.pack("<I", 0) + bytes(0xC) + bytes(8)
smdh += tiled_icon(icon, 24) + tiled_icon(icon, 48)
assert len(smdh) == 0x36C0, hex(len(smdh))

prev = top.crop((6, 0, 406, 240))
pb = io.BytesIO(); prev.save(pb, "PNG")
suffix = "" if variant == "A" else "-B"
zp = os.path.join(out, f"OurSpringHours-theme{suffix}.zip")
with zipfile.ZipFile(zp, "w", zipfile.ZIP_DEFLATED) as z:
    z.writestr("body_LZ.bin", comp); z.writestr("preview.png", pb.getvalue()); z.writestr("info.smdh", bytes(smdh))
print("wrote", zp, f"(body {len(body)} -> {len(comp)} bytes, variant {variant})")
