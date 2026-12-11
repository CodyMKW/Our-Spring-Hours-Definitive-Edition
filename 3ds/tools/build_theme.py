#!/usr/bin/env python3
"""Builds a 3DS HOME-menu custom theme (Anemone3DS / Theme Plaza style .zip) for Our Spring Hours.

usage: python3 3ds/tools/build_theme.py [OUT_DIR] [--bgm music.mp3]       (default OUT_DIR = 3ds/theme)

Writes two zips (Anemone3DS / Theme Plaza layout: body_LZ.bin + preview.png + info.smdh):
  OurSpringHours-theme.zip       backgrounds + pink cursor/folder colours, no sound (the safe one)
  OurSpringHours-theme-sfx.zip   same + custom HOME sound effects (cursor, launch, folder, cancel, page flips, lid open)
Music: 3ds/theme/bgm.bcstm (or --bgm track.mp3 / .bcstm) goes into OurSpringHours-theme.zip; the -sfx zip has the bell sound effects instead (the HOME menu stays silent if a theme has both).
Textures: RGB565, 8x8 Morton-tiled, 512x256 buffers, picture at the top-left of the buffer, stored top-down.
Sounds: mono PCM16 CWAV files in the body's audio section (max 0x2DC00 bytes).
"""
import os, struct, subprocess, sys, zipfile, io, random, math
from PIL import Image, ImageDraw, ImageFilter, ImageEnhance

root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
bgm_src = sys.argv[sys.argv.index("--bgm") + 1] if "--bgm" in sys.argv else None
args = [a for a in sys.argv[1:] if not a.startswith("--") and a != bgm_src]
if bgm_src is None and os.path.exists(os.path.join(root, "3ds", "theme", "bgm.bcstm")): bgm_src = os.path.join(root, "3ds", "theme", "bgm.bcstm")   # the committed, known-working music
out = args[0] if args else os.path.join(root, "3ds", "theme")
os.makedirs(out, exist_ok=True)

# ---------------------------------------------------------------- artwork
def cover(im, w, h):
    s = max(w / im.width, h / im.height); im = im.resize((round(im.width * s), round(im.height * s)), Image.LANCZOS)
    l, t = (im.width - w) // 2, (im.height - h) // 2
    return im.crop((l, t, l + w, t + h))

bg = Image.open(os.path.join(root, "assets", "backgrounds", "courtyard_bloom.jpg")).convert("RGB")
logo = Image.open(os.path.join(root, "assets", "logo.png")).convert("RGBA"); logo = logo.crop(logo.getbbox())

def petal(im, x, y, r, rot, alpha, col=(255, 205, 222)):
    """one cherry petal: rounded teardrop with a small notch, drawn on a supersampled layer, rotated"""
    S = 4; w = int(r * 2 * S) + 8
    L = Image.new("RGBA", (w, w), (0, 0, 0, 0)); d = ImageDraw.Draw(L); c = w / 2
    d.ellipse((c - r * S, c - r * .62 * S, c + r * S * .9, c + r * .62 * S), fill=col + (alpha,))
    d.ellipse((c + r * S * .72, c - r * .16 * S, c + r * S * 1.05, c + r * .16 * S), fill=(0, 0, 0, 0))
    L = L.rotate(rot, resample=Image.BICUBIC).resize((w // S, w // S), Image.LANCZOS)
    im.alpha_composite(L, (int(x - L.width / 2), int(y - L.height / 2)))

def petals(im, n, seed, size=(4, 9)):
    rnd = random.Random(seed)
    for _ in range(n):
        petal(im, rnd.uniform(0, im.width), rnd.uniform(0, im.height), rnd.uniform(*size), rnd.uniform(0, 360), rnd.randint(120, 215),
              rnd.choice([(255, 205, 222), (255, 222, 232), (255, 182, 208)]))

def sparkle(im, x, y, r, a=230):
    L = Image.new("RGBA", im.size, (0, 0, 0, 0)); d = ImageDraw.Draw(L)
    d.polygon([(x, y - r), (x + r * .14, y - r * .14), (x + r, y), (x + r * .14, y + r * .14), (x, y + r), (x - r * .14, y + r * .14), (x - r, y), (x - r * .14, y - r * .14)], fill=(255, 250, 235, a))
    im.alpha_composite(L.filter(ImageFilter.GaussianBlur(.6))); im.alpha_composite(L.filter(ImageFilter.GaussianBlur(3)).point(lambda v: v // 2))

def vignette(im, strength=120):
    w, h = im.size; m = Image.new("L", (w, h), 0); d = ImageDraw.Draw(m); d.ellipse((-w * .15, -h * .25, w * 1.15, h * 1.25), fill=255)
    m = m.filter(ImageFilter.GaussianBlur(min(w, h) * .18)); dark = Image.new("RGBA", (w, h), (40, 12, 50, strength))
    dark.putalpha(Image.eval(m, lambda v: int((255 - v) * strength / 255))); im.alpha_composite(dark)

def gold_frame(im, inset=3):
    d = ImageDraw.Draw(im, "RGBA"); w, h = im.size
    d.rounded_rectangle((inset, inset, w - inset - 1, h - inset - 1), 9, outline=(236, 200, 120, 235), width=2)
    d.rounded_rectangle((inset + 4, inset + 4, w - inset - 5, h - inset - 5), 6, outline=(255, 236, 190, 120), width=1)
    for cx, cy in ((inset + 4, inset + 4), (w - inset - 5, inset + 4), (inset + 4, h - inset - 5), (w - inset - 5, h - inset - 5)):
        d.ellipse((cx - 3, cy - 3, cx + 3, cy + 3), fill=(236, 200, 120, 240))

# ---- top screen: courtyard, soft pink glow behind the logo, vignette, falling petals, sparkles, gold frame
top = cover(bg, 412, 240).filter(ImageFilter.GaussianBlur(1.6)).convert("RGBA")
top = Image.alpha_composite(top, Image.new("RGBA", top.size, (36, 12, 46, 100))); vignette(top, 130)
k = min(300 / logo.width, 214 / logo.height); lg = logo.resize((round(logo.width * k), round(logo.height * k)), Image.LANCZOS)
pos = ((412 - lg.width) // 2, (240 - lg.height) // 2 + 4)
glow = Image.new("RGBA", top.size, (0, 0, 0, 0)); gm = lg.getchannel("A").point(lambda v: v // 2); gl = Image.new("RGBA", lg.size, (255, 190, 215, 255)); gl.putalpha(gm)
glow.alpha_composite(gl, pos); top.alpha_composite(glow.filter(ImageFilter.GaussianBlur(9)))
top.alpha_composite(lg, pos)
petals(top, 34, 3, (3, 9))
for sx, sy, sr in ((58, 52, 9), (352, 44, 11), (84, 190, 7), (336, 176, 8), (205, 20, 6), (24, 120, 5), (392, 122, 6)): sparkle(top, sx, sy, sr)
gold_frame(top); top = top.convert("RGB")

# ---- bottom screen: lavender-to-pink gradient, faint petal pattern + blurred courtyard, gold rules, a few sparkles
bb = cover(bg, 320, 240).filter(ImageFilter.GaussianBlur(9)).convert("RGBA")
grad = Image.new("RGBA", (320, 240)); gd = ImageDraw.Draw(grad)
for y in range(240):
    t = y / 239; gd.line((0, y, 320, y), fill=(int(255 - 22 * t), int(226 - 10 * t), int(238 + 4 * t), 168))
bot = Image.alpha_composite(bb, grad)
rnd = random.Random(5)
for gy in range(-1, 8):
    for gx in range(-1, 10):
        petal(bot, gx * 44 + (22 if gy % 2 else 0) + rnd.uniform(-3, 3), gy * 36 + rnd.uniform(-3, 3), 7, rnd.uniform(0, 360), 60, (255, 255, 255))
ghost = logo.resize((round(logo.width * 0.3), round(logo.height * 0.3)), Image.LANCZOS)
ghost.putalpha(ghost.getchannel("A").point(lambda v: int(v * 0.2))); bot.alpha_composite(ghost, ((320 - ghost.width) // 2, (240 - ghost.height) // 2))
petals(bot, 18, 11, (3, 6))
for sx, sy, sr in ((40, 24, 6), (290, 36, 5), (160, 214, 5)): sparkle(bot, sx, sy, sr, 190)
d = ImageDraw.Draw(bot, "RGBA"); d.line((0, 1, 320, 1), fill=(236, 200, 120, 220), width=2); d.line((0, 238, 320, 238), fill=(236, 200, 120, 220), width=2)
bot = bot.convert("RGB")

# ---------------------------------------------------------------- 3DS texture encoding
def morton(x, y):  # 8x8 tile, z-order
    return (x & 1) | ((y & 1) << 1) | ((x & 2) << 1) | ((y & 2) << 2) | ((x & 4) << 2) | ((y & 4) << 3)

def rgb565(px): r, g, b = px; return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)

def encode_tex(im, W, H):
    """im -> W x H RGB565 8x8-tiled texture data (top-down). Edge pixels are replicated into the padding."""
    canvas = Image.new("RGB", (W, H)); canvas.paste(im, (0, 0))
    if im.width < W: canvas.paste(im.crop((im.width - 1, 0, im.width, im.height)).resize((W - im.width, im.height)), (im.width, 0))
    if im.height < H: canvas.paste(canvas.crop((0, im.height - 1, W, im.height)).resize((W, H - im.height)), (0, im.height))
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
tex0 = encode_tex(top, 512, 256); tex2 = encode_tex(bot, 512, 256)
def sfx_section():
    rate = 22050
    def bell(f, t0, dur, amp, data, n):
        for i in range(int(rate * dur)):
            j = int(t0 * rate) + i
            if j >= n: break
            t = i / rate; env = min(1, t / 0.003) * math.exp(-5.5 / dur * t)
            data[j] += amp * env * (math.sin(2 * math.pi * f * t) + .3 * math.sin(2 * math.pi * f * 2.76 * t) * math.exp(-9 * t) + .15 * math.sin(2 * math.pi * f * 4 * t) * math.exp(-14 * t))
    def make(notes, dur):
        n = int(rate * dur); data = [0.0] * n
        for f, t0, d, a in notes: bell(f, t0, d, a, data, n)
        pk = max(abs(v) for v in data) or 1; fade = int(rate * .02)
        for i in range(fade): data[n - 1 - i] *= i / fade
        return [int(max(-1, min(1, v / pk * .8)) * 32767) for v in data]
    def cwav(samples):
        N = len(samples); pcm = struct.pack("<%dh" % N, *samples); pcm += b"\0" * (-len(pcm) % 0x20)
        dblock = 0x20 + len(pcm); total = 0x80 + dblock
        h = b"CWAV" + struct.pack("<HHIIHH", 0xFEFF, 0x40, 0x02010000, total, 2, 0)
        h += struct.pack("<HHII", 0x7000, 0, 0x40, 0x40) + struct.pack("<HHII", 0x7001, 0, 0x80, dblock); h += b"\0" * (0x40 - len(h))
        info = b"INFO" + struct.pack("<I", 0x40) + bytes([1, 0, 0, 0]) + struct.pack("<IIII", rate, 0, N, 0)
        info += struct.pack("<I", 1) + struct.pack("<HHI", 0x7100, 0, 0x0C) + struct.pack("<HHI", 0x1F00, 0, 0x18) + struct.pack("<HHI", 0, 0, 0xFFFFFFFF) + struct.pack("<I", 0)
        info += b"\0" * (0x40 - len(info))
        data = b"DATA" + struct.pack("<I", dblock) + b"\0" * 0x18 + pcm
        return h + info + data
    E5, GS5, B5, E6, GS6, B6 = 659.25, 830.61, 987.77, 1318.5, 1661.2, 1975.5
    snd = [  # cursor, launch, folder, cancel, frame0, frame1, frame2, openLid
        make([(E6, 0, .12, 1)], .12),
        make([(E5, 0, .5, .9), (GS5, .07, .5, .9), (B5, .14, .5, .9), (E6, .21, .5, 1), (B6, .3, .35, .5)], .65),
        make([(GS5, 0, .25, 1), (B5, .08, .3, .9)], .32),
        make([(B5, 0, .2, 1), (GS5, .08, .25, .9)], .28),
        make([(GS6, 0, .15, .8)], .15), make([(E6, 0, .15, .8)], .15), make([(B5, 0, .15, .8)], .15),
        make([(E5, 0, .8, .8), (GS5, .1, .8, .7), (B5, .2, .8, .7), (E6, .3, .8, .8), (GS6, .4, .6, .5), (B6, .5, .5, .5)], 1.0),
    ]
    sec = bytearray(struct.pack("<II", 2, 100))   # section header (as in working themes; zeros here silenced the HOME-menu music)
    for i, sm in enumerate(snd):
        if i == 4: sec += struct.pack("<11I", 0, 100, 0, 100, 100, 0, 100, 100, 0, 0, 0)   # 44 bytes of extra data before the page-flip sounds, copied from a working theme
        c = cwav(sm); sec += struct.pack("<II", len(c), 80) + c
    assert len(sec) <= 0x2DC00, len(sec)
    return bytes(sec)

# Header words 0x2C..0xB7 (colour-block flags + offsets) and the 247-byte colour region (0xD0..0x1C6) of a working theme.
# The "unknown" bytes inside the colour blocks are kept; the known RGB fields are overwritten with the pink palette below.
import base64, zlib
_TMPL = zlib.decompress(base64.b64decode(
    "eJxjZGBguMrAwMDIwMDwkAEVgMTeYhH7BaXZGSG0ACMDgwGUHcAIURcLpbOg4sVQugFKL4DSW6H0QYh6D7E33c3P1MX/Q4CD3u9Q/9+h/gwMDP8vM/z/AyIZGBgm/bvMAEEM2n4p/y5D3TZr5sTNKDLLnr2CSzIwMBgbq2+BmAcyUttv3Zznr3+H+kOsAilwsYA4hgHKh4F6ZA7EOSBRkH0gZ4FdxsDAkAIy5zKyWgYHXwcHXwd1ZUOIJerKhgwMDF8efYWIQGwCAMUlaBM="))
HDR_WORDS, REGION = _TMPL[:0x8C], bytearray(_TMPL[0x8C:])
CPK = {  # colour-block offset -> list of (byte offset inside block, RGB bytes)   (layouts: 3dbrew Home_Menu/Themes)
    0xD5: [(0, (255, 143, 180)), (3, (255, 214, 228)), (6, (255, 255, 255)), (9, (255, 170, 200))],                  # cursor: border, main, ?, glow
    0xE1: [(0, (214, 100, 140)), (3, (255, 170, 200))],                                                              # 3D folder: shadowed, main
    0xED: [(0, (214, 120, 150)), (3, (255, 190, 210)), (6, (255, 228, 238))],                                       # folder icon: shadow, main, highlight
    0xFA: [(0, (255, 228, 238)), (3, (255, 160, 190)), (6, (255, 200, 220))],                                       # bottom arrow buttons: sheen, main, sheen
    0x107: [(0, (200, 90, 130)), (3, (255, 235, 242)), (6, (255, 170, 200))],                                       # arrows: edge, unpressed, pressed
    0x110: [(4, (255, 170, 200)), (7, (255, 226, 236)), (10, (214, 100, 140)), (20, (255, 255, 255)), (23, (150, 40, 90)), (26, (110, 30, 70))],  # open button
    0x130: [(4, (255, 170, 200)), (7, (255, 226, 236)), (10, (214, 100, 140)), (20, (255, 255, 255)), (23, (150, 40, 90)), (26, (110, 30, 70))],  # close button
    0x150: [(0, (255, 226, 236)), (10, (120, 40, 80))],                                                             # text above icons: background, text
    0x173: [(0, (214, 150, 175)), (3, (255, 226, 236)), (6, (214, 100, 140))],                                      # folder background
    0x1A0: [(0, (214, 100, 140)), (3, (255, 226, 236)), (6, (214, 100, 140)), (9, (255, 236, 242)), (12, (255, 200, 220)), (15, (255, 170, 200)), (18, (214, 100, 140))],  # resize/settings buttons
    0x1B5: [(0, (60, 20, 50)), (9, (255, 226, 236))],                                                               # camera overlay: background, text
    0x1C1: [(0, (60, 20, 50)), (3, (255, 226, 236))],                                                               # demo-uses-remaining: background, text
}
for _off, _fields in CPK.items():
    for _o, _rgb in _fields: REGION[_off - 0xD0 + _o:_off - 0xD0 + _o + 3] = bytes(_rgb)

def build_body(with_sfx, with_bgm=False):
    TEX0 = 0xD0 + len(REGION); TEX2 = TEX0 + TEX; END = TEX2 + TEX
    hdr = bytearray(0xD0)
    struct.pack_into("<I", hdr, 0x00, 1)                                  # version
    if with_bgm: hdr[0x05] = 1                                            # theme has background music (bgm.bcstm next to the body)
    struct.pack_into("<III", hdr, 0x0C, 3, 1, 0xD0)                       # top: texture draw type, tex0 no scroll, colour block at 0xD0
    struct.pack_into("<I", hdr, 0x18, TEX0)                               # top texture offset
    struct.pack_into("<II", hdr, 0x20, 3, 1); struct.pack_into("<I", hdr, 0x28, TEX2)   # bottom: texture draw type, tex2 no scroll, texture offset
    hdr[0x2C:0xB8] = HDR_WORDS
    if with_sfx:
        sec = sfx_section()
        struct.pack_into("<I", hdr, 0xB8, 1); struct.pack_into("<I", hdr, 0xBC, len(sec)); struct.pack_into("<I", hdr, 0xC0, END)
    else: sec = b""
    return bytes(hdr) + bytes(REGION) + tex0 + tex2 + sec

TEX = 512 * 256 * 2
tex0 = encode_tex(top, 512, 256); tex2 = encode_tex(bot, 512, 256)
assert unlz11(lz11(tex0[:70000])) == tex0[:70000], "LZ11 self-test failed"
bodies = {}
variants = [("", False, False), ("-sfx", True, False)]
bgm_file = None
if bgm_src:   # background music: converted to a looping stereo DSP-ADPCM .bcstm (see build_bcstm.py)
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import build_bcstm, tempfile, shutil
    bgm_file = os.path.join(tempfile.mkdtemp(), "bgm.bcstm"); (shutil.copy(bgm_src, bgm_file) if bgm_src.endswith(".bcstm") else build_bcstm.convert(bgm_src, bgm_file))
    variants = [("", True, True), ("-music-only", False, True), ("-sfx-only", True, False)]
for tag, sfx, music in variants:
    b = build_body(sfx, music); c = lz11(b); assert unlz11(c) == b, "LZ11 round trip failed"; bodies[tag] = (b, c, music)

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

prev = top.crop((6, 0, 406, 240)); pb = io.BytesIO(); prev.save(pb, "PNG")
for tag, (b, c, music) in bodies.items():
    zp = os.path.join(out, f"OurSpringHours-theme{tag}.zip")
    with zipfile.ZipFile(zp, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("body_LZ.bin", c); z.writestr("preview.png", pb.getvalue()); z.writestr("info.smdh", bytes(smdh))
        if music:
            z.write(bgm_file, "bgm.bcstm"); z.writestr("name.txt", "Our Spring Hours")
            ogg = os.path.join(os.path.dirname(bgm_file), "bgm.ogg")
            if not os.path.exists(ogg) and not subprocess.call(["ffmpeg", "-v", "error", "-y", "-i", bgm_file, "-t", "60", "-c:a", "libvorbis", "-q:a", "2", ogg]) == 0: ogg = None
            if ogg and os.path.exists(ogg): z.write(ogg, "bgm.ogg")   # preview for Anemone
    print("wrote", zp, f"(body {len(b)} -> {len(c)} bytes)")
