#!/usr/bin/env python3
"""Pictures + HOME-menu assets for the standalone Blossom Drop CIA.
   usage: python3 3ds/tools/build_bd_assets.py [OUT_DIR]   (default 3ds/build/bd)
   OUT/gfx/*.png   orb32_N/orb64_N/orb128_N (copied), chb_<id> 192px chibi busts, chs_<id> 56px thumbs,
                   bg_<name> (400x240, only the backgrounds the characters use), bd_logo (title logo 232px)
   OUT/banner.png (256x128 transparent, logo only) + banner.wav (own chime, stereo 22050 Hz, 2.4 s) + icon.png (48x48)"""
import math, os, re, shutil, struct, sys, wave
from PIL import Image
root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(root, "3ds", "build", "bd")
gfx = os.path.join(out, "gfx"); os.makedirs(gfx, exist_ok=True)
A = os.path.join(root, "assets")
for f in os.listdir(os.path.join(root, "3ds", "assets", "orbs")):
    if f.endswith(".png"): shutil.copy(os.path.join(root, "3ds", "assets", "orbs", f), gfx)
for f in sorted(os.listdir(os.path.join(A, "blossom", "chibi"))):
    im = Image.open(os.path.join(A, "blossom", "chibi", f)).convert("RGBA"); n = f[:-4]
    im.resize((192, 192), Image.LANCZOS).save(os.path.join(gfx, "chb_" + n + ".png"))
    im.resize((56, 56), Image.LANCZOS).save(os.path.join(gfx, "chs_" + n + ".png"))
bgs = ["courtyard_bloom","courtyard_sunset","home_morning","courtyard_day","rooftop_sunset","rooftop_garden","hideout","ruined_dawn","battlegrounds_dusk","penthouse","rooftop_night","corp_lobby","server_core","night_sky","courtyard_lanterns"]
for b in bgs:
    p = os.path.join(A, "backgrounds", b + ".jpg")
    if not os.path.exists(p): continue
    im = Image.open(p).convert("RGB"); w, h = im.size; s = max(400 / w, 240 / h); im = im.resize((round(w * s), round(h * s)), Image.LANCZOS)
    l, t = (im.width - 400) // 2, (im.height - 240) // 2; im.crop((l, t, l + 400, t + 240)).save(os.path.join(gfx, "bg_" + b + ".png"))
logo = Image.open(os.path.join(A, "blossom", "logo.png")).convert("RGBA")
logo.resize((232, 232), Image.LANCZOS).save(os.path.join(gfx, "bd_logo.png"))
import subprocess, tempfile
with tempfile.TemporaryDirectory() as td:   # achievement pictures (also used for the 3ds-Achievements pack)
    subprocess.check_call([sys.executable, os.path.join(root, "3ds", "tools", "make_ach_art.py"), td])
    shutil.copy(os.path.join(td, "ach_icons.png"), gfx)
# banner: the logo only, on a transparent background
ban = Image.new("RGBA", (256, 128), (0, 0, 0, 0)); lg = logo.crop(logo.getbbox()); k = 126 / lg.height
lg = lg.resize((round(lg.width * k), round(lg.height * k)), Image.LANCZOS); ban.alpha_composite(lg, ((256 - lg.width) // 2, (128 - lg.height) // 2)); ban.save(os.path.join(out, "banner.png"))
Image.open(os.path.join(A, "blossom", "icon.jpg")).convert("RGB").resize((48, 48), Image.LANCZOS).save(os.path.join(out, "icon.png"))
# chime: a bouncy "drop, pop, bloom" -- falling plink, then a rising major arpeggio with a sparkle top (stereo, ping-ponged)
rate = 22050; n = int(rate * 2.4); L = [0.0] * n; R = [0.0] * n
def bell(f, t0, dur, amp, pan):
    for i in range(int(rate * dur)):
        j = int(t0 * rate) + i
        if j >= n: break
        t = i / rate; env = min(1, t / 0.003) * math.exp(-3.4 * t)
        v = (math.sin(2 * math.pi * f * t) + 0.3 * math.sin(2 * math.pi * f * 3.01 * t) * math.exp(-8 * t)) * amp * env
        L[j] += v * (1 - pan); R[j] += v * pan
for f, t0, p in ((1568, 0.00, .3), (1319, 0.10, .6), (1047, 0.20, .4)): bell(f, t0, 0.5, 0.20, p)             # three falling plinks
for i, f in enumerate((523.25, 659.25, 783.99, 1046.5, 1318.5, 1568.0)): bell(f, 0.42 + 0.085 * i, 1.6, 0.26, 0.2 + 0.12 * i)   # bloom arpeggio
for f in (261.63, 392.0, 523.25): bell(f, 0.42, 1.9, 0.14, 0.5)
for i, f in enumerate((2093, 2637, 3136, 2637)): bell(f, 1.05 + 0.1 * i, 0.9, 0.07, 0.15 if i % 2 else 0.85)
pk = max(max(abs(v) for v in L), max(abs(v) for v in R))
fade = int(rate * 0.15)
for i in range(fade): L[n - 1 - i] *= i / fade; R[n - 1 - i] *= i / fade
with wave.open(os.path.join(out, "banner.wav"), "wb") as w:
    w.setnchannels(2); w.setsampwidth(2); w.setframerate(rate)
    w.writeframes(b"".join(struct.pack("<hh", int(L[i] / pk * 0.92 * 32767), int(R[i] / pk * 0.92 * 32767)) for i in range(n)))
print("wrote", len(os.listdir(gfx)), "pictures + banner/icon to", out)
