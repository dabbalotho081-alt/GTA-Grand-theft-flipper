#!/usr/bin/env python3
"""Builds the loading-screen slideshow.

Downloads eleven openly licensed photos of Berlin (CC0, public domain or CC BY 2.0;
see PHOTOS below for the credits), crops them, dithers them to 1 bit and writes:

  files/loading.gtfpix  the photos, streamed from the SD card one at a time
  gtf_slides.h          captions, camera moves, file offsets and the GTF logo

Usage: tools/gen_loading.py [photo cache dir]
"""

import os
import struct
import sys
import time
import urllib.request

import numpy as np
from PIL import Image, ImageEnhance, ImageFilter, ImageOps

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MAX_BYTES = 2048  # the app keeps two slides in RAM at once

# Each slide lasts `bars` bars of the theme (2 unless set). Each slide: the photo, its caption, the size it is cropped to, where the crop sits in the
# photo (0..1), the camera move across it (top-left corner of the 128x64 view, start -> end)
# and tone tweaks for the dither.
PHOTOS = [
    dict(caption="", area="", url="https://live.staticflickr.com/65535/52254567364_66e8b515f9_b.jpg",
         title="Der Himmel über Berlin", creator="abbilder", license="CC BY 2.0",
         page="https://www.flickr.com/photos/21617436@N00/52254567364",
         size=(160, 64), crop=(0.5, 0.55), move=((0, 0), (32, 0)), gamma=1.0, contrast=1.2, bars=4),
    dict(caption="Fernsehturm", area="Mitte", url="https://live.staticflickr.com/65535/52517743803_18c9610c2b_b.jpg",
         title="Berlin TV Tower", creator="Reading Tom", license="CC BY 2.0",
         page="https://www.flickr.com/photos/16801915@N06/52517743803",
         size=(128, 128), crop=(0.5, 0.5), move=((0, 64), (0, 0)), gamma=1.0, contrast=1.3),
    dict(caption="Alexanderplatz", area="Mitte", url="https://pd.w.org/2022/01/29661f3cc6d930998.48068405-2048x1536.jpg",
         title="World Time Clock, AlexanderPlatz, Berlin, Germany", creator="Michael Burridge", license="CC0 1.0",
         page="https://wordpress.org/photos/photo/29661f3cc6/",
         size=(168, 84), crop=(0.5, 0.4), move=((0, 20), (40, 0)), gamma=1.0, contrast=1.3),
    dict(caption="Brandenburger Tor", area="Mitte", url="https://live.staticflickr.com/65535/51955624645_ab4a4b1bc1_b.jpg",
         title="Brandenburger Tor / The Brandenburg Gate - Berlin at sunset.", creator="kitmasterbloke", license="CC BY 2.0",
         page="https://www.flickr.com/photos/58415659@N00/51955624645",
         size=(160, 80), crop=(0.5, 0.5), move=((32, 8), (0, 8)), gamma=1.0, contrast=1.3),
    dict(caption="Oberbaumbruecke", area="Kreuzberg", url="https://live.staticflickr.com/65535/51966448887_93e2eaba65_b.jpg",
         title="Oberbaum Bridge", creator="George M. Groutas", license="CC BY 2.0",
         page="https://www.flickr.com/photos/22083482@N03/51966448887",
         size=(176, 72), crop=(0.5, 0.55), move=((0, 4), (48, 4)), gamma=1.0, contrast=1.3),
    dict(caption="Berliner Dom", area="Mitte", url="https://live.staticflickr.com/4431/37075380572_06e08d7138_b.jpg",
         title="Berlin Cathedral (Berliner Dom)", creator="Dave Hamster", license="CC BY 2.0",
         page="https://www.flickr.com/photos/14265068@N00/37075380572",
         size=(160, 80), crop=(0.5, 0.45), move=((0, 16), (32, 0)), gamma=1.0, contrast=1.3),
    dict(caption="Museumsinsel", area="Mitte", url="https://live.staticflickr.com/65535/51574277985_732669274d_b.jpg",
         title="Bode-Museum", creator="abbilder", license="CC BY 2.0",
         page="https://www.flickr.com/photos/21617436@N00/51574277985",
         size=(168, 72), crop=(0.5, 0.5), move=((40, 0), (0, 8)), gamma=1.0, contrast=1.3),
    dict(caption="U-Bahn", area="Berlin", url="https://live.staticflickr.com/65535/52472805267_4bdc480cac_b.jpg",
         title="U Bahn", creator="Francisco Anzola", license="CC BY 2.0",
         page="https://www.flickr.com/photos/10345599@N03/52472805267",
         size=(168, 80), crop=(0.5, 0.5), move=((0, 0), (40, 16)), gamma=1.0, contrast=1.3),
    dict(caption="Siegessaeule", area="Tiergarten", url="https://images.rawpixel.com/editor_1024/cHJpdmF0ZS9zdGF0aWMvaW1hZ2Uvd2Vic2l0ZS8yMDIyLTA0L2xyL2ZyYnJvZGlldmlzc2VyczAwMzYxLWltYWdlLWt3dnlrZHFrLmpwZw.jpg",
         title="Free Berlin Victory Column trees", creator="rawpixel", license="CC0 1.0",
         page="https://www.rawpixel.com/image/5927792/photo-image-public-domain-trees-statue",
         size=(128, 112), crop=(0.5, 0.3), move=((0, 48), (0, 0)), gamma=1.0, contrast=1.3),
    dict(caption="Gendarmenmarkt", area="Mitte", url="https://live.staticflickr.com/65535/52495791896_8e73ff2a8f_b.jpg",
         title="Catedral Francesa en la plaza Gendarmenmarkt, Berlín", creator="Carlos Reusser", license="CC0 1.0",
         page="https://www.flickr.com/photos/26984243@N07/52495791896",
         size=(160, 88), crop=(0.5, 0.4), move=((32, 24), (0, 0)), gamma=1.0, contrast=1.3),
    dict(caption="", area="", url="https://live.staticflickr.com/65535/53771784998_ac9077e906_b.jpg",
         title="Skyline Berlin", creator="abbilder", license="CC BY 2.0",
         page="https://www.flickr.com/photos/21617436@N00/53771784998",
         size=(160, 64), crop=(0.5, 0.6), move=((32, 0), (0, 0)), gamma=1.0, contrast=1.2),
]

# The GTF logo on a 7x9 grid, drawn at 3x with a slant, retro stripes and an outline.
LETTERS = {
    "G": [".#####.", "##...##", "##.....", "##.....", "##.####", "##...##", "##...##", "##...##", ".#####."],
    "T": ["#######", "#######", "..###..", "..###..", "..###..", "..###..", "..###..", "..###..", "..###.."],
    "F": ["#######", "#######", "##.....", "##.....", "######.", "##.....", "##.....", "##.....", "##....."],
}
SCALE = 3
SLANT = 4  # rows per pixel of slant


def fetch(url, path):
    if os.path.exists(path):
        return
    req = urllib.request.Request(url, headers={"User-Agent": "ImageDitherTool/1.0"})
    data = urllib.request.urlopen(req, timeout=60).read()
    with open(path, "wb") as f:
        f.write(data)
    time.sleep(0.5)


def prepare(path, w, h, cx, cy, gamma, contrast):
    im = Image.open(path).convert("L")
    s = max(w / im.width, h / im.height)
    im = im.resize((max(w, round(im.width * s)), max(h, round(im.height * s))), Image.LANCZOS)
    x = round((im.width - w) * cx)
    y = round((im.height - h) * cy)
    im = im.crop((x, y, x + w, y + h))
    im = ImageOps.autocontrast(im, cutoff=1)
    im = ImageEnhance.Contrast(im).enhance(contrast)
    im = im.filter(ImageFilter.UnsharpMask(radius=1.2, percent=120, threshold=2))
    return (np.asarray(im, dtype=np.float32) / 255.0) ** gamma


def atkinson(a):
    """Atkinson dither: returns True where the pixel is dark (drawn on the Flipper)."""
    a = a.copy()
    h, w = a.shape
    dark = np.zeros((h, w), bool)
    for y in range(h):
        for x in range(w):
            old = a[y, x]
            new = 1.0 if old >= 0.5 else 0.0
            dark[y, x] = new == 0.0
            e = (old - new) / 8
            for dx, dy in ((1, 0), (2, 0), (-1, 1), (0, 1), (1, 1), (0, 2)):
                if 0 <= x + dx < w and 0 <= y + dy < h:
                    a[y + dy, x + dx] += e
    return dark


def xbm(bits):
    out = bytearray()
    for row in bits:
        for b in range(0, len(row), 8):
            v = 0
            for i, on in enumerate(row[b:b + 8]):
                if on:
                    v |= 1 << i
            out.append(v)
    return bytes(out)


def logo():
    rows = len(LETTERS["G"])
    lh = rows * SCALE
    lw = 7 * SCALE
    gap = 3
    pad = 3  # room for the outline and shadow
    slant = (lh - 1) // SLANT
    w = 3 * lw + 2 * gap + slant + 2 * pad
    h = lh + 2 * pad
    fill = np.zeros((h, w), bool)
    for i, ch in enumerate("GTF"):
        for gy, line in enumerate(LETTERS[ch]):
            for gx, c in enumerate(line):
                if c != "#":
                    continue
                for sy in range(SCALE):
                    for sx in range(SCALE):
                        y = gy * SCALE + sy
                        x = i * (lw + gap) + gx * SCALE + sx + (lh - 1 - y) // SLANT
                        fill[pad + y, pad + x] = True
    # Retro stripes through the lower half.
    stripes = fill.copy()
    for frac in (0.58, 0.72, 0.86):
        stripes[pad + int(lh * frac), :] = False
    # Outline: grow by 2 pixels, plus a drop shadow.
    mask = fill.copy()
    for dy in range(-2, 3):
        for dx in range(-2, 3):
            if abs(dx) + abs(dy) <= 3:
                mask |= np.roll(np.roll(fill, dy, 0), dx, 1)
    mask |= np.roll(np.roll(mask, 1, 0), 1, 1)
    return w, h, stripes, mask


def c_bytes(data):
    s = ""
    for i in range(0, len(data), 16):
        s += "    " + ", ".join(f"0x{b:02x}" for b in data[i:i + 16]) + ",\n"
    return s


def main():
    cache = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "build", "photos")
    os.makedirs(cache, exist_ok=True)
    blob = bytearray(b"GTFP")
    blob += struct.pack("<H", len(PHOTOS))
    slides = []
    previews = []
    for i, p in enumerate(PHOTOS):
        path = os.path.join(cache, f"photo{i:02d}.jpg")
        fetch(p["url"], path)
        w, h = p["size"]
        assert w % 8 == 0 and w >= 128 and h >= 64 and w * h // 8 <= MAX_BYTES, p["caption"]
        for x, y in p["move"]:
            assert 0 <= x <= w - 128 and 0 <= y <= h - 64, p["caption"]
        dark = atkinson(prepare(path, w, h, *p["crop"], p["gamma"], p["contrast"]))
        previews.append(dark)
        slides.append((len(blob), w, h, p))
        blob += xbm(dark)
    with open(os.path.join(ROOT, "files", "loading.gtfpix"), "wb") as f:
        f.write(blob)

    lw, lh, fill, mask = logo()
    with open(os.path.join(ROOT, "gtf_slides.h"), "w") as f:
        f.write("// Generated by tools/gen_loading.py. Do not edit.\n#pragma once\n\n#include <stdint.h>\n\n")
        f.write("typedef struct {\n    uint32_t offset; // in files/loading.gtfpix\n    uint8_t w, h;\n    uint8_t bars; // how long it shows, in bars of the theme\n"
                "    int16_t x0, y0, x1, y1; // camera move\n    const char* caption;\n    const char* area;\n} GTFSlide;\n\n")
        f.write(f"#define GTF_SLIDE_COUNT {len(slides)}\n#define GTF_SLIDE_MAX_BYTES {MAX_BYTES}\n\n")
        f.write("static const GTFSlide gtf_slides[GTF_SLIDE_COUNT] = {\n")
        for off, w, h, p in slides:
            (x0, y0), (x1, y1) = p["move"]
            f.write(f'    {{{off}, {w}, {h}, {p.get("bars", 2)}, {x0}, {y0}, {x1}, {y1}, "{p["caption"]}", "{p["area"]}"}},\n')
        f.write("};\n\n")
        f.write(f"#define GTF_LOGO_W {lw}\n#define GTF_LOGO_H {lh}\n\n")
        f.write("static const uint8_t gtf_logo_fill[] = {\n" + c_bytes(xbm(fill)) + "};\n\n")
        f.write("static const uint8_t gtf_logo_mask[] = {\n" + c_bytes(xbm(mask)) + "};\n")
    print(f"{sum(p.get('bars', 2) for p in PHOTOS)} bars")
    print(f"{len(slides)} slides, {len(blob)} bytes; logo {lw}x{lh}")

    if os.environ.get("PREVIEW"):
        sheet = Image.new("RGB", (2 * 184, 6 * 136), (60, 60, 60))
        for i, d in enumerate(previews):
            rgb = np.zeros(d.shape + (3,), np.uint8)
            rgb[~d] = (255, 150, 30)
            rgb[d] = (20, 20, 20)
            sheet.paste(Image.fromarray(rgb), ((i % 2) * 184 + 4, (i // 2) * 136 + 4))
        sheet = sheet.resize((sheet.width * 2, sheet.height * 2), Image.NEAREST)
        sheet.save(os.environ["PREVIEW"])


if __name__ == "__main__":
    main()
