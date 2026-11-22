#!/usr/bin/env python3
"""Builds the PC game's Berlin from OpenStreetMap, at twice the detail of the Flipper map
(about 14 m per tile instead of 28 m), with real building footprints and heights, railways,
open ground and courtyards, and the street names for the GPS.

Usage:
  python3 pc/tools/gen_city.py <Berlin.osm.pbf> [preview.png]

Needs pyosmium, numpy and Pillow. The input is the BBBike Berlin extract
(https://download.bbbike.org/osm/bbbike/Berlin/Berlin.osm.pbf), which also covers BER airport.

Writes pc/data/city.tiles, city.heights, city.names and streets.txt. Each is "GTF" + a letter,
then width, height and chunk size (u16), an offset per 32x32 chunk and one past the end (u32),
then each chunk run-length coded: (run, value) pairs, with 2-byte values in city.names.

Map data (c) OpenStreetMap contributors, ODbL 1.0.
"""
import os
import struct
import sys
import unicodedata

import numpy as np
import osmium
from PIL import Image, ImageDraw

Image.MAX_IMAGE_PIXELS = None

# The same box as the Flipper map, so places line up: Flipper tile x 2 = PC tile.
S, W, N, E = 52.330, 13.080, 52.680, 13.770
K = 2
CHUNK = 32
TW, TH = 52 * CHUNK * K, 43 * CHUNK * K
SS = 4  # areas are drawn at 4x4 samples per tile
METRES_PER_TILE = (E - W) * 111320 * 0.6088 / TW
PX_PER_M = SS / METRES_PER_TILE

(T_BUILDING, T_ROAD, T_STREET, T_FOOT, T_PARK, T_WATER, T_RUNWAY, T_APRON, T_RAIL, T_LOT,
 T_FOREST, T_SAND) = range(12)

ROAD_WIDTH = {  # carriageway width in metres
    "motorway": 22, "trunk": 20, "primary": 18, "secondary": 15, "tertiary": 12,
    "motorway_link": 8, "trunk_link": 8, "primary_link": 8, "secondary_link": 8,
    "tertiary_link": 7, "unclassified": 8, "residential": 8, "living_street": 6,
}
MAJOR = {"motorway", "trunk", "primary", "secondary", "motorway_link", "trunk_link",
         "primary_link", "secondary_link"}
GREEN = {
    "leisure": {"park", "garden", "golf_course", "recreation_ground", "nature_reserve", "pitch",
                "playground", "dog_park", "common"},
    "landuse": {"grass", "cemetery", "meadow", "farmland", "allotments", "recreation_ground",
                "village_green", "orchard", "greenfield", "flowerbed", "plant_nursery"},
    "natural": {"heath", "scrub", "grassland", "wetland"},
}
FOREST = {("landuse", "forest"), ("natural", "wood")}
SAND = {("natural", "beach"), ("natural", "sand"), ("leisure", "beach_resort")}
RAILS = {"rail", "light_rail", "narrow_gauge", "subway", "preserved"}

# Typical heights (m) by building type when OSM has neither height nor levels.
TYPE_HEIGHT = {
    "house": 9, "detached": 9, "semidetached_house": 9, "bungalow": 5, "terrace": 12,
    "garage": 3.5, "garages": 3.5, "shed": 3, "carport": 3, "hut": 3, "kiosk": 3.5, "cabin": 4,
    "industrial": 10, "warehouse": 10, "retail": 8, "supermarket": 8, "commercial": 18,
    "office": 22, "church": 24, "cathedral": 40, "chapel": 10, "school": 15, "university": 18,
    "hospital": 20, "train_station": 18, "hotel": 22, "apartments": 18, "residential": 16,
    "service": 4, "transformer_tower": 6, "greenhouse": 4, "farm_auxiliary": 6, "roof": 0,
}
DEFAULT_HEIGHT = 14

# Landmarks the game models itself: their OSM buildings are left out, and their real positions
# are written to pc/src/landmark_pos.h. (OSM name fragment -> game name.)
MODELLED = [("Brandenburger Tor", "Brandenburger Tor", 52.5163, 13.3777), ("Fernsehturm", "Fernsehturm", 52.5208, 13.4094),
            ("Siegessäule", "Siegessaeule", 52.5145, 13.3501), ("Funkturm", "Funkturm", 52.5050, 13.2780),
            ("Kaiser-Wilhelm-Gedächtnis", "Gedaechtniskirche", 52.5048, 13.3350),
            ("Reichstagsgebäude", "Reichstag", 52.5186, 13.3762)]


def project(lat, lon, scale):
    return ((lon - W) / (E - W) * TW * scale, (N - lat) / (N - S) * TH * scale)


def in_bbox(lat, lon, margin=0.02):
    return S - margin <= lat <= N + margin and W - margin <= lon <= E + margin


def number(text):
    try:
        return float(str(text).replace("m", "").replace(",", ".").split(";")[0].strip())
    except ValueError:
        return None


def building_height(tags):
    h = number(tags.get("height", ""))
    if h is None:
        levels = number(tags.get("building:levels", ""))
        if levels is not None:
            h = levels * 3.2 + number(tags.get("roof:levels", "0") or 0) * 2.5 + 1.5
    if h is None:
        h = TYPE_HEIGHT.get(tags.get("building"), DEFAULT_HEIGHT)
    return max(0.0, min(h, 250.0))


def ascii_name(name):
    for a, b in (("ä", "ae"), ("ö", "oe"), ("ü", "ue"), ("Ä", "Ae"), ("Ö", "Oe"), ("Ü", "Ue"), ("ß", "ss")):
        name = name.replace(a, b)
    name = unicodedata.normalize("NFKD", name).encode("ascii", "ignore").decode()
    return name.strip()


class City:
    def __init__(self):
        big = (TW * SS, TH * SS)
        self.areas = {k: Image.new("L", big, 0) for k in
                      ("green", "forest", "sand", "water", "plaza", "aerodrome", "apron", "building",
                       "residential", "major", "minor")}
        self.adraw = {k: ImageDraw.Draw(v) for k, v in self.areas.items()}
        self.height = Image.new("L", big, 0)
        self.hdraw = ImageDraw.Draw(self.height)
        small = (TW, TH)
        self.lines = {k: Image.new("L", small, 0) for k in ("major", "minor", "foot", "rail", "runway", "taxiway")}
        self.ldraw = {k: ImageDraw.Draw(v) for k, v in self.lines.items()}
        self.names = Image.new("I", small, 0)
        self.ndraw = ImageDraw.Draw(self.names)
        self.name_ids = {}
        self.buildings = 0
        self.landmarks = {}

    def area(self, kind, rings, value=255, draw=None):
        d = draw or self.adraw[kind]
        for outer, inners in rings:
            if len(outer) > 2:
                d.polygon(outer, fill=value)
            for inner in inners:
                if len(inner) > 2:
                    d.polygon(inner, fill=0)

    def line(self, kind, pts, width=1):
        if len(pts) >= 2:
            self.ldraw[kind].line(pts, fill=255, width=width)

    def wide(self, kind, pts_ss, metres):
        if len(pts_ss) < 2:
            return
        w = max(1, int(round(metres * PX_PER_M)))
        d = self.adraw[kind]
        d.line(pts_ss, fill=255, width=w)
        r = w / 2
        for x, y in pts_ss:
            d.ellipse([x - r, y - r, x + r, y + r], fill=255)

    def name_id(self, name):
        name = ascii_name(name)
        if not name:
            return 0
        if name not in self.name_ids:
            self.name_ids[name] = len(self.name_ids) + 1
        return self.name_ids[name]


def tagged(tags, pairs):
    return any(tags.get(k) == v for k, v in pairs)


def is_green(tags):
    return any(tags.get(k) in v for k, v in GREEN.items())


def surface(tags):
    return tags.get("tunnel") in (None, "no") and not tags.get("layer", "0").strip().startswith("-") \
        and tags.get("location") != "underground"


def read(pbf, c):
    fp = (osmium.FileProcessor(pbf)
          .with_locations()
          .with_areas(osmium.filter.KeyFilter("natural", "leisure", "landuse", "waterway", "water",
                                              "aeroway", "highway", "place", "building", "amenity"))
          .with_filter(osmium.filter.EntityFilter(osmium.osm.WAY | osmium.osm.AREA)))
    for obj in fp:
        tags = dict(obj.tags)
        if obj.is_area():
            first = next(iter(obj.outer_rings()), None)
            first = list(first) if first is not None else []
            if not first or not in_bbox(first[0].lat, first[0].lon, 0.3):
                continue
            rings = [([project(n.lat, n.lon, SS) for n in o],
                      [[project(n.lat, n.lon, SS) for n in i] for i in obj.inner_rings(o)])
                     for o in obj.outer_rings()]
            aw = tags.get("aeroway")
            name = tags.get("name", "")
            hit = None
            for osm, game, lat, lon in MODELLED:
                if osm not in name:
                    continue
                # Only the real one, not a namesake elsewhere (Potsdam has a Brandenburger Tor too).
                xs = [p[0] for o, _ in rings for p in o]
                ys = [p[1] for o, _ in rings for p in o]
                cx, cy = sum(xs) / len(xs) / SS, sum(ys) / len(ys) / SS
                ex, ey = project(lat, lon, 1)
                d2 = (cx - ex) ** 2 + (cy - ey) ** 2
                if d2 < 6 ** 2:
                    hit = game
                if d2 < 40 ** 2 and (game not in c.landmarks or d2 < c.landmarks[game][2]):
                    c.landmarks[game] = (cx, cy, d2)
            if "building" in tags and tags.get("building") not in ("no", "roof", "construction") \
                    and surface(tags):
                if hit and hit != "Reichstag":
                    continue  # these have their own models
                c.area("building", rings)
                h = building_height(tags)
                c.area(None, rings, value=max(1, min(255, int(round(h / 2)))), draw=c.hdraw)
                c.buildings += 1
            elif aw == "aerodrome":
                c.area("aerodrome", rings)
            elif aw == "apron":
                c.area("apron", rings)
            elif tags.get("natural") == "water" or tags.get("waterway") == "riverbank" or "water" in tags \
                    and tags.get("natural") != "wetland":
                c.area("water", rings)
            elif tags.get("highway") == "pedestrian" or tags.get("place") == "square":
                c.area("plaza", rings)
            elif tagged(tags, FOREST):
                c.area("forest", rings)
            elif tagged(tags, SAND):
                c.area("sand", rings)
            elif is_green(tags):
                c.area("green", rings)
            elif tags.get("landuse") == "residential":
                c.area("residential", rings)
            continue

        nodes = [n for n in obj.nodes if n.location.valid()]
        if not nodes or not any(in_bbox(n.lat, n.lon) for n in nodes[::8] + nodes[-1:]):
            continue
        if not surface(tags):
            continue
        pts = [project(n.lat, n.lon, 1) for n in nodes]
        hw, rw, aw, ww = tags.get("highway"), tags.get("railway"), tags.get("aeroway"), tags.get("waterway")
        if hw in ROAD_WIDTH:
            kind = "major" if hw in MAJOR else "minor"
            lanes = number(tags.get("lanes", ""))
            metres = ROAD_WIDTH[hw] if lanes is None else max(ROAD_WIDTH[hw] * 0.6, lanes * 3.4)
            c.wide(kind, [(x * SS, y * SS) for x, y in pts], metres)
            c.line(kind, pts)
            nid = c.name_id(tags.get("name", ""))
            if nid:
                c.ndraw.line(pts, fill=nid, width=max(1, int(round(metres / METRES_PER_TILE + 0.3))))
        elif hw == "pedestrian" and tags.get("area") != "yes":
            c.line("foot", pts)
        elif rw in RAILS:
            c.line("rail", pts)
        elif aw == "runway":
            c.line("runway", pts, 5)
        elif aw == "taxiway":
            c.line("taxiway", pts, 2)
        elif ww in ("river", "canal"):
            c.wide("water", [(x * SS, y * SS) for x, y in pts], 40 if ww == "river" else 18)


def coverage(img):
    a = np.asarray(img, dtype=np.uint16)
    return a.reshape(TH, SS, TW, SS).mean(axis=(1, 3)) / 255.0


def classify(c):
    cov = {k: coverage(v) for k, v in c.areas.items()}
    line = {k: np.asarray(v) > 0 for k, v in c.lines.items()}
    g = np.full((TH, TW), T_LOT, dtype=np.uint8)
    g[cov["aerodrome"] > 0.5] = T_PARK
    g[cov["green"] > 0.5] = T_PARK
    g[cov["forest"] > 0.5] = T_FOREST
    g[cov["sand"] > 0.5] = T_SAND
    g[cov["plaza"] > 0.4] = T_FOOT
    g[cov["water"] > 0.3] = T_WATER
    g[cov["apron"] > 0.5] = T_APRON
    g[cov["building"] > 0.45] = T_BUILDING
    g[line["rail"]] = T_RAIL
    g[line["runway"]] = T_RUNWAY
    g[line["taxiway"]] = T_APRON
    g[line["foot"] & (g != T_WATER)] = T_FOOT
    g[(cov["minor"] > 0.35) | line["minor"]] = T_STREET
    g[(cov["major"] > 0.35) | line["major"]] = T_ROAD

    # Gardens: open ground in housing areas with few buildings around (the suburbs).
    bld = (g == T_BUILDING).astype(np.float32)
    k = 7
    pad = np.pad(bld, k // 2, mode="edge")
    dens = np.zeros_like(bld)
    for dy in range(k):
        for dx in range(k):
            dens += pad[dy:dy + TH, dx:dx + TW]
    dens /= k * k
    g[(g == T_LOT) & (cov["residential"] > 0.5) & (dens < 0.28)] = T_PARK

    # Movement is axis-aligned, so diagonal-only links get an orthogonal step.
    drivable = np.isin(g, [T_ROAD, T_STREET, T_FOOT, T_RUNWAY, T_APRON, T_LOT, T_RAIL])
    for _ in range(2):
        a, b = drivable[:-1, :-1], drivable[1:, 1:]
        cc, d = drivable[:-1, 1:], drivable[1:, :-1]
        m1 = a & b & ~cc & ~d
        ys, xs = np.nonzero(m1)
        g[ys, xs + 1] = np.where(g[ys, xs] == T_FOOT, g[ys + 1, xs + 1], g[ys, xs])
        m2 = cc & d & ~a & ~b
        ys, xs = np.nonzero(m2)
        g[ys, xs] = np.where(g[ys, xs + 1] == T_FOOT, g[ys + 1, xs], g[ys, xs + 1])
        drivable = np.isin(g, [T_ROAD, T_STREET, T_FOOT, T_RUNWAY, T_APRON, T_LOT, T_RAIL])

    # Pavements: open ground next to a road.
    road = np.isin(g, [T_ROAD, T_STREET])
    near = np.zeros_like(road)
    near[1:, :] |= road[:-1, :]
    near[:-1, :] |= road[1:, :]
    near[:, 1:] |= road[:, :-1]
    near[:, :-1] |= road[:, 1:]
    g[(g == T_LOT) & near] = T_FOOT

    g[0, :] = g[-1, :] = T_WATER
    g[:, 0] = g[:, -1] = T_WATER

    h = np.asarray(c.height, dtype=np.uint8).reshape(TH, SS, TW, SS).max(axis=(1, 3))
    h = np.where(g == T_BUILDING, np.maximum(h, 2), 0).astype(np.uint8)
    names = np.asarray(c.names, dtype=np.int32)
    names = np.where(np.isin(g, [T_ROAD, T_STREET]), names, 0).astype(np.uint16)
    return g, h, names


def write_rle(path, magic, arr, two_bytes=False):
    cw, ch = TW // CHUNK, TH // CHUNK
    head = magic + struct.pack("<HHH", TW, TH, CHUNK)
    offsets, body = [], bytearray()
    base = len(head) + 4 * (cw * ch + 1)
    for cy in range(ch):
        for cx in range(cw):
            offsets.append(base + len(body))
            flat = arr[cy * CHUNK:(cy + 1) * CHUNK, cx * CHUNK:(cx + 1) * CHUNK].reshape(-1)
            i = 0
            n = len(flat)
            while i < n:
                v = int(flat[i])
                j = i + 1
                while j < n and j - i < 255 and flat[j] == v:
                    j += 1
                body.append(j - i)
                if two_bytes:
                    body += struct.pack("<H", v)
                else:
                    body.append(v)
                i = j
    offsets.append(base + len(body))
    with open(path, "wb") as f:
        f.write(head + struct.pack(f"<{len(offsets)}I", *offsets) + body)
    return base + len(body)


PREVIEW = {T_BUILDING: (90, 84, 92), T_ROAD: (250, 240, 210), T_STREET: (205, 200, 190), T_FOOT: (165, 160, 152),
           T_PARK: (110, 170, 90), T_WATER: (70, 120, 190), T_RUNWAY: (60, 60, 60), T_APRON: (150, 150, 150),
           T_RAIL: (120, 90, 70), T_LOT: (135, 130, 120), T_FOREST: (50, 110, 60), T_SAND: (225, 205, 150)}


def main():
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    out = os.path.join(root, "data")
    os.makedirs(out, exist_ok=True)
    c = City()
    print(f"{TW} x {TH} tiles of {METRES_PER_TILE:.1f} m; reading {sys.argv[1]}...")
    read(sys.argv[1], c)
    print(f"{c.buildings} buildings, {len(c.name_ids)} street names; classifying...")
    g, h, names = classify(c)
    sizes = [write_rle(os.path.join(out, "city.tiles"), b"GTFT", g),
             write_rle(os.path.join(out, "city.heights"), b"GTFH", h),
             write_rle(os.path.join(out, "city.names"), b"GTFN", names, True)]
    with open(os.path.join(out, "streets.txt"), "w", encoding="ascii") as f:
        for name, _ in sorted(c.name_ids.items(), key=lambda kv: kv[1]):
            f.write(name + "\n")
    with open(os.path.join(root, "src", "landmark_pos.h"), "w") as f:
        f.write("// Generated by pc/tools/gen_city.py: where the modelled landmarks really are, in tiles.\n")
        f.write("#pragma once\n\nstatic const struct {\n    const char* name;\n    float tx, ty;\n} LANDMARK_POS[] = {\n")
        for name, (x, y, _) in sorted(c.landmarks.items()):
            f.write(f'    {{"{name}", {x:.1f}f, {y:.1f}f}},\n')
        f.write("};\n")
    print("landmarks:", c.landmarks)
    counts = np.bincount(g.reshape(-1), minlength=12)
    print("bytes:", sizes, "tile counts:", counts.tolist())
    if len(sys.argv) > 2:
        lut = np.zeros((256, 3), dtype=np.uint8)
        for t, col in PREVIEW.items():
            lut[t] = col
        Image.fromarray(lut[g]).save(sys.argv[2])


if __name__ == "__main__":
    main()
