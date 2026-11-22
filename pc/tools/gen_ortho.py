#!/usr/bin/env python3
"""Downloads Berlin's 2025 aerial photos (true orthophotos: every roof exactly over its building)
at 4 x 4 pixels per map tile (about 3.5 m), lined up with the game's map grid, for gen_city.py to
take each building's real roof colour from.

Usage:
  python3 pc/tools/gen_ortho.py <lod2.npy from gen_lod2.py> <cache folder> <output ortho.npy>

Only the blocks with buildings in the 3D model are fetched. The data: "Digitale farbige
TrueOrthophotos Sommer 2025 (TrueDOP20RGBI)", Geoportal Berlin, WMS
https://gdi.berlin.de/services/wms/truedop_2025_sommer, under the Datenlizenz Deutschland - Zero -
Version 2.0 (https://www.govdata.de/dl-de/zero-2-0).
"""
import io
import os
import sys
import time
import urllib.request
from concurrent.futures import ThreadPoolExecutor

import numpy as np
from PIL import Image

Image.MAX_IMAGE_PIXELS = None

S, W, N, E = 52.330, 13.080, 52.680, 13.770
TW, TH = 52 * 32 * 2, 43 * 32 * 2
P = 4  # photo pixels per tile
PW, PH = TW * P, TH * P
BLOCK = 2048
WMS = ("https://gdi.berlin.de/services/wms/truedop_2025_sommer?SERVICE=WMS&VERSION=1.3.0&REQUEST=GetMap"
       "&LAYERS=truedop_2025_sommer_rgb&STYLES=&CRS=CRS:84&FORMAT=image/jpeg&WIDTH={w}&HEIGHT={h}&BBOX={bbox}")


def fetch(job):
    bx, by, cache = job
    path = os.path.join(cache, f"ortho_{bx}_{by}.jpg")
    if not os.path.exists(path):
        x0, y0 = bx * BLOCK, by * BLOCK
        x1, y1 = min(x0 + BLOCK, PW), min(y0 + BLOCK, PH)
        lon0, lon1 = W + x0 / PW * (E - W), W + x1 / PW * (E - W)
        lat1, lat0 = N - y0 / PH * (N - S), N - y1 / PH * (N - S)
        url = WMS.format(w=x1 - x0, h=y1 - y0, bbox=f"{lon0:.7f},{lat0:.7f},{lon1:.7f},{lat1:.7f}")
        for attempt in range(4):
            try:
                with urllib.request.urlopen(url, timeout=180) as r:
                    data = r.read()
                Image.open(io.BytesIO(data)).verify()
                with open(path + ".part", "wb") as f:
                    f.write(data)
                os.replace(path + ".part", path)
                break
            except Exception as e:  # network hiccup: try again
                if attempt == 3:
                    print("failed", bx, by, e, flush=True)
                    return bx, by, False
                time.sleep(3 * (attempt + 1))
    return bx, by, True


def main():
    lod = np.load(sys.argv[1], mmap_mode="r")  # 8 samples per tile
    cache, out_path = sys.argv[2], sys.argv[3]
    os.makedirs(cache, exist_ok=True)
    # Which blocks have buildings? (lod2 is twice the photo's resolution.)
    jobs = []
    for by in range((PH + BLOCK - 1) // BLOCK):
        for bx in range((PW + BLOCK - 1) // BLOCK):
            sub = lod[by * BLOCK * 2:(by + 1) * BLOCK * 2:16, bx * BLOCK * 2:(bx + 1) * BLOCK * 2:16]
            if (sub > 0).any():
                jobs.append((bx, by, cache))
    print(f"{len(jobs)} blocks of {BLOCK} px to fetch", flush=True)
    with ThreadPoolExecutor(6) as pool:
        for k, (bx, by, ok) in enumerate(pool.map(fetch, jobs)):
            if (k + 1) % 10 == 0:
                print(f"{k + 1}/{len(jobs)}", flush=True)
    out = np.lib.format.open_memmap(out_path, mode="w+", dtype=np.uint8, shape=(PH, PW, 3))
    for bx, by, _ in jobs:
        path = os.path.join(cache, f"ortho_{bx}_{by}.jpg")
        if os.path.exists(path):
            img = np.asarray(Image.open(path).convert("RGB"))
            out[by * BLOCK:by * BLOCK + img.shape[0], bx * BLOCK:bx * BLOCK + img.shape[1]] = img
    out.flush()
    print("done")


if __name__ == "__main__":
    main()
