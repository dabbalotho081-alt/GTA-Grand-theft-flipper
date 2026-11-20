#!/usr/bin/env python3
"""Build the GTF Berlin tile map from OpenStreetMap data.

Usage:
  python3 tools/gen_berlin_map.py <dir with .osm chunks> [preview.png]

The .osm chunks come from the OSM API map call
(https://api.openstreetmap.org/api/0.6/map?bbox=...) covering the BBOX below.
Map data (c) OpenStreetMap contributors, ODbL 1.0.
"""
import glob
import math
import os
import sys
import xml.etree.ElementTree as ET

from PIL import Image, ImageDraw

S, W, N, E = 52.500, 13.350, 52.530, 13.430
TILES_W, TILES_H = 192, 120
SS = 4

T_BUILDING, T_ROAD, T_STREET, T_FOOT, T_PARK, T_WATER = range(6)

MAJOR = {"motorway", "trunk", "primary", "secondary", "motorway_link", "trunk_link",
         "primary_link", "secondary_link"}
MINOR = {"tertiary", "unclassified", "residential", "living_street"}
PARK_TAGS = [("leisure", "park"), ("leisure", "garden"), ("landuse", "grass"),
             ("landuse", "forest"), ("landuse", "cemetery")]

LANDMARKS = [
    ("Brandenburger Tor", 52.5163, 13.3777),
    ("Reichstag", 52.5186, 13.3762),
    ("Kanzleramt", 52.5202, 13.3690),
    ("Hauptbahnhof", 52.5251, 13.3694),
    ("Charite", 52.5246, 13.3780),
    ("Siegessaeule", 52.5145, 13.3501),
    ("Tiergarten", 52.5140, 13.3610),
    ("Kulturforum", 52.5094, 13.3683),
    ("Potsdamer Platz", 52.5096, 13.3759),
    ("Holocaust Memorial", 52.5139, 13.3787),
    ("Unter den Linden", 52.5170, 13.3880),
    ("Friedrichstrasse", 52.5202, 13.3870),
    ("Oranienburger Tor", 52.5276, 13.3878),
    ("Gendarmenmarkt", 52.5138, 13.3927),
    ("Checkpoint Charlie", 52.5075, 13.3904),
    ("Anhalter Bahnhof", 52.5034, 13.3818),
    ("Spittelmarkt", 52.5114, 13.4040),
    ("Museumsinsel", 52.5169, 13.4019),
    ("Berliner Dom", 52.5191, 13.4010),
    ("Hackescher Markt", 52.5225, 13.4023),
    ("Rosenthaler Platz", 52.5297, 13.4014),
    ("Nikolaiviertel", 52.5168, 13.4069),
    ("Rotes Rathaus", 52.5185, 13.4083),
    ("Fernsehturm", 52.5208, 13.4094),
    ("Alexanderplatz", 52.5219, 13.4132),
    ("Jannowitzbruecke", 52.5150, 13.4180),
    ("Karl-Marx-Allee", 52.5200, 13.4250),
]
START = (52.5163, 13.3790)
WEAPON_SPOTS = ["Checkpoint Charlie", "Alexanderplatz", "Hauptbahnhof", "Potsdamer Platz",
                "Hackescher Markt"]


def project(lat, lon, scale):
    x = (lon - W) / (E - W) * TILES_W * scale
    y = (N - lat) / (N - S) * TILES_H * scale
    return x, y


def load(chunk_dir):
    ways, rels, need = {}, {}, set()
    files = sorted(glob.glob(os.path.join(chunk_dir, "*.osm")))
    for path in files:
        for _, el in ET.iterparse(path):
            if el.tag == "way":
                tags = {t.get("k"): t.get("v") for t in el.findall("tag")}
                nds = [int(n.get("ref")) for n in el.findall("nd")]
                ways[int(el.get("id"))] = (tags, nds)
                el.clear()
            elif el.tag == "relation":
                tags = {t.get("k"): t.get("v") for t in el.findall("tag")}
                mem = [(m.get("role"), int(m.get("ref"))) for m in el.findall("member")
                       if m.get("type") == "way"]
                rels[int(el.get("id"))] = (tags, mem)
                el.clear()
    for tags, nds in ways.values():
        need.update(nds)
    nodes = {}
    for path in files:
        for _, el in ET.iterparse(path):
            if el.tag == "node":
                nid = int(el.get("id"))
                if nid in need:
                    nodes[nid] = (float(el.get("lat")), float(el.get("lon")))
                el.clear()
    return nodes, ways, rels


def coords(nodes, nds, scale):
    return [project(*nodes[n], scale) for n in nds if n in nodes]


def is_park(tags):
    return any(tags.get(k) == v for k, v in PARK_TAGS)


def is_water_area(tags):
    return tags.get("natural") == "water" or tags.get("waterway") == "riverbank"


def assemble_rings(ways, members):
    segs = [list(ways[w][1]) for w in members if w in ways]
    rings = []
    while segs:
        ring = segs.pop(0)
        changed = True
        while ring[0] != ring[-1] and changed:
            changed = False
            for i, s in enumerate(segs):
                if s[0] == ring[-1]:
                    ring += s[1:]
                elif s[-1] == ring[-1]:
                    ring += s[::-1][1:]
                elif s[-1] == ring[0]:
                    ring = s[:-1] + ring
                elif s[0] == ring[0]:
                    ring = s[::-1][:-1] + ring
                else:
                    continue
                segs.pop(i)
                changed = True
                break
        rings.append(ring)
    return rings


def area_mask(nodes, ways, rels, pred):
    size = (TILES_W * SS, TILES_H * SS)
    mask = Image.new("L", size, 0)
    d = ImageDraw.Draw(mask)
    for tags, nds in ways.values():
        if pred(tags) and len(nds) > 3 and nds[0] == nds[-1]:
            pts = coords(nodes, nds, SS)
            if len(pts) > 2:
                d.polygon(pts, fill=255)
    for tags, mem in rels.values():
        if tags.get("type") != "multipolygon" or not pred(tags):
            continue
        rel = Image.new("L", size, 0)
        rd = ImageDraw.Draw(rel)
        for role in ("outer", "inner"):
            for ring in assemble_rings(ways, [w for r, w in mem if r == role]):
                pts = coords(nodes, ring, SS)
                if len(pts) > 2:
                    rd.polygon(pts, fill=255 if role == "outer" else 0)
        mask.paste(255, (0, 0), rel)
    return mask


def coverage(mask):
    small = mask.resize((TILES_W, TILES_H), Image.BOX)
    return small.load()


def line_mask(nodes, ways, pred, width_fn):
    mask = Image.new("L", (TILES_W, TILES_H), 0)
    d = ImageDraw.Draw(mask)
    for tags, nds in ways.values():
        if not pred(tags):
            continue
        pts = coords(nodes, nds, 1)
        if len(pts) > 1:
            w = width_fn(tags)
            d.line(pts, fill=255, width=w)
            if w > 1:
                for x, y in pts:
                    d.ellipse([x - w / 2, y - w / 2, x + w / 2, y + w / 2], fill=255)
    return mask.load()


def surface(tags):
    return tags.get("tunnel") in (None, "no") and not tags.get("layer", "0").startswith("-")


def build(chunk_dir):
    nodes, ways, rels = load(chunk_dir)
    print(f"{len(nodes)} nodes, {len(ways)} ways, {len(rels)} relations", file=sys.stderr)

    grid = [[T_BUILDING] * TILES_W for _ in range(TILES_H)]

    park = coverage(area_mask(nodes, ways, rels, is_park))
    water_m = area_mask(nodes, ways, rels, is_water_area)
    wd = ImageDraw.Draw(water_m)
    for tags, nds in ways.values():
        ww = tags.get("waterway")
        if ww in ("river", "canal") and surface(tags):
            pts = coords(nodes, nds, SS)
            if len(pts) > 1:
                wd.line(pts, fill=255, width=SS if ww == "river" else SS // 2)
    water = coverage(water_m)
    plaza = coverage(area_mask(
        nodes, ways, rels,
        lambda t: t.get("highway") == "pedestrian" or t.get("place") == "square"))

    for y in range(TILES_H):
        for x in range(TILES_W):
            if water[x, y] >= 80:
                grid[y][x] = T_WATER
            elif park[x, y] >= 128:
                grid[y][x] = T_PARK
            elif plaza[x, y] >= 96:
                grid[y][x] = T_FOOT

    def hw(t):
        return t.get("highway") if surface(t) else None

    foot = line_mask(nodes, ways, lambda t: hw(t) == "pedestrian" and t.get("area") != "yes",
                     lambda t: 1)
    minor = line_mask(nodes, ways, lambda t: hw(t) in MINOR, lambda t: 1)
    major = line_mask(nodes, ways, lambda t: hw(t) in MAJOR, lambda t: 2)

    for y in range(TILES_H):
        for x in range(TILES_W):
            if major[x, y]:
                grid[y][x] = T_ROAD
            elif minor[x, y]:
                grid[y][x] = T_STREET
            elif foot[x, y]:
                grid[y][x] = T_FOOT

    # Movement is axis-aligned, so diagonal-only road links must get an orthogonal step.
    def drivable(v):
        return v in (T_ROAD, T_STREET, T_FOOT)

    for y in range(TILES_H - 1):
        for x in range(TILES_W - 1):
            a, b = grid[y][x], grid[y + 1][x + 1]
            c, d = grid[y][x + 1], grid[y + 1][x]
            if drivable(a) and drivable(b) and not drivable(c) and not drivable(d):
                grid[y][x + 1] = a if a != T_FOOT else b
            if drivable(c) and drivable(d) and not drivable(a) and not drivable(b):
                grid[y][x] = c if c != T_FOOT else d

    # Sidewalks between big roads and buildings.
    for y in range(TILES_H):
        for x in range(TILES_W):
            if grid[y][x] != T_BUILDING:
                continue
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                nx, ny = x + dx, y + dy
                if 0 <= nx < TILES_W and 0 <= ny < TILES_H and grid[ny][nx] == T_ROAD:
                    grid[y][x] = T_FOOT
                    break

    # Water border keeps everything inside the map.
    for x in range(TILES_W):
        grid[0][x] = grid[TILES_H - 1][x] = T_WATER
    for y in range(TILES_H):
        grid[y][0] = grid[y][TILES_W - 1] = T_WATER
    return grid


def nearest(grid, tx, ty, ok):
    best = None
    for y in range(TILES_H):
        for x in range(TILES_W):
            if grid[y][x] in ok:
                d = (x - tx) ** 2 + (y - ty) ** 2
                if best is None or d < best[0]:
                    best = (d, x, y)
    return best[1], best[2]


def landmark_tile(lat, lon):
    x, y = project(lat, lon, 1)
    return int(x), int(y)


def write(grid, out_dir):
    flat = [grid[y][x] for y in range(TILES_H) for x in range(TILES_W)]
    packed = bytes(flat[i] | (flat[i + 1] << 4) for i in range(0, len(flat), 2))

    sx, sy = nearest(grid, *landmark_tile(*START), (T_ROAD, T_STREET, T_FOOT))
    lm = {name: landmark_tile(lat, lon) for name, lat, lon in LANDMARKS}
    weapons = [nearest(grid, *lm[n], (T_FOOT, T_STREET)) for n in WEAPON_SPOTS]

    with open(os.path.join(out_dir, "gtf_map_data.h"), "w") as f:
        f.write("// Generated by tools/gen_berlin_map.py. Do not edit.\n")
        f.write("// Map data (c) OpenStreetMap contributors, ODbL 1.0.\n")
        f.write("#pragma once\n\n#include <stdint.h>\n\n")
        f.write(f"#define GTF_MAP_TILES_W {TILES_W}\n#define GTF_MAP_TILES_H {TILES_H}\n")
        f.write(f"#define GTF_START_TX {sx}\n#define GTF_START_TY {sy}\n")
        f.write(f"#define GTF_LANDMARK_COUNT {len(LANDMARKS)}\n")
        f.write(f"#define GTF_WEAPON_COUNT {len(weapons)}\n\n")
        f.write("typedef struct {\n    uint8_t tx, ty;\n    const char* name;\n} GTFLandmark;\n\n")
        f.write("typedef struct {\n    uint8_t tx, ty;\n} GTFSpot;\n\n")
        f.write("extern const uint8_t gtf_map_tiles[];\n")
        f.write("extern const GTFLandmark gtf_landmarks[GTF_LANDMARK_COUNT];\n")
        f.write("extern const GTFSpot gtf_weapon_spots[GTF_WEAPON_COUNT];\n")

    with open(os.path.join(out_dir, "gtf_map_data.c"), "w") as f:
        f.write("// Generated by tools/gen_berlin_map.py. Do not edit.\n")
        f.write("// Map data (c) OpenStreetMap contributors, ODbL 1.0.\n")
        f.write('#include "gtf_map_data.h"\n\n')
        f.write("const uint8_t gtf_map_tiles[] = {\n")
        for i in range(0, len(packed), 24):
            f.write("    " + ",".join(f"0x{b:02x}" for b in packed[i:i + 24]) + ",\n")
        f.write("};\n\nconst GTFLandmark gtf_landmarks[GTF_LANDMARK_COUNT] = {\n")
        for name, _, _ in LANDMARKS:
            x, y = lm[name]
            f.write(f'    {{{x}, {y}, "{name}"}},\n')
        f.write("};\n\nconst GTFSpot gtf_weapon_spots[GTF_WEAPON_COUNT] = {\n")
        for x, y in weapons:
            f.write(f"    {{{x}, {y}}},\n")
        f.write("};\n")


def preview(grid, path):
    colors = {T_BUILDING: (90, 90, 90), T_ROAD: (255, 255, 255), T_STREET: (200, 200, 200),
              T_FOOT: (230, 200, 150), T_PARK: (60, 160, 60), T_WATER: (40, 90, 200)}
    img = Image.new("RGB", (TILES_W, TILES_H))
    px = img.load()
    for y in range(TILES_H):
        for x in range(TILES_W):
            px[x, y] = colors[grid[y][x]]
    img = img.resize((TILES_W * 4, TILES_H * 4), Image.NEAREST)
    d = ImageDraw.Draw(img)
    for name, lat, lon in LANDMARKS:
        x, y = landmark_tile(lat, lon)
        d.rectangle([x * 4, y * 4, x * 4 + 3, y * 4 + 3], fill=(255, 0, 0))
        d.text((x * 4 + 5, y * 4 - 4), name, fill=(255, 0, 0))
    img.save(path)


if __name__ == "__main__":
    g = build(sys.argv[1])
    write(g, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
    if len(sys.argv) > 2:
        preview(g, sys.argv[2])
