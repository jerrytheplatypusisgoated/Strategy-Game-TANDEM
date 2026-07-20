#!/usr/bin/env python3
# Regenerate src/assets_embed.h from the pixel-art PNGs on the Desktop.
# The sprites are auto-cropped, downscaled, and embedded as byte arrays so the
# app stays a single self-contained binary (no external asset files at runtime).
from PIL import Image
import os

SRC = os.path.expanduser("~/Desktop/PIxel assets")
jobs = [
    ("infantry", "Screenshot_2026-07-19_at_3.10.02_PM-removebg-preview.png", 220),
    ("mech",     "Screenshot_2026-07-19_at_3.09.35_PM-removebg-preview.png", 200),
    ("grass",    "Screenshot_2026-07-20_at_10.26.08_AM-removebg-preview.png", 200),
    ("forest",   "Screenshot_2026-07-20_at_10.25.43_AM-removebg-preview.png", 200),
]

def crop_alpha(im, thr=12):
    mask = im.split()[3].point(lambda v: 255 if v > thr else 0)
    bb = mask.getbbox()
    return im.crop(bb) if bb else im

os.makedirs("assets", exist_ok=True)
out = {}
for name, fn, maxdim in jobs:
    im = crop_alpha(Image.open(os.path.join(SRC, fn)).convert("RGBA"))
    w, h = im.size
    s = maxdim / max(w, h)
    im = im.resize((max(1, round(w * s)), max(1, round(h * s))), Image.LANCZOS)
    px = im.load()
    for y in range(im.size[1]):
        for x in range(im.size[0]):
            r, g, b, a = px[x, y]
            if a < 24: px[x, y] = (0, 0, 0, 0)
    p = f"assets/{name}.png"
    im.save(p, optimize=True)
    out[name] = p
    print(f"{name}: {im.size} -> {p} ({os.path.getsize(p)} bytes)")

with open("src/assets_embed.h", "w") as f:
    f.write("// AUTO-GENERATED from ~/Desktop/PIxel assets (removebg PNGs). Do not edit by hand.\n")
    f.write("// Regenerate with tools/gen_assets.py. Embeds the pixel-art sprites so the app\n")
    f.write("// stays a single self-contained binary (no external asset files).\n#pragma once\n\n")
    for name, p in out.items():
        data = open(p, "rb").read()
        f.write(f"static const unsigned char asset_{name}_png[] = {{\n")
        for i in range(0, len(data), 20):
            f.write("  " + ",".join(str(b) for b in data[i:i + 20]) + ",\n")
        f.write("};\n")
        f.write(f"static const int asset_{name}_png_len = {len(data)};\n\n")
print("wrote src/assets_embed.h")
