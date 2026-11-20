#!/usr/bin/env python3
"""Build the GTF Berlin map from OpenStreetMap data.

Usage:
  python3 tools/gen_berlin_map.py <Berlin.osm.pbf> [preview_dir]

Needs pyosmium (pip install osmium) and Pillow. The input can be the BBBike Berlin extract
(https://download.bbbike.org/osm/bbbike/Berlin/Berlin.osm.pbf), which also covers BER airport.

Writes:
  files/berlin.gtfmap   tile map, installed to the SD card with the app
  gtf_map_data.c/.h     landmarks, districts, pickups and parked planes

Map data (c) OpenStreetMap contributors, ODbL 1.0.
"""
import math
import random
import os
import struct
import sys

import osmium
from PIL import Image, ImageDraw

S, W, N, E = 52.330, 13.080, 52.680, 13.770
CHUNK = 32
TILES_W, TILES_H = 52 * CHUNK, 43 * CHUNK
SS = 4

(T_BUILDING, T_ROAD, T_STREET, T_FOOT, T_PARK, T_WATER, T_RUNWAY, T_APRON) = range(8)

MAJOR = {"motorway", "trunk", "primary", "secondary", "motorway_link", "trunk_link",
         "primary_link", "secondary_link"}
MINOR = {"tertiary", "unclassified", "residential", "living_street"}
GREEN = {
    "leisure": {"park", "garden", "golf_course", "recreation_ground", "nature_reserve"},
    "landuse": {"grass", "forest", "cemetery", "meadow", "farmland", "allotments",
                "recreation_ground", "village_green", "orchard"},
    "natural": {"wood", "heath", "scrub", "grassland"},
}

# Approximate positions (lat, lon). Landmarks show when within a few tiles.
LANDMARKS = [
    ("Brandenburger Tor", 52.5163, 13.3777), ("Reichstag", 52.5186, 13.3762),
    ("Kanzleramt", 52.5202, 13.3690), ("Hauptbahnhof", 52.5251, 13.3694),
    ("Charite", 52.5246, 13.3780), ("Siegessaeule", 52.5145, 13.3501),
    ("Schloss Bellevue", 52.5172, 13.3533), ("Kulturforum", 52.5094, 13.3683),
    ("Potsdamer Platz", 52.5096, 13.3759), ("Holocaust Memorial", 52.5139, 13.3787),
    ("Unter den Linden", 52.5170, 13.3880), ("Friedrichstrasse", 52.5202, 13.3870),
    ("Oranienburger Tor", 52.5276, 13.3878), ("Gendarmenmarkt", 52.5138, 13.3927),
    ("Checkpoint Charlie", 52.5075, 13.3904), ("Anhalter Bahnhof", 52.5034, 13.3818),
    ("Spittelmarkt", 52.5114, 13.4040), ("Museumsinsel", 52.5169, 13.4019),
    ("Berliner Dom", 52.5191, 13.4010), ("Hackescher Markt", 52.5225, 13.4023),
    ("Rosenthaler Platz", 52.5297, 13.4014), ("Nikolaiviertel", 52.5168, 13.4069),
    ("Rotes Rathaus", 52.5185, 13.4083), ("Fernsehturm", 52.5208, 13.4094),
    ("Alexanderplatz", 52.5219, 13.4132), ("Jannowitzbruecke", 52.5150, 13.4180),
    ("Karl-Marx-Allee", 52.5200, 13.4250), ("Ostbahnhof", 52.5108, 13.4348),
    ("East Side Gallery", 52.5050, 13.4397), ("Oberbaumbruecke", 52.5019, 13.4456),
    ("Warschauer Strasse", 52.5055, 13.4490), ("Kottbusser Tor", 52.4990, 13.4180),
    ("Hermannplatz", 52.4870, 13.4245), ("Viktoriapark", 52.4875, 13.3820),
    ("Tempelhofer Feld", 52.4730, 13.4030), ("Flughafen Tempelhof", 52.4830, 13.3890),
    ("Suedkreuz", 52.4755, 13.3655), ("Treptower Park", 52.4880, 13.4700),
    ("Mauerpark", 52.5430, 13.4025), ("Volkspark Friedrichshain", 52.5280, 13.4350),
    ("Zoologischer Garten", 52.5070, 13.3320), ("Gedaechtniskirche", 52.5048, 13.3350),
    ("Kurfuerstendamm", 52.5030, 13.3290), ("KaDeWe", 52.5015, 13.3410),
    ("Schloss Charlottenburg", 52.5209, 13.2957), ("Funkturm", 52.5050, 13.2780),
    ("Olympiastadion", 52.5147, 13.2395), ("Teufelsberg", 52.4975, 13.2410),
    ("Spandauer Zitadelle", 52.5410, 13.2120), ("Ex-Flughafen Tegel", 52.5597, 13.2877),
    ("Botanischer Garten", 52.4550, 13.3050), ("Strandbad Wannsee", 52.4385, 13.1790),
    ("Pfaueninsel", 52.4335, 13.1300), ("Gaerten der Welt", 52.5390, 13.5770),
    ("Schloss Koepenick", 52.4440, 13.5730), ("BER Airport", 52.3667, 13.5033),
    ("BER Terminal 1", 52.3644, 13.5101),
]

# District centers; shown when no landmark is close.
DISTRICTS = [
    ("Mitte", 52.520, 13.400), ("Moabit", 52.528, 13.340), ("Wedding", 52.550, 13.360),
    ("Gesundbrunnen", 52.548, 13.388), ("Prenzlauer Berg", 52.539, 13.424),
    ("Friedrichshain", 52.515, 13.454), ("Kreuzberg", 52.498, 13.403),
    ("Neukoelln", 52.480, 13.435), ("Tempelhof", 52.466, 13.385),
    ("Schoeneberg", 52.483, 13.354), ("Charlottenburg", 52.516, 13.305),
    ("Wilmersdorf", 52.487, 13.315), ("Westend", 52.515, 13.262), ("Spandau", 52.536, 13.200),
    ("Siemensstadt", 52.540, 13.265), ("Reinickendorf", 52.590, 13.330), ("Tegel", 52.587, 13.285),
    ("Frohnau", 52.635, 13.290), ("Heiligensee", 52.615, 13.230), ("Pankow", 52.570, 13.405),
    ("Buch", 52.630, 13.495), ("Weissensee", 52.554, 13.465),
    ("Hohenschoenhausen", 52.565, 13.505), ("Lichtenberg", 52.515, 13.500),
    ("Marzahn", 52.545, 13.565), ("Hellersdorf", 52.535, 13.605), ("Kaulsdorf", 52.510, 13.590),
    ("Mahlsdorf", 52.505, 13.620), ("Koepenick", 52.445, 13.575),
    ("Friedrichshagen", 52.455, 13.625), ("Mueggelsee", 52.437, 13.645),
    ("Mueggelheim", 52.410, 13.665), ("Treptow", 52.490, 13.470), ("Adlershof", 52.435, 13.540),
    ("Johannisthal", 52.445, 13.505), ("Gruenau", 52.415, 13.575),
    ("Schmoeckwitz", 52.375, 13.640), ("Rudow", 52.420, 13.495), ("Britz", 52.445, 13.435),
    ("Buckow", 52.420, 13.435), ("Mariendorf", 52.440, 13.385), ("Marienfelde", 52.420, 13.365),
    ("Lichtenrade", 52.390, 13.405), ("Steglitz", 52.457, 13.320),
    ("Lichterfelde", 52.430, 13.305), ("Dahlem", 52.458, 13.290), ("Zehlendorf", 52.435, 13.260),
    ("Grunewald", 52.480, 13.250), ("Wannsee", 52.420, 13.165), ("Gatow", 52.480, 13.185),
    ("Kladow", 52.455, 13.145), ("Schoenefeld", 52.385, 13.530),
    ("Flughafen BER", 52.362, 13.500),
]
LANDMARK_RADIUS = 9
DISTRICT_RADIUS = 90

START = (52.5163, 13.3790)
WEAPON_SPOTS = ["Checkpoint Charlie", "Alexanderplatz", "Hauptbahnhof", "Potsdamer Platz",
                "Hackescher Markt", "Kottbusser Tor", "Hermannplatz", "Kurfuerstendamm",
                "Olympiastadion", "Spandauer Zitadelle", "Gaerten der Welt", "BER Terminal 1"]
PLANE_NEAR = "BER Terminal 1"
MAX_PLANES = 8

# City services. Each entry is (type, anchor place, lat offset, lon offset); the anchor is a
# landmark or district above. Hospitals use their own approximate positions.
SHOP_TYPES = ["gun", "food", "spray", "hospital", "police", "safe", "realty", "dealer"]
SHOPS = (
    [("gun", n, 0.002, 0.003) for n in (
        "Wedding", "Friedrichshain", "Neukoelln", "Charlottenburg", "Spandau", "Koepenick",
        "Marzahn", "Schoenefeld", "Moabit", "Lichtenberg", "Tempelhof", "Steglitz", "Pankow",
        "Spittelmarkt")]
    + [("food", n, -0.0015, 0.002) for n in (
        "Alexanderplatz", "Kottbusser Tor", "Hauptbahnhof", "Zoologischer Garten",
        "Warschauer Strasse", "Viktoriapark", "Hermannplatz", "Spandau", "Pankow", "Lichtenberg",
        "Steglitz", "Koepenick", "BER Terminal 1", "Hackescher Markt", "Rosenthaler Platz",
        "Wedding", "Tempelhof", "Marzahn", "Potsdamer Platz", "Oranienburger Tor")]
    + [("spray", n, -0.003, -0.004) for n in (
        "Moabit", "Kreuzberg", "Neukoelln", "Lichtenberg", "Tempelhof", "Reinickendorf",
        "Spandau", "Marzahn", "Steglitz", "Treptow", "Wedding", "Charlottenburg", "Koepenick",
        "Schoenefeld", "Prenzlauer Berg")]
    + [("hospital", None, lat, lon) for lat, lon in (
        (52.5246, 13.3780), (52.4416, 13.3166), (52.5420, 13.3440), (52.4339, 13.4540),
        (52.5267, 13.5660), (52.5360, 13.2060), (52.5960, 13.3150), (52.5260, 13.4400),
        (52.4560, 13.5760), (52.5150, 13.4960))]
    + [("police", n, 0.003, -0.002) for n in (
        "Alexanderplatz", "Flughafen Tempelhof", "Spandau", "Charlottenburg", "Neukoelln",
        "Marzahn", "Pankow", "Koepenick", "Steglitz", "Reinickendorf", "Lichtenberg",
        "Kreuzberg")]
    + [("safe", n, -0.002, -0.002) for n in (
        "Kreuzberg", "Prenzlauer Berg", "Schoeneberg", "Spandau", "Koepenick")]
    + [("realty", n, 0.0015, -0.003) for n in (
        "Unter den Linden", "Kurfuerstendamm", "Kottbusser Tor", "Schoeneberg", "Steglitz",
        "Spandau", "Koepenick", "Pankow", "Lichtenberg", "Zehlendorf")]
    + [("dealer", n, -0.004, 0.004) for n in (
        "Moabit", "Tempelhof", "Marzahn", "Reinickendorf", "Neukoelln", "Charlottenburg",
        "Treptow", "Schoenefeld")]
)

# Houses for sale. Location rating per district (1-10) drives the price with the garage size.
LOCATION = {
    "Mitte": 10, "Moabit": 5, "Wedding": 4, "Gesundbrunnen": 4, "Prenzlauer Berg": 9,
    "Friedrichshain": 7, "Kreuzberg": 8, "Neukoelln": 5, "Tempelhof": 5, "Schoeneberg": 7,
    "Charlottenburg": 9, "Wilmersdorf": 8, "Westend": 8, "Spandau": 4, "Siemensstadt": 3,
    "Reinickendorf": 4, "Tegel": 4, "Frohnau": 7, "Heiligensee": 6, "Pankow": 6, "Buch": 3,
    "Weissensee": 5, "Hohenschoenhausen": 3, "Lichtenberg": 4, "Marzahn": 2, "Hellersdorf": 2,
    "Kaulsdorf": 4, "Mahlsdorf": 4, "Koepenick": 5, "Friedrichshagen": 6, "Mueggelsee": 7,
    "Mueggelheim": 5, "Treptow": 5, "Adlershof": 4, "Johannisthal": 4, "Gruenau": 5,
    "Schmoeckwitz": 5, "Rudow": 4, "Britz": 4, "Buckow": 3, "Mariendorf": 4, "Marienfelde": 3,
    "Lichtenrade": 4, "Steglitz": 6, "Lichterfelde": 6, "Dahlem": 9, "Zehlendorf": 8,
    "Grunewald": 10, "Wannsee": 9, "Gatow": 5, "Kladow": 6, "Schoenefeld": 2,
}
HOUSE_COUNT = 100
HOUSE_BASE = {1: 2500, 2: 9000, 3: 25000, 4: 60000, 5: 120000, 6: 220000}
# Garage size odds (1..6 cars) for cheap, middle and upmarket districts.
GARAGE_ODDS = {
    "low": [5, 4, 2, 0.5, 0.2, 0.1],
    "mid": [3, 4, 3, 1, 0.5, 0.3],
    "high": [1, 2, 3, 3, 2, 2],
}
OVERVIEW_SCALE = 8


def project(lat, lon, scale):
    return ((lon - W) / (E - W) * TILES_W * scale, (N - lat) / (N - S) * TILES_H * scale)


def tile_of(lat, lon):
    x, y = project(lat, lon, 1)
    return int(x), int(y)


def is_green(tags):
    return any(tags.get(k) in v for k, v in GREEN.items())


def aeroway(tags):
    return tags.get("aeroway") or tags.get("disused:aeroway") or tags.get("abandoned:aeroway")


def surface(tags):
    return tags.get("tunnel") in (None, "no") and not tags.get("layer", "0").startswith("-")


class Raster:
    def __init__(self):
        big = (TILES_W * SS, TILES_H * SS)
        small = (TILES_W, TILES_H)
        self.areas = {k: Image.new("L", big, 0) for k in
                      ("green", "water", "plaza", "aerodrome", "apron", "airbldg")}
        self.lines = {k: Image.new("L", small, 0) for k in
                      ("major", "minor", "foot", "runway", "taxiway")}
        self.adraw = {k: ImageDraw.Draw(v) for k, v in self.areas.items()}
        self.ldraw = {k: ImageDraw.Draw(v) for k, v in self.lines.items()}
        self.river = ImageDraw.Draw(self.areas["water"])
        self.aero_boxes = []

    def area(self, kind, outer_inner):
        d = self.adraw[kind]
        for outer, inners in outer_inner:
            if len(outer) > 2:
                d.polygon(outer, fill=255)
            for inner in inners:
                if len(inner) > 2:
                    d.polygon(inner, fill=0)

    def line(self, kind, pts, width):
        if len(pts) < 2:
            return
        d = self.ldraw[kind]
        d.line(pts, fill=255, width=width)
        if width > 1:
            for x, y in pts:
                d.ellipse([x - width / 2, y - width / 2, x + width / 2, y + width / 2], fill=255)


def in_bbox(lat, lon, margin=0.02):
    return S - margin <= lat <= N + margin and W - margin <= lon <= E + margin


def read(pbf, r):
    fp = (osmium.FileProcessor(pbf)
          .with_locations()
          .with_areas(osmium.filter.KeyFilter("natural", "leisure", "landuse", "waterway",
                                              "aeroway", "highway", "place", "building"))
          .with_filter(osmium.filter.EntityFilter(osmium.osm.WAY | osmium.osm.AREA)))
    buildings = []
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
            if tags.get("aeroway") == "aerodrome":
                r.area("aerodrome", rings)
                xs = [p[0] for o, _ in rings for p in o]
                ys = [p[1] for o, _ in rings for p in o]
                r.aero_boxes.append((min(xs), min(ys), max(xs), max(ys)))
            elif aeroway(tags) == "apron":
                r.area("apron", rings)
            elif tags.get("natural") == "water" or tags.get("waterway") == "riverbank":
                r.area("water", rings)
            elif tags.get("highway") == "pedestrian" or tags.get("place") == "square":
                r.area("plaza", rings)
            elif "building" in tags:
                buildings.append(rings)
            elif is_green(tags):
                r.area("green", rings)
            continue

        nodes = [n for n in obj.nodes if n.location.valid()]
        if not nodes or not any(in_bbox(n.lat, n.lon) for n in nodes[::8] + nodes[-1:]):
            continue
        pts = [project(n.lat, n.lon, 1) for n in nodes]
        if not surface(tags):
            continue
        hw = tags.get("highway")
        aw = aeroway(tags)
        ww = tags.get("waterway")
        if hw in MAJOR:
            r.line("major", pts, 2)
        elif hw in MINOR:
            r.line("minor", pts, 1)
        elif hw == "pedestrian" and tags.get("area") != "yes":
            r.line("foot", pts, 1)
        elif aw == "runway":
            r.line("runway", pts, 3)
        elif aw == "taxiway":
            r.line("taxiway", pts, 1)
        elif ww in ("river", "canal"):
            spts = [(x * SS, y * SS) for x, y in pts]
            r.river.line(spts, fill=255, width=SS if ww == "river" else SS // 2)

    # Terminals and hangars stay solid inside the airport grass.
    for rings in buildings:
        xs = [p[0] for o, _ in rings for p in o]
        ys = [p[1] for o, _ in rings for p in o]
        for x0, y0, x1, y1 in r.aero_boxes:
            if min(xs) < x1 and max(xs) > x0 and min(ys) < y1 and max(ys) > y0:
                r.area("airbldg", rings)
                break


def classify(r):
    cov = {k: v.resize((TILES_W, TILES_H), Image.BOX).load() for k, v in r.areas.items()}
    lines = {k: v.load() for k, v in r.lines.items()}
    grid = [bytearray([T_BUILDING]) * TILES_W for _ in range(TILES_H)]
    for y in range(TILES_H):
        row = grid[y]
        for x in range(TILES_W):
            t = T_BUILDING
            if cov["aerodrome"][x, y] >= 128:
                t = T_PARK
            if cov["water"][x, y] >= 80:
                t = T_WATER
            elif cov["green"][x, y] >= 128:
                t = T_PARK
            elif cov["plaza"][x, y] >= 96:
                t = T_FOOT
            if cov["apron"][x, y] >= 128:
                t = T_APRON
            if cov["airbldg"][x, y] >= 128:
                t = T_BUILDING
            if lines["runway"][x, y]:
                t = T_RUNWAY
            elif lines["taxiway"][x, y]:
                t = T_APRON
            if lines["major"][x, y]:
                t = T_ROAD
            elif lines["minor"][x, y]:
                t = T_STREET
            elif lines["foot"][x, y] and t != T_RUNWAY:
                t = T_FOOT
            row[x] = t

    drivable = {T_ROAD, T_STREET, T_FOOT, T_RUNWAY, T_APRON}
    # Movement is axis-aligned, so diagonal-only links get an orthogonal step.
    for y in range(TILES_H - 1):
        for x in range(TILES_W - 1):
            a, b = grid[y][x], grid[y + 1][x + 1]
            c, d = grid[y][x + 1], grid[y + 1][x]
            if a in drivable and b in drivable and c not in drivable and d not in drivable:
                grid[y][x + 1] = a if a != T_FOOT else b
            if c in drivable and d in drivable and a not in drivable and b not in drivable:
                grid[y][x] = c if c != T_FOOT else d

    for y in range(1, TILES_H - 1):
        for x in range(1, TILES_W - 1):
            if grid[y][x] == T_BUILDING and T_ROAD in (
                    grid[y][x - 1], grid[y][x + 1], grid[y - 1][x], grid[y + 1][x]):
                grid[y][x] = T_FOOT

    for x in range(TILES_W):
        grid[0][x] = grid[TILES_H - 1][x] = T_WATER
    for y in range(TILES_H):
        grid[y][0] = grid[y][TILES_W - 1] = T_WATER
    return grid


def nearest(grid, tx, ty, ok, max_r=60, exclude=()):
    for rad in range(max_r):
        best = None
        for y in range(max(0, ty - rad), min(TILES_H, ty + rad + 1)):
            for x in range(max(0, tx - rad), min(TILES_W, tx + rad + 1)):
                if grid[y][x] in ok and (x, y) not in exclude:
                    d = (x - tx) ** 2 + (y - ty) ** 2
                    if best is None or d < best[0]:
                        best = (d, x, y)
        if best:
            return best[1], best[2]
    raise ValueError(f"no tile of {ok} near {tx},{ty}")


def planes(grid, tx, ty):
    spots = []
    for rad in range(1, 40):
        for y in range(ty - rad, ty + rad + 1):
            for x in range(tx - rad, tx + rad + 1):
                if max(abs(x - tx), abs(y - ty)) != rad or not (2 <= x < TILES_W - 2 and 2 <= y < TILES_H - 2):
                    continue
                block = all(grid[y + j][x + i] == T_APRON for j in (-1, 0, 1) for i in (-1, 0, 1))
                if block and all((x - a) ** 2 + (y - b) ** 2 >= 25 for a, b in spots):
                    spots.append((x, y))
                    if len(spots) == MAX_PLANES:
                        return spots
    return spots


def encode_chunk(grid, cx, cy):
    tiles = [grid[cy * CHUNK + j][cx * CHUNK + i] for j in range(CHUNK) for i in range(CHUNK)]
    out = bytearray()
    i = 0
    while i < len(tiles):
        run = 1
        while i + run < len(tiles) and tiles[i + run] == tiles[i] and run < 255:
            run += 1
        out += bytes((run, tiles[i]))
        i += run
    return bytes(out)


def write_map(grid, path):
    cw, ch = TILES_W // CHUNK, TILES_H // CHUNK
    chunks = [encode_chunk(grid, cx, cy) for cy in range(ch) for cx in range(cw)]
    header = struct.pack("<4sHHHH", b"GTFM", 1, TILES_W, TILES_H, CHUNK)
    offset = len(header) + 4 * (len(chunks) + 1)
    index = []
    for c in chunks:
        index.append(offset)
        offset += len(c)
    index.append(offset)
    with open(path, "wb") as f:
        f.write(header)
        f.write(struct.pack(f"<{len(index)}I", *index))
        for c in chunks:
            f.write(c)
    return offset


def c_places(f, name, places, radius):
    f.write(f"const GTFPlace {name}[] = {{\n")
    for n, lat, lon in places:
        x, y = tile_of(lat, lon)
        f.write(f'    {{{x}, {y}, {radius}, "{n}"}},\n')
    f.write("};\n\n")


def shop_spots(grid, used):
    anchors = {n: (lat, lon) for n, lat, lon in LANDMARKS + DISTRICTS}
    out = []
    for kind, anchor, a, b in SHOPS:
        lat, lon = (anchors[anchor][0] + a, anchors[anchor][1] + b) if anchor else (a, b)
        ok = (T_ROAD, T_STREET) if kind == "spray" else (T_FOOT, T_STREET)
        x, y = nearest(grid, *tile_of(lat, lon), ok, exclude=used)
        used.add((x, y))
        out.append((x, y, SHOP_TYPES.index(kind)))
    return out


def overview(grid):
    """1-bit city overview: main roads solid, water dithered."""
    s = OVERVIEW_SCALE
    w, h = TILES_W // s, TILES_H // s
    bits = []
    for oy in range(h):
        row = []
        for ox in range(w):
            counts = [0] * 8
            for y in range(oy * s, oy * s + s):
                for x in range(ox * s, ox * s + s):
                    counts[grid[y][x]] += 1
            if counts[T_ROAD] + counts[T_RUNWAY] >= s:
                on = True
            elif counts[T_WATER] >= s * s // 2:
                on = (ox + oy) % 2 == 0
            else:
                on = False
            row.append(on)
        bits.append(row)
    return w, h, bits


def house_spots(grid, taken):
    rng = random.Random(7)
    centers = {n: tile_of(lat, lon) for n, lat, lon in DISTRICTS}
    ranked = sorted(LOCATION, key=lambda n: (LOCATION[n], n))
    counts = {n: 2 for n in LOCATION}
    for n in ranked[:2 * len(LOCATION) - HOUSE_COUNT]:
        counts[n] = 1
    district_index = {n: i for i, (n, _, _) in enumerate(DISTRICTS)}
    access = (T_ROAD, T_STREET)

    houses = []
    for name in sorted(LOCATION):
        for _ in range(counts[name]):
            cx, cy = centers[name]
            spot = None
            for attempt in range(600):
                r = 30 + attempt // 20
                x, y = cx + rng.randint(-r, r), cy + rng.randint(-r, r)
                if not (1 < x < TILES_W - 2 and 1 < y < TILES_H - 2):
                    continue
                if grid[y][x] not in (T_FOOT, T_STREET):
                    continue
                if not any(grid[y + dy][x + dx] in access for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))):
                    continue
                if any((x - a) ** 2 + (y - b) ** 2 < 36 for a, b in taken):
                    continue
                spot = (x, y)
                break
            if spot is None:
                raise ValueError(f"no house spot in {name}")
            taken.add(spot)
            loc = LOCATION[name]
            tier = "high" if loc >= 8 else "mid" if loc >= 5 else "low"
            garage = rng.choices(range(1, 7), weights=GARAGE_ODDS[tier])[0]
            price = HOUSE_BASE[garage] * (0.4 + 0.3 * loc) * rng.uniform(0.85, 1.15)
            price = max(1000, int(round(price / 500.0)) * 500)
            houses.append((price, spot[0], spot[1], district_index[name], garage, loc))
    houses.sort()
    return houses


PACKAGE_COUNT = 50
PIER_SPACING = 40
MIN_WATER_BODY = 5000


def pier_spots(grid):
    """Piers on the big connected lakes and rivers, for boat smuggling."""
    from collections import deque
    comp = [[0] * TILES_W for _ in range(TILES_H)]
    sizes = {}
    cid = 0
    for y in range(TILES_H):
        for x in range(TILES_W):
            if grid[y][x] != T_WATER or comp[y][x]:
                continue
            cid += 1
            comp[y][x] = cid
            q = deque([(x, y)])
            n = 0
            while q:
                a, b = q.popleft()
                n += 1
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    u, v = a + dx, b + dy
                    if 0 <= u < TILES_W and 0 <= v < TILES_H and grid[v][u] == T_WATER and not comp[v][u]:
                        comp[v][u] = cid
                        q.append((u, v))
            sizes[cid] = n
    land = (T_FOOT, T_PARK, T_STREET, T_ROAD)
    piers = []
    for y in range(3, TILES_H - 3):
        for x in range(3, TILES_W - 3):
            c = comp[y][x]
            if not c or sizes[c] < MIN_WATER_BODY:
                continue
            if not any(grid[y + dy][x + dx] in land for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))):
                continue
            if sum(grid[y + j][x + i] == T_WATER for j in range(-2, 3) for i in range(-2, 3)) < 15:
                continue
            if any((x - a) ** 2 + (y - b) ** 2 < PIER_SPACING ** 2 for a, b, _ in piers):
                continue
            piers.append((x, y, c))
    bodies = sorted({c for _, _, c in piers})
    places = [(n, *tile_of(lat, lon)) for n, lat, lon in LANDMARKS] + [(n, *tile_of(lat, lon)) for n, lat, lon in DISTRICTS]
    out = []
    for x, y, c in piers:
        name = min(places, key=lambda p: (p[1] - x) ** 2 + (p[2] - y) ** 2)[0]
        out.append((x, y, bodies.index(c), name))
    return out


def package_spots(grid, taken):
    """Hidden packages: one tucked into a park or footpath near each district, 50 in total."""
    rng = random.Random(11)
    spots = []
    for name, lat, lon in sorted(DISTRICTS):
        cx, cy = tile_of(lat, lon)
        for attempt in range(800):
            r = 20 + attempt // 25
            x, y = cx + rng.randint(-r, r), cy + rng.randint(-r, r)
            if not (2 < x < TILES_W - 3 and 2 < y < TILES_H - 3):
                continue
            if grid[y][x] not in (T_PARK, T_FOOT):
                continue
            if any((x - a) ** 2 + (y - b) ** 2 < 16 for a, b in taken):
                continue
            if any((x - a) ** 2 + (y - b) ** 2 < 400 for a, b in spots):
                continue
            spots.append((x, y))
            break
    rng.shuffle(spots)
    if len(spots) < PACKAGE_COUNT:
        raise ValueError(f"only {len(spots)} package spots")
    return sorted(spots[:PACKAGE_COUNT], key=lambda p: (p[1], p[0]))


def write_c(grid, root):
    sx, sy = nearest(grid, *tile_of(*START), (T_ROAD, T_STREET, T_FOOT))
    lm = {n: tile_of(lat, lon) for n, lat, lon in LANDMARKS}
    weapons = [nearest(grid, *lm[n], (T_FOOT, T_STREET)) for n in WEAPON_SPOTS]
    plane_spots = planes(grid, *lm[PLANE_NEAR])
    used = set(weapons)
    shops = shop_spots(grid, used)
    houses = house_spots(grid, used | {(x, y) for x, y, _ in shops})
    packages = package_spots(grid, used | {(x, y) for x, y, _ in shops} | {(x, y) for _, x, y, *_ in houses})
    ow, oh, obits = overview(grid)
    piers = pier_spots(grid)

    with open(os.path.join(root, "gtf_map_data.h"), "w") as f:
        f.write("// Generated by tools/gen_berlin_map.py. Do not edit.\n")
        f.write("// Map data (c) OpenStreetMap contributors, ODbL 1.0.\n")
        f.write("#pragma once\n\n#include <stdint.h>\n\n")
        f.write(f"#define GTF_MAP_TILES_W {TILES_W}\n#define GTF_MAP_TILES_H {TILES_H}\n")
        f.write(f"#define GTF_MAP_CHUNK {CHUNK}\n")
        f.write(f"#define GTF_START_TX {sx}\n#define GTF_START_TY {sy}\n")
        f.write(f"#define GTF_LANDMARK_COUNT {len(LANDMARKS)}\n")
        f.write(f"#define GTF_DISTRICT_COUNT {len(DISTRICTS)}\n")
        f.write(f"#define GTF_WEAPON_COUNT {len(weapons)}\n")
        f.write(f"#define GTF_PLANE_COUNT {len(plane_spots)}\n")
        f.write(f"#define GTF_SHOP_COUNT {len(shops)}\n")
        f.write(f"#define GTF_HOUSE_COUNT {len(houses)}\n")
        f.write(f"#define GTF_PACKAGE_COUNT {len(packages)}\n")
        f.write(f"#define GTF_PIER_COUNT {len(piers)}\n")
        f.write(f"#define GTF_OVERVIEW_W {ow}\n#define GTF_OVERVIEW_H {oh}\n")
        f.write(f"#define GTF_OVERVIEW_SCALE {OVERVIEW_SCALE}\n\n")
        f.write("typedef struct {\n    uint16_t tx, ty;\n    uint8_t type;\n} GTFShop;\n\n")
        f.write("typedef struct {\n    uint16_t tx, ty;\n    uint8_t district;\n    uint8_t garage;\n"
                "    uint8_t location;\n    uint32_t price;\n} GTFHouse;\n\n")
        f.write("typedef struct {\n    uint16_t tx, ty;\n    uint8_t radius;\n    const char* name;\n} GTFPlace;\n\n")
        f.write("typedef struct {\n    uint16_t tx, ty;\n} GTFSpot;\n\n")
        f.write("extern const GTFPlace gtf_landmarks[GTF_LANDMARK_COUNT];\n")
        f.write("extern const GTFPlace gtf_districts[GTF_DISTRICT_COUNT];\n")
        f.write("extern const GTFSpot gtf_weapon_spots[GTF_WEAPON_COUNT];\n")
        f.write("extern const GTFSpot gtf_plane_spots[GTF_PLANE_COUNT];\n")
        f.write("extern const GTFShop gtf_shops[GTF_SHOP_COUNT];\n")
        f.write("extern const GTFHouse gtf_houses[GTF_HOUSE_COUNT];\n")
        f.write("extern const GTFSpot gtf_packages[GTF_PACKAGE_COUNT];\n")
        f.write("typedef struct {\n    uint16_t tx, ty;\n    uint8_t water; // connected water body\n    const char* name;\n} GTFPier;\n\n")
        f.write("extern const GTFPier gtf_piers[GTF_PIER_COUNT];\n")
        f.write("extern const uint8_t gtf_overview[];\n")

    with open(os.path.join(root, "gtf_map_data.c"), "w") as f:
        f.write("// Generated by tools/gen_berlin_map.py. Do not edit.\n")
        f.write("// Map data (c) OpenStreetMap contributors, ODbL 1.0.\n")
        f.write('#include "gtf_map_data.h"\n\n')
        c_places(f, "gtf_landmarks", LANDMARKS, LANDMARK_RADIUS)
        c_places(f, "gtf_districts", DISTRICTS, DISTRICT_RADIUS)
        for name, spots in (("gtf_weapon_spots", weapons), ("gtf_plane_spots", plane_spots), ("gtf_packages", packages)):
            f.write(f"const GTFSpot {name}[] = {{\n")
            for x, y in spots:
                f.write(f"    {{{x}, {y}}},\n")
            f.write("};\n\n")
        f.write("const GTFShop gtf_shops[] = {\n")
        for x, y, t in shops:
            f.write(f"    {{{x}, {y}, {t}}},\n")
        f.write("};\n\n")
        f.write("// Sorted from cheapest to most expensive.\n")
        f.write("const GTFHouse gtf_houses[] = {\n")
        for price, x, y, d, garage, loc in houses:
            f.write(f"    {{{x}, {y}, {d}, {garage}, {loc}, {price}}},\n")
        f.write("};\n\n")
        f.write("const GTFPier gtf_piers[] = {\n")
        for x, y, c, name in piers:
            f.write(f'    {{{x}, {y}, {c}, "{name}"}},\n')
        f.write("};\n\n")
        # XBM layout: rows padded to whole bytes, least significant bit first.
        data = []
        for row in obits:
            for b in range(0, len(row), 8):
                data.append(sum(1 << i for i, on in enumerate(row[b:b + 8]) if on))
        f.write("const uint8_t gtf_overview[] = {\n")
        for i in range(0, len(data), 24):
            f.write("    " + ",".join(f"0x{v:02x}" for v in data[i:i + 24]) + ",\n")
        f.write("};\n")


COLORS = {T_BUILDING: (90, 90, 90), T_ROAD: (255, 255, 255), T_STREET: (200, 200, 200),
          T_FOOT: (230, 200, 150), T_PARK: (60, 160, 60), T_WATER: (40, 90, 200),
          T_RUNWAY: (20, 20, 20), T_APRON: (150, 150, 190)}


def preview(grid, out_dir):
    img = Image.new("RGB", (TILES_W, TILES_H))
    px = img.load()
    for y in range(TILES_H):
        row = grid[y]
        for x in range(TILES_W):
            px[x, y] = COLORS[row[x]]
    full = img.copy()
    d = ImageDraw.Draw(full)
    for n, lat, lon in DISTRICTS:
        x, y = tile_of(lat, lon)
        d.text((x - 3 * len(n), y - 5), n, fill=(200, 0, 0))
    full.save(os.path.join(out_dir, "berlin_map.png"))
    bx, by = tile_of(52.366, 13.505)
    img.crop((bx - 110, by - 60, bx + 110, by + 60)).resize((880, 480), Image.NEAREST).save(
        os.path.join(out_dir, "ber_airport.png"))


if __name__ == "__main__":
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
    raster = Raster()
    read(sys.argv[1], raster)
    grid = classify(raster)
    os.makedirs(os.path.join(root, "files"), exist_ok=True)
    size = write_map(grid, os.path.join(root, "files", "berlin.gtfmap"))
    print(f"map: {TILES_W}x{TILES_H} tiles, {size} bytes", file=sys.stderr)
    write_c(grid, root)
    if len(sys.argv) > 2:
        preview(grid, sys.argv[2])
