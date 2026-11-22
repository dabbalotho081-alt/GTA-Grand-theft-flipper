#!/usr/bin/env python3
"""Builds the PC game's Berlin from OpenStreetMap, at twice the detail of the Flipper map
(about 14 m per tile instead of 28 m), with real building footprints and heights, railways,
open ground and courtyards, and the street names for the GPS.

Usage:
  python3 pc/tools/gen_city.py <Berlin.osm.pbf> [preview.png] [lod2.npy] [ortho.npy]

lod2.npy is the roof height grid from gen_lod2.py (Berlin's official 3D building model). With it,
every building in Berlin gets its real roof shape and height in shape.z: a 3x3 grid of roof heights
over each building tile. ortho.npy is the aerial photo mosaic from gen_ortho.py: each building
tile's roof gets its real colour, the median of the photo pixels on its roof.

Needs pyosmium, numpy and Pillow. The input is the BBBike Berlin extract
(https://download.bbbike.org/osm/bbbike/Berlin/Berlin.osm.pbf), which also covers BER airport.

Writes, in pc/data, one byte per tile for each of: tiles.z (what's there), heights.z (buildings,
metres / 2), style.z (facade colour and material), roof.z (roof colour and shape) and props.z
(street trees, traffic lights, bus stops, U-Bahn entrances, lamps, benches, advertising columns,
zebra crossings, tram tracks); names.z, the street names per tile (32x32 chunks, run-length coded
as (run, u16) triples after a header and an offset per chunk), and streets.z, the names
themselves. Each .z file is "GTFZ", the unpacked size (u32), then raw deflate. The colour
palettes go to pc/src/palette.h.

Map data (c) OpenStreetMap contributors, ODbL 1.0.
"""
import os
import struct
import sys
import unicodedata
import zlib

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

# --- Building looks --------------------------------------------------------------------------------------
# Facade colours (sRGB 0..1), grouped by material; roof colours.
FACADE = [
    (0.88, 0.82, 0.68), (0.84, 0.68, 0.44), (0.85, 0.62, 0.52), (0.68, 0.74, 0.62), (0.76, 0.76, 0.74),
    (0.92, 0.91, 0.88), (0.90, 0.84, 0.60), (0.66, 0.72, 0.78), (0.82, 0.66, 0.66), (0.80, 0.74, 0.64),  # 0-9 plaster
    (0.62, 0.30, 0.22), (0.50, 0.24, 0.18), (0.48, 0.32, 0.24), (0.82, 0.72, 0.50),  # 10-13 brick
    (0.30, 0.45, 0.50), (0.28, 0.38, 0.52), (0.40, 0.44, 0.48), (0.42, 0.36, 0.30),  # 14-17 glass
    (0.86, 0.86, 0.83), (0.74, 0.75, 0.74), (0.82, 0.78, 0.70), (0.86, 0.82, 0.66),  # 18-21 panel
    (0.62, 0.63, 0.64), (0.72, 0.68, 0.60), (0.50, 0.56, 0.62), (0.36, 0.37, 0.38),  # 22-25 industrial
    (0.78, 0.70, 0.56), (0.60, 0.58, 0.54), (0.42, 0.40, 0.38),  # 26-28 stone
    (0.16, 0.16, 0.17), (0.72, 0.20, 0.16), (0.30, 0.48, 0.32),  # 29-31 others
]
ROOF = [
    (0.62, 0.30, 0.20), (0.45, 0.20, 0.16), (0.40, 0.28, 0.22), (0.24, 0.24, 0.26), (0.32, 0.34, 0.38),
    (0.50, 0.50, 0.52), (0.66, 0.66, 0.66), (0.20, 0.20, 0.20), (0.58, 0.56, 0.52), (0.36, 0.46, 0.30),
    (0.40, 0.62, 0.52), (0.58, 0.60, 0.62), (0.30, 0.40, 0.46), (0.70, 0.25, 0.20), (0.85, 0.85, 0.83),
    (0.18, 0.22, 0.32),
]
(M_PLASTER, M_BRICK, M_GLASS, M_PANEL, M_INDUSTRIAL, M_STONE) = range(6)
MATERIAL_COLOURS = {M_PLASTER: range(0, 10), M_BRICK: range(10, 13), M_GLASS: range(14, 18), M_PANEL: range(18, 22),
                    M_INDUSTRIAL: range(22, 26), M_STONE: range(26, 29)}
(R_FLAT, R_GABLED, R_HIPPED, R_PYRAMID, R_DOME) = range(5)
ROOF_SHAPES = {"flat": R_FLAT, "gabled": R_GABLED, "double_saltbox": R_GABLED, "saltbox": R_GABLED,
               "gambrel": R_GABLED, "mansard": R_HIPPED, "skillion": R_GABLED, "half-hipped": R_HIPPED,
               "hipped": R_HIPPED, "side_hipped": R_HIPPED, "pyramidal": R_PYRAMID, "dome": R_DOME,
               "onion": R_DOME, "round": R_DOME, "cone": R_PYRAMID}
COLOUR_NAMES = {
    "white": (0.92, 0.92, 0.90), "black": (0.15, 0.15, 0.15), "grey": (0.55, 0.55, 0.55), "gray": (0.55, 0.55, 0.55),
    "lightgrey": (0.75, 0.75, 0.75), "lightgray": (0.75, 0.75, 0.75), "darkgrey": (0.35, 0.35, 0.35),
    "darkgray": (0.35, 0.35, 0.35), "silver": (0.7, 0.7, 0.72), "red": (0.70, 0.22, 0.18),
    "darkred": (0.48, 0.18, 0.15), "maroon": (0.45, 0.16, 0.14), "brown": (0.45, 0.30, 0.22),
    "yellow": (0.90, 0.82, 0.45), "beige": (0.84, 0.78, 0.64), "cream": (0.90, 0.86, 0.72),
    "ivory": (0.92, 0.90, 0.80), "orange": (0.88, 0.56, 0.30), "pink": (0.86, 0.64, 0.64),
    "blue": (0.30, 0.42, 0.62), "lightblue": (0.62, 0.72, 0.84), "green": (0.32, 0.50, 0.34),
    "lightgreen": (0.62, 0.76, 0.58), "tan": (0.76, 0.66, 0.50), "sandybrown": (0.86, 0.66, 0.44),
}
ROOF_MATERIALS = {"roof_tiles": 0, "tile": 0, "clay": 0, "concrete": 5, "metal": 11, "copper": 10, "slate": 4,
                  "tar_paper": 7, "asphalt": 7, "gravel": 8, "glass": 12, "grass": 9, "plants": 9, "eternit": 5,
                  "zinc": 11, "solar_panels": 15, "thatch": 2, "wood": 2}
HOUSES = {"house", "detached", "semidetached_house", "terrace", "bungalow", "farm", "cabin", "church", "chapel",
          "farm_auxiliary", "barn"}


def parse_colour(text):
    text = (text or "").strip().lower().replace(" ", "").replace("_", "")
    if text.startswith("#") and len(text) in (4, 7):
        h = text[1:]
        if len(h) == 3:
            h = "".join(ch * 2 for ch in h)
        try:
            return tuple(int(h[i:i + 2], 16) / 255 for i in (0, 2, 4))
        except ValueError:
            return None
    return COLOUR_NAMES.get(text)


def nearest(palette, rgb, choices=None):
    idxs = choices if choices is not None else range(len(palette))
    return min(idxs, key=lambda i: sum((a - b) ** 2 for a, b in zip(palette[i], rgb)))


def building_look(tags, height, seed):
    """(style byte, roof byte): facade colour (5 bits) and material (3); roof colour (4) and shape (3)."""
    kind = tags.get("building", "yes")
    levels = number(tags.get("building:levels", "")) or height / 3.2
    mat = {"brick": M_BRICK, "glass": M_GLASS, "concrete": M_PANEL, "metal": M_INDUSTRIAL, "steel": M_INDUSTRIAL,
           "stone": M_STONE, "sandstone": M_STONE, "plaster": M_PLASTER, "wood": M_PLASTER}.get(
        (tags.get("building:material") or "").split(";")[0])
    if mat is None:
        if kind in ("office", "commercial") and height >= 35:
            mat = M_GLASS
        elif kind in ("industrial", "warehouse", "retail", "supermarket", "hangar", "service", "manufacture"):
            mat = M_INDUSTRIAL
        elif kind in ("church", "cathedral", "chapel", "government", "public", "palace", "castle"):
            mat = M_STONE if seed % 3 else M_BRICK
        elif kind in ("apartments", "residential", "yes") and levels >= 9:
            mat = M_PANEL  # Plattenbau and post-war blocks
        elif kind in ("school", "university", "college", "train_station") and seed % 2:
            mat = M_BRICK
        elif height > 70:
            mat = M_GLASS
        else:
            mat = M_PLASTER if seed % 9 else M_BRICK
    rgb = parse_colour(tags.get("building:colour"))
    col = nearest(FACADE, rgb, MATERIAL_COLOURS.get(mat)) if rgb else \
        list(MATERIAL_COLOURS[mat])[seed % len(MATERIAL_COLOURS[mat])]
    shape = ROOF_SHAPES.get(tags.get("roof:shape", ""))
    if shape is None:
        shape = (R_GABLED if seed % 3 else R_HIPPED) if kind in HOUSES else R_FLAT
    rrgb = parse_colour(tags.get("roof:colour"))
    if rrgb:
        rcol = nearest(ROOF, rrgb)
    elif tags.get("roof:material") in ROOF_MATERIALS:
        rcol = ROOF_MATERIALS[tags["roof:material"]]
    elif shape == R_DOME:
        rcol = 10
    elif shape != R_FLAT:
        rcol = (0, 0, 1, 2, 3, 4)[seed % 6]
    else:
        rcol = (5, 6, 7, 8, 5, 9)[seed % 6]
    return (col & 31) | (mat << 5), (rcol & 15) | (shape << 4)

# Landmarks the game models itself: their OSM buildings are left out, and their real positions
# are written to pc/src/landmark_pos.h. (OSM name fragment -> game name.)
MODELLED = [("Brandenburger Tor", "Brandenburger Tor", 52.5163, 13.3777), ("Fernsehturm", "Fernsehturm", 52.5208, 13.4094),
            ("Siegessäule", "Siegessaeule", 52.5145, 13.3501), ("Funkturm", "Funkturm", 52.5050, 13.2780),
            ("Kaiser-Wilhelm-Gedächtnis", "Gedaechtniskirche", 52.5048, 13.3350),
            ("Reichstagsgebäude", "Reichstag", 52.5186, 13.3762), ("Berliner Dom", "Berliner Dom", 52.5191, 13.4010),
            ("Berliner Rathaus", "Rotes Rathaus", 52.5185, 13.4083), ("Rotes Rathaus", "Rotes Rathaus", 52.5185, 13.4083),
            ("Oberbaumbrücke", "Oberbaumbruecke", 52.5019, 13.4456),
            ("Hauptbahnhof", "Hauptbahnhof", 52.5251, 13.3694), ("Olympiastadion", "Olympiastadion", 52.5147, 13.2395)]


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
        self.style = Image.new("L", big, 0)
        self.sdraw = ImageDraw.Draw(self.style)
        self.roof = Image.new("L", big, 0)
        self.rdraw = ImageDraw.Draw(self.roof)
        # Street furniture, per tile.
        self.trees = np.zeros((TH, TW), dtype=np.uint8)
        self.feature = np.zeros((TH, TW), dtype=np.uint8)
        small = (TW, TH)
        self.lines = {k: Image.new("L", small, 0) for k in ("major", "minor", "foot", "rail", "runway", "taxiway", "tram")}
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
                style, roof = building_look(tags, h, (obj.id * 2654435761) >> 7)
                c.area(None, rings, value=style, draw=c.sdraw)
                c.area(None, rings, value=roof, draw=c.rdraw)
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
        elif rw == "tram":
            c.line("tram", pts)
        elif aw == "runway":
            c.line("runway", pts, 5)
        elif aw == "taxiway":
            c.line("taxiway", pts, 2)
        elif ww in ("river", "canal"):
            c.wide("water", [(x * SS, y * SS) for x, y in pts], 40 if ww == "river" else 18)


# Street furniture: (feature code, priority when two share a tile).
F_SIGNAL, F_BUS, F_UBAHN, F_LAMP, F_BENCH, F_COLUMN, F_ZEBRA = 1, 2, 3, 4, 5, 6, 7
PRIORITY = {F_SIGNAL: 7, F_UBAHN: 6, F_BUS: 5, F_COLUMN: 4, F_ZEBRA: 3, F_LAMP: 2, F_BENCH: 1}


def node_feature(tags):
    hw = tags.get("highway")
    if hw == "traffic_signals":
        return F_SIGNAL
    if tags.get("railway") == "subway_entrance":
        return F_UBAHN
    if hw == "bus_stop":
        return F_BUS
    if tags.get("advertising") == "column":
        return F_COLUMN
    if hw == "crossing" and (tags.get("crossing") in ("zebra", "uncontrolled", "marked") or tags.get("crossing_ref") == "zebra"):
        return F_ZEBRA
    if hw == "street_lamp":
        return F_LAMP
    if tags.get("amenity") == "bench":
        return F_BENCH
    return 0


def read_nodes(pbf, c):
    fp = (osmium.FileProcessor(pbf)
          .with_filter(osmium.filter.EntityFilter(osmium.osm.NODE))
          .with_filter(osmium.filter.KeyFilter("natural", "highway", "railway", "amenity", "advertising")))
    for n in fp:
        if not n.location.valid() or not in_bbox(n.lat, n.lon, 0):
            continue
        x, y = project(n.lat, n.lon, 1)
        tx, ty = int(x), int(y)
        if not (0 <= tx < TW and 0 <= ty < TH):
            continue
        tags = n.tags
        if tags.get("natural") == "tree":
            if c.trees[ty, tx] < 3:
                c.trees[ty, tx] += 1
            continue
        f = node_feature(tags)
        if f and PRIORITY[f] > PRIORITY.get(int(c.feature[ty, tx]), 0):
            c.feature[ty, tx] = f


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
    # Each tile's facade and roof come from the sample where its building is tallest.
    hs = np.asarray(c.height, dtype=np.uint8).reshape(TH, SS, TW, SS).transpose(0, 2, 1, 3).reshape(TH, TW, SS * SS)
    pick = hs.argmax(axis=2)[..., None]
    style = np.take_along_axis(np.asarray(c.style, dtype=np.uint8).reshape(TH, SS, TW, SS).transpose(0, 2, 1, 3)
                               .reshape(TH, TW, SS * SS), pick, axis=2)[..., 0]
    roof = np.take_along_axis(np.asarray(c.roof, dtype=np.uint8).reshape(TH, SS, TW, SS).transpose(0, 2, 1, 3)
                              .reshape(TH, TW, SS * SS), pick, axis=2)[..., 0]
    style = np.where(g == T_BUILDING, style, 0).astype(np.uint8)
    roof = np.where(g == T_BUILDING, roof, 0).astype(np.uint8)
    tram = np.asarray(c.lines["tram"]) > 0
    props = (np.minimum(c.trees, 3) | (c.feature << 2) | (tram.astype(np.uint8) << 6)).astype(np.uint8)
    props = np.where(np.isin(g, [T_BUILDING, T_WATER]), props & 0x40, props).astype(np.uint8)
    return g, h, names, style, roof, props


def roof_byte(m):
    """Height above ground (m) to a byte: half metres up to 100 m, then 3 m steps; 0 = none."""
    v = np.where(m <= 100, np.round(m * 2), 200 + np.round((m - 100) / 3))
    return np.clip(v, 1, 255).astype(np.uint8)


def lod2_shapes(path, g, h):
    """Each building tile's 3x3 roof heights from the LoD2 grid; also its height for heights.z."""
    lod = np.load(path, mmap_mode="r")
    tiles = lod.reshape(TH, 8, TW, 8)
    samples = np.zeros((TH, TW, 3, 3), dtype=np.uint16)
    for i, a in enumerate((0, 3, 6)):
        for j, b in enumerate((0, 3, 6)):
            samples[:, :, i, j] = np.asarray(tiles[:, a:a + 2, :, b:b + 2]).max(axis=(1, 3))
    samples[g != T_BUILDING] = 0
    have = samples.reshape(TH, TW, 9) > 0
    covered = have.any(axis=2) & (g == T_BUILDING)
    # Where a sample missed the building (a courtyard, the street), use the lowest roof height
    # found on that tile rather than dropping to the ground.
    flat = samples.reshape(TH, TW, 9).astype(np.float32)
    low = np.where(have, flat, np.inf).min(axis=2)
    flat = np.where(have, flat, low[..., None])
    flat[~covered] = 0
    metres = flat / 10
    bytes9 = np.where(covered[..., None], roof_byte(metres), 0).astype(np.uint8)
    top = metres.max(axis=2)
    h = np.where(covered, np.clip(np.ceil(top / 2), 2, 255), h).astype(np.uint8)
    print(f"LoD2 roof shapes for {int(covered.sum())} of {int((g == T_BUILDING).sum())} building tiles")
    return bytes9, h


def roof_colours(path, lod_path, g):
    """Each building tile's real roof colour from the aerial photos, as RGB565 (0 = unknown)."""
    photo = np.load(path, mmap_mode="r")  # 4 px per tile
    lod = np.load(lod_path, mmap_mode="r")  # 8 px per tile
    out = np.zeros((TH, TW), dtype=np.uint16)
    band = 64
    for r0 in range(0, TH, band):
        r1 = min(TH, r0 + band)
        ph = np.asarray(photo[r0 * 4:r1 * 4]).reshape(r1 - r0, 4, TW, 4, 3).transpose(0, 2, 1, 3, 4).reshape(r1 - r0, TW, 16, 3)
        lm = np.asarray(lod[r0 * 8:r1 * 8]).reshape(r1 - r0, 4, 2, TW, 4, 2).max(axis=(2, 5)) > 0
        lm = lm.transpose(0, 2, 1, 3).reshape(r1 - r0, TW, 16)
        blank = ph.min(axis=3) > 245  # outside the photos: white
        use = lm & ~blank & (g[r0:r1] == T_BUILDING)[..., None]
        f = np.where(use[..., None], ph.astype(np.float32), np.nan)
        enough = use.sum(axis=2) >= 3
        with np.errstate(all="ignore"):
            med = np.nanmedian(f, axis=2)
        med = np.nan_to_num(med)
        r = (med[..., 0].astype(np.uint16) >> 3) << 11
        gg = (med[..., 1].astype(np.uint16) >> 2) << 5
        b = med[..., 2].astype(np.uint16) >> 3
        v = (r | gg | b).astype(np.uint16)
        v[v == 0] = 1
        out[r0:r1] = np.where(enough, v, 0)
    print(f"real roof colours for {int((out > 0).sum())} building tiles")
    return out


def shapes_file(g, bytes9, rgb):
    """"GTFS", sizes, an offset per chunk, then for each building tile in each chunk: 9 roof
    heights and its roof colour (RGB565, little-endian; 0 = unknown)."""
    cw, ch = TW // CHUNK, TH // CHUNK
    head = b"GTFS" + struct.pack("<HHH", TW, TH, CHUNK)
    base = len(head) + 4 * (cw * ch + 1)
    offsets, body = [], bytearray()
    for cy in range(ch):
        for cx in range(cw):
            offsets.append(base + len(body))
            gs = g[cy * CHUNK:(cy + 1) * CHUNK, cx * CHUNK:(cx + 1) * CHUNK].reshape(-1)
            bs = bytes9[cy * CHUNK:(cy + 1) * CHUNK, cx * CHUNK:(cx + 1) * CHUNK].reshape(-1, 9)
            cs = rgb[cy * CHUNK:(cy + 1) * CHUNK, cx * CHUNK:(cx + 1) * CHUNK].reshape(-1)
            sel = gs == T_BUILDING
            entries = np.concatenate([bs[sel], cs[sel].astype("<u2").view(np.uint8).reshape(-1, 2)], axis=1)
            body += entries.tobytes()
    offsets.append(base + len(body))
    return head + struct.pack(f"<{len(offsets)}I", *offsets) + bytes(body)


def write_z(path, data):
    """"GTFZ", the unpacked size, then the data as raw deflate."""
    z = zlib.compressobj(9, zlib.DEFLATED, -15, 9)
    packed = z.compress(bytes(data)) + z.flush()
    with open(path, "wb") as f:
        f.write(b"GTFZ" + struct.pack("<I", len(data)) + packed)
    return 8 + len(packed)


def rle(magic, arr, two_bytes=False):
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
    return head + struct.pack(f"<{len(offsets)}I", *offsets) + body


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
    read_nodes(sys.argv[1], c)
    print(f"{c.buildings} buildings, {len(c.name_ids)} street names, {int((c.trees > 0).sum())} tiles with trees; "
          "classifying...")
    g, h, names, style, roof, props = classify(c)
    bytes9 = np.zeros((TH, TW, 9), dtype=np.uint8)
    rgb = np.zeros((TH, TW), dtype=np.uint16)
    if len(sys.argv) > 3:
        bytes9, h = lod2_shapes(sys.argv[3], g, h)
    if len(sys.argv) > 4:
        rgb = roof_colours(sys.argv[4], sys.argv[3], g)
    for old in ("city.tiles", "city.heights", "city.names", "streets.txt"):
        if os.path.exists(os.path.join(out, old)):
            os.remove(os.path.join(out, old))
    streets = "".join(name + "\n" for name, _ in sorted(c.name_ids.items(), key=lambda kv: kv[1])).encode("ascii")
    sizes = {name: write_z(os.path.join(out, name), data) for name, data in (
        ("tiles.z", g.tobytes()), ("heights.z", h.tobytes()), ("style.z", style.tobytes()), ("roof.z", roof.tobytes()),
        ("props.z", props.tobytes()), ("names.z", rle(b"GTFN", names, True)), ("streets.z", streets),
        ("shape.z", shapes_file(g, bytes9, rgb)))}
    with open(os.path.join(root, "src", "palette.h"), "w") as f:
        f.write("// Generated by pc/tools/gen_city.py: facade and roof colours (sRGB) for style.z and roof.z.\n")
        f.write("#pragma once\n\n")
        for name, pal in (("FACADE_COLOURS", FACADE), ("ROOF_COLOURS", ROOF)):
            f.write(f"static const float {name}[{len(pal)}][3] = {{\n")
            for r, gg, b in pal:
                f.write(f"    {{{r:.2f}f, {gg:.2f}f, {b:.2f}f}},\n")
            f.write("};\n")
    with open(os.path.join(root, "src", "landmark_pos.h"), "w") as f:
        f.write("// Generated by pc/tools/gen_city.py: where the modelled landmarks really are, in tiles.\n")
        f.write("#pragma once\n\nstatic const struct {\n    const char* name;\n    float tx, ty;\n} LANDMARK_POS[] = {\n")
        for name, (x, y, _) in sorted(c.landmarks.items()):
            f.write(f'    {{"{name}", {x:.1f}f, {y:.1f}f}},\n')
        f.write("};\n")
    print("landmarks:", c.landmarks)
    counts = np.bincount(g.reshape(-1), minlength=12)
    print("bytes:", sizes, "total", sum(sizes.values()), "tile counts:", counts.tolist())
    print("features:", np.bincount((props >> 2 & 15).reshape(-1), minlength=8).tolist(), "tram tiles:", int((props & 64).sum() // 64))
    if len(sys.argv) > 2:
        lut = np.zeros((256, 3), dtype=np.uint8)
        for t, col in PREVIEW.items():
            lut[t] = col
        Image.fromarray(lut[g]).save(sys.argv[2])


if __name__ == "__main__":
    main()
