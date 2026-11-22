#!/usr/bin/env python3
"""Turns Berlin's official 3D building model (LoD2, measured from the air) into a fine grid of
roof heights for gen_city.py: 8 x 8 samples per map tile (about 1.8 m), each the height of the
roof above the ground there, in decimetres.

Usage:
  python3 pc/tools/gen_lod2.py <folder of LoD2_*.zip> <output .u16 file>

The data: "3D-Gebaeudemodelle im Level of Detail 2 (LoD 2)", Geoportal Berlin,
https://gdi.berlin.de/data/a_lod2/atom/ (925 zip files of 1 km x 1 km in ETRS89 / UTM 33N), under
the Datenlizenz Deutschland - Zero - Version 2.0 (https://www.govdata.de/dl-de/zero-2-0).
Needs numpy, Pillow and pyproj.
"""
import glob
import os
import re
import sys
import zipfile
from multiprocessing import Pool

import numpy as np
from PIL import Image, ImageDraw
from pyproj import Transformer

# The map: the same box and tiles as gen_city.py.
S, W, N, E = 52.330, 13.080, 52.680, 13.770
TW, TH = 52 * 32 * 2, 43 * 32 * 2
R = 8  # samples per tile
RW, RH = TW * R, TH * R

BUILDING = re.compile(rb"<bldg:Building[ >]")
ROOF = re.compile(rb"<bldg:RoofSurface.*?</bldg:RoofSurface>", re.S)
GROUND = re.compile(rb"<bldg:GroundSurface.*?</bldg:GroundSurface>", re.S)
POSLIST = re.compile(rb"<gml:posList[^>]*>([^<]*)</gml:posList>")

_transformer = None


def to_px(xy):
    global _transformer
    if _transformer is None:
        _transformer = Transformer.from_crs("EPSG:25833", "EPSG:4326", always_xy=True)
    lon, lat = _transformer.transform(xy[:, 0], xy[:, 1])
    return np.stack([(lon - W) / (E - W) * RW, (N - lat) / (N - S) * RH], axis=1)


def rings(block):
    out = []
    for m in POSLIST.finditer(block):
        v = np.array(m.group(1).split(), dtype=np.float64)
        if len(v) >= 9:
            out.append(v.reshape(-1, 3))
    return out


def tile(path):
    """Rasterises one 1 km file into its own window; returns (row, col, heights) or None."""
    name = os.path.basename(path)
    m = re.match(r"LoD2_(\d+)_(\d+)\.zip", name)
    if not m:
        return None
    x0, y0 = int(m.group(1)) * 1000, int(m.group(2)) * 1000
    corners = to_px(np.array([[x0 - 150, y0 - 150], [x0 + 1150, y0 - 150], [x0 - 150, y0 + 1150], [x0 + 1150, y0 + 1150]], float))
    c0, r0 = int(max(0, corners[:, 0].min())), int(max(0, corners[:, 1].min()))
    c1, r1 = int(min(RW, corners[:, 0].max() + 1)), int(min(RH, corners[:, 1].max() + 1))
    if c1 <= c0 or r1 <= r0:
        return None
    win = np.zeros((r1 - r0, c1 - c0), dtype=np.uint16)
    try:
        with zipfile.ZipFile(path) as z:
            data = b"".join(z.read(n) for n in z.namelist() if n.lower().endswith((".xml", ".gml")))
    except (zipfile.BadZipFile, OSError):
        return None
    # Each top-level building, with its parts (BuildingPart doesn't match the pattern).
    spans = [mm.start() for mm in BUILDING.finditer(data)] + [len(data)]
    for a, b in zip(spans, spans[1:]):
        block = data[a:b]
        roofs = [r for rb in ROOF.findall(block) for r in rings(rb)]
        if not roofs:
            continue
        grounds = [g for gb in GROUND.findall(block) for g in rings(gb)]
        ground = min(g[:, 2].min() for g in grounds) if grounds else min(r[:, 2].min() for r in roofs) - 3
        for ring in roofs:
            uv = to_px(ring[:, :2])
            uv[:, 0] -= c0
            uv[:, 1] -= r0
            # The roof face's plane, z = a u + b v + c, by least squares.
            A = np.c_[uv, np.ones(len(uv))]
            coef, *_ = np.linalg.lstsq(A, ring[:, 2], rcond=None)
            u0, v0 = int(np.floor(uv[:, 0].min())), int(np.floor(uv[:, 1].min()))
            u1, v1 = int(np.ceil(uv[:, 0].max())) + 1, int(np.ceil(uv[:, 1].max())) + 1
            u0, v0 = max(u0, 0), max(v0, 0)
            u1, v1 = min(u1, win.shape[1]), min(v1, win.shape[0])
            if u1 <= u0 or v1 <= v0:
                continue
            mask = Image.new("1", (u1 - u0, v1 - v0), 0)
            ImageDraw.Draw(mask).polygon([(p[0] - u0, p[1] - v0) for p in uv], fill=1, outline=1)
            mk = np.asarray(mask, dtype=bool)
            if not mk.any():
                continue
            vv, uu = np.nonzero(mk)
            z = coef[0] * (uu + u0 + 0.5) + coef[1] * (vv + v0 + 0.5) + coef[2]
            # Keep within the face's own height range (steep faces extrapolate badly).
            z = np.clip(z, ring[:, 2].min(), ring[:, 2].max())
            h = np.clip((z - ground) * 10, 1, 65000).astype(np.uint16)
            sub = win[v0:v1, u0:u1]
            cur = sub[vv, uu]
            sub[vv, uu] = np.maximum(cur, h)
    return r0, c0, win


def main():
    files = sorted(glob.glob(os.path.join(sys.argv[1], "LoD2_*.zip")))
    out = np.lib.format.open_memmap(sys.argv[2], mode="w+", dtype=np.uint16, shape=(RH, RW))
    done = 0
    with Pool(4) as pool:
        for res in pool.imap_unordered(tile, files, chunksize=2):
            done += 1
            if res is not None:
                r0, c0, win = res
                view = out[r0:r0 + win.shape[0], c0:c0 + win.shape[1]]
                np.maximum(view, win, out=view)
            if done % 50 == 0:
                print(f"{done}/{len(files)}", flush=True)
    out.flush()
    print("done", int((out > 0).sum()), "roof samples")


if __name__ == "__main__":
    main()
