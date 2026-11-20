#!/usr/bin/env python3
"""Generate gtf_sprites.h from the ASCII art below.

'#' is black ink, '.' is white detail, ' ' is transparent. Every sprite gets a 1px white
outline (mask) so it stays readable on any background. Directional sprites are drawn facing
up and rotated for the other directions.
"""
import os

# Car bodies facing up: '#' black frame, 'b' paint, '.' glass and lights, ' ' transparent.
SHAPES = {
    "micro": """
 ### 
#.b.#
#...#
#bbb#
#bbb#
#...#
#bbb#
 #.# 
""",
    "compact": """
 ##### 
#.bbb.#
##...##
#b...b#
#bbbbb#
#bbbbb#
##...##
#bbbbb#
 #.#.# 
""",
    "hatch": """
 ##### 
#.bbb.#
#bbbbb#
##...##
#b...b#
#bbbbb#
#bbbbb#
#bbbbb#
##...##
 #.#.# 
""",
    "sedan": """
 ##### 
#.bbb.#
#bbbbb#
##...##
#b...b#
#bbbbb#
#bbbbb#
#bbbbb#
##...##
#bbbbb#
 #.#.# 
""",
    "wagon": """
 ##### 
#.bbb.#
#bbbbb#
##...##
#b...b#
#bbbbb#
#bbbbb#
#bbbbb#
#bbbbb#
#b...b#
#bbbbb#
 #.#.# 
""",
    "coupe": """
  ###  
 #.b.# 
#bbbbb#
##...##
#b...b#
#bbbbb#
#bbbbb#
##...##
#bbbbb#
 ## ## 
""",
    "van": """
 ##### 
#.bbb.#
#bbbbb#
##...##
#bbbbb#
#bbbbb#
#bbbbb#
#bbbbb#
#bbbbb#
#bbbbb#
#bbbbb#
#bbbbb#
 #.#.# 
""",
    "pickup": """
 ##### 
#.bbb.#
#bbbbb#
##...##
#b...b#
#bbbbb#
#######
#.....#
#.....#
#.....#
#.....#
#bbbbb#
 #.#.# 
""",
    "suv": """
#######
#.bbb.#
#bbbbb#
##...##
#bbbbb#
#b#b#b#
#bbbbb#
#b#b#b#
#bbbbb#
#b...b#
#bbbbb#
## # ##
""",
    "sports": """
  ###  
 #.b.# 
#bbbbb#
##...##
#b...b#
##...##
#bbbbb#
#bbbbb#
#bbbbb#
 ## ## 
""",
    "muscle": """
 ##### 
#.bbb.#
#bbbbb#
#bbbbb#
##...##
#b...b#
#bbbbb#
##...##
#bbbbb#
#bbbbb#
 #.#.# 
""",
    "cabrio": """
 ##### 
#.bbb.#
#bbbbb#
##...##
#.#.#.#
#.....#
#.#.#.#
#bbbbb#
#bbbbb#
 #.#.# 
""",
    "limo": """
 ##### 
#.bbb.#
#bbbbb#
##...##
#b...b#
#bbbbb#
#b...b#
#bbbbb#
#b...b#
#bbbbb#
#bbbbb#
##...##
#bbbbb#
#bbbbb#
 #.#.# 
""",
    "super": """
   #   
  #b#  
 #bbb# 
#bbbbb#
##...##
#b...b#
#bbbbb#
#bbbbb#
#b###b#
#bbbbb#
 ## ## 
""",
    "hyper": """
  ###  
 #bbb# 
#bbbbb#
#b...b#
##...##
#bbbbb#
#b#b#b#
#bbbbb#
#bbbbb#
#.###.#
 ## ## 
""",
}

# Civilian models, cheapest first: (name, body, paint, price, top speed px/tick, acceleration,
# spawn weight). Rarer cars are better. Paint: dark, light, or stripe (racing stripe).
CAR_MODELS = [
    ("Kiezflitzer", "micro", "light", 1500, 2.3, 0.18, 12),
    ("Rostlaube", "compact", "dark", 2000, 2.4, 0.15, 14),
    ("Stadtfloh", "compact", "light", 2500, 2.5, 0.18, 12),
    ("Kombi 90", "wagon", "dark", 3500, 2.6, 0.15, 10),
    ("Pendler", "hatch", "light", 4000, 2.8, 0.18, 12),
    ("Familia", "sedan", "dark", 5000, 3.0, 0.20, 12),
    ("Lieferblitz", "van", "light", 6000, 2.5, 0.14, 8),
    ("Bauhof", "pickup", "dark", 7500, 2.7, 0.16, 8),
    ("Spree Coupe", "coupe", "light", 8000, 3.2, 0.22, 8),
    ("Allwetter", "suv", "dark", 12000, 2.9, 0.18, 7),
    ("Kombi GT", "wagon", "stripe", 15000, 3.3, 0.24, 4),
    ("Havel Cabrio", "cabrio", "light", 18000, 3.3, 0.22, 4),
    ("Direktor", "sedan", "light", 22000, 3.3, 0.22, 4),
    ("Gelaende X", "suv", "stripe", 28000, 3.3, 0.22, 3),
    ("Ostblitz", "muscle", "dark", 35000, 3.7, 0.26, 2.5),
    ("Tempelhof RS", "sports", "dark", 45000, 3.9, 0.28, 2),
    ("Kudamm Cabrio", "cabrio", "dark", 60000, 3.7, 0.26, 1.6),
    ("Stretch", "limo", "dark", 80000, 3.1, 0.18, 1.2),
    ("Autobahn S", "sports", "stripe", 95000, 4.1, 0.30, 1.0),
    ("Donnerkeil", "muscle", "stripe", 120000, 4.2, 0.30, 0.8),
    ("Nachtfalke", "super", "dark", 180000, 4.4, 0.32, 0.5),
    ("Weisser Blitz", "super", "light", 250000, 4.5, 0.33, 0.35),
    ("Kaiserlimo", "limo", "light", 320000, 3.5, 0.22, 0.3),
    ("Mauerbrecher", "super", "stripe", 450000, 4.7, 0.34, 0.2),
    ("Hyperion", "hyper", "dark", 900000, 5.0, 0.38, 0.1),
]
RARITY = ["Common", "Uncommon", "Rare", "Very rare", "Legendary"]


def rarity_tier(weight):
    for tier, floor in enumerate((8, 3, 1, 0.3)):
        if weight >= floor:
            return tier
    return 4


def paint(shape, style):
    rows = parse(SHAPES[shape])
    mid = len(rows[0]) // 2
    out = []
    for row in rows:
        chars = []
        for x, c in enumerate(row):
            if c == "b":
                c = "." if style == "light" or (style == "stripe" and x == mid) else "#"
            chars.append(c)
        out.append("".join(chars))
    return "\n".join(out)


POLICE = [
    """
 #####
#.###.#
#######
##...##
#.....#
#.....#
#.#.###
#.....#
##...##
#######
 #.#.#
""",
    """
 #####
#.###.#
#######
##...##
#.....#
#.....#
###.#.#
#.....#
##...##
#######
 #.#.#
""",
]

PLAYER = [
    """
 ###
#####
##.##
 ###
 # #
""",
    """
 ###
#####
##.##
 ###
  #
""",
]

PED = [
    """
 #.#
 ###
# # #
 # #
""",
    """
 #.#
 ###
# # #
  #
""",
]

COP = [
    """
#####
 #.#
#####
 ###
 # #
""",
    """
#####
 #.#
#####
 ###
  #
""",
]

HELI = """
  ###
 #...#
 #...#
#######
#######
#######
 #####
  ###
   #
   #
   #
  ###
"""

TANK = """
##.....##
##.###.##
#########
##.....##
##.....##
##.....##
##.....##
##.....##
#########
##.###.##
##.....##
"""

PLANE = """
          #
         ###
         #.#
         ###
         ###
         ###
        #####
      #########
   ###############
 ###################
#######.#####.#######
         ###
         ###
         ###
         ###
       #######
      #########
         ###
"""

STATIC = {
    "tree": """
  ###
 ##.##
##..###
#######
### ###
 #####
  ###
""",
    "bush": """
 ###
##.##
#####
 ###
""",
    "heart": """
 ## ##
#######
#######
 #####
  ###
   #
""",
    "star": """
   #
  ###
#######
 #####
 ## ##
#     #
""",
    "gun": """
#########
#########
 ##.
 ##
""",
    "smg": """
##########
##########
 ## ##
 ## #
""",
    "shotgun": """
###########
###########
   ###
    ##
""",
    "rocket": """
 ##########
###.....###
 ##########
    ##
""",
    "armor": """
#######
#.....#
#.###.#
#.###.#
 #...#
  ###
""",
    "sign_gun": """
   #
 #####
 #   #
### ###
 #   #
 #####
   #
""",
    "sign_food": """
   #
 #####
 ##.##
  ###
  #.#
   #
   #
""",
    "sign_spray": """
 ##  #
 ##
#####
#...#
#####
#...#
#####
""",
    "sign_hospital": """
  ###
  ###
#######
#######
#######
  ###
  ###
""",
    "sign_police": """
#######
#.....#
#.###.#
#.###.#
 #...#
  #.#
   #
""",
    "sign_safe": """
   #
  ###
 #####
#######
 #...#
 #.#.#
 #.#.#
""",
    "sign_realty": """
 ##
#..#
#..####
#..# #
 ##  #
""",
    "sign_dealer": """
 #####
#.....#
#######
#.#.#.#
#######
 #   #
""",
    "sign_sale": """
   #
  #.#
 #...#
#######
#.....#
#.....#
#######
""",
    "sign_home": """
   #
  ###
 #####
#######
##...##
##.#.##
#######
""",
    "flash": """
#   #
 ###
## ##
 ###
#   #
""",
    "splat": """
#  #
 ##
 ###
#  ##
""",
}


def parse(art):
    rows = [r for r in art.split("\n")]
    while rows and not rows[0].strip():
        rows.pop(0)
    while rows and not rows[-1].strip():
        rows.pop()
    w = max(len(r) for r in rows)
    return [r.ljust(w) for r in rows]


def rotate_cw(g):
    h, w = len(g), len(g[0])
    return ["".join(g[h - 1 - y][x] for y in range(h)) for x in range(w)]


def directions(g):
    """Return rows for Up, Down, Left, Right (enum order)."""
    right = rotate_cw(g)
    down = rotate_cw(right)
    left = rotate_cw(down)
    return [g, down, left, right]


def pad(g):
    w = len(g[0])
    return [" " * (w + 2)] + [" " + r + " " for r in g] + [" " * (w + 2)]


def layers(g):
    g = pad(g)
    h, w = len(g), len(g[0])
    solid = [[g[y][x] != " " for x in range(w)] for y in range(h)]
    mask = [[any(0 <= y + j < h and 0 <= x + i < w and solid[y + j][x + i]
                 for j in (-1, 0, 1) for i in (-1, 0, 1)) for x in range(w)] for y in range(h)]
    ink = [[g[y][x] == "#" for x in range(w)] for y in range(h)]
    shadow = [[mask[y][x] and (x + y) % 2 == 0 for x in range(w)] for y in range(h)]
    return w, h, mask, ink, shadow


def xbm(bits):
    out = []
    for row in bits:
        for b in range(0, len(row), 8):
            v = 0
            for i, on in enumerate(row[b:b + 8]):
                if on:
                    v |= 1 << i
            out.append(v)
    return out


class Out:
    def __init__(self):
        self.lines = []
        self.n = 0

    def array(self, bits):
        name = f"spr_bits_{self.n}"
        self.n += 1
        data = ",".join(f"0x{v:02x}" for v in xbm(bits))
        self.lines.append(f"static const uint8_t {name}[] = {{{data}}};")
        return name

    def sprite(self, g, shadow=False):
        w, h, m, i, s = layers(g)
        mn, inn = self.array(m), self.array(i)
        sn = self.array(s) if shadow else "NULL"
        return f"{{{w}, {h}, {mn}, {inn}, {sn}}}"


def main():
    o = Out()
    defs = []

    rows = []
    for name, shape, style, *_ in CAR_MODELS:
        art = paint(shape, style)
        rows.append("{" + ", ".join(o.sprite(d, True) for d in directions(parse(art))) + "}")
    defs.append(f"#define GTF_SPRITE_CAR_TYPES {len(CAR_MODELS)}")
    defs.append("static const GTFSprite spr_cars[GTF_SPRITE_CAR_TYPES][4] = {\n    " + ",\n    ".join(rows) + "};")

    def animated(name, frames, shadow=False):
        rows = ["{" + ", ".join(o.sprite(d, shadow) for d in directions(parse(f))) + "}" for f in frames]
        defs.append(f"static const GTFSprite {name}[{len(frames)}][4] = {{\n    " + ",\n    ".join(rows) + "};")

    animated("spr_police", POLICE, True)
    animated("spr_player", PLAYER)
    animated("spr_ped", PED)
    animated("spr_cop", COP)
    defs.append(f"static const GTFSprite spr_plane = {o.sprite(parse(PLANE), True)};")
    for name, art in (("spr_heli", HELI), ("spr_tank", TANK)):
        sprites = ", ".join(o.sprite(d, True) for d in directions(parse(art)))
        defs.append(f"static const GTFSprite {name}[4] = {{{sprites}}};")
    for name, art in STATIC.items():
        defs.append(f"static const GTFSprite spr_{name} = {o.sprite(parse(art))};")

    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
    with open(os.path.join(root, "gtf_sprites.h"), "w") as f:
        f.write("// Generated by tools/gen_sprites.py. Do not edit.\n#pragma once\n\n")
        f.write("#include <stddef.h>\n#include <stdint.h>\n\n")
        f.write("typedef struct {\n    uint8_t w, h;\n    const uint8_t* mask;\n"
                "    const uint8_t* ink;\n    const uint8_t* shadow;\n} GTFSprite;\n\n")
        f.write("\n".join(o.lines) + "\n\n")
        f.write("\n\n".join(defs) + "\n")
    write_car_table(root)


def write_car_table(root):
    with open(os.path.join(root, "gtf_cars.h"), "w") as f:
        f.write("// Generated by tools/gen_sprites.py. Do not edit.\n#pragma once\n\n#include <stdint.h>\n\n")
        f.write(f"#define GTF_CAR_MODEL_COUNT {len(CAR_MODELS)}\n\n")
        f.write("typedef struct {\n    const char* name;\n    uint32_t price;\n    float top_speed;\n"
                "    float accel;\n    uint16_t weight; // spawn weight x100\n    uint8_t rarity;\n} GTFCarModel;\n\n")
        f.write("extern const GTFCarModel gtf_car_models[GTF_CAR_MODEL_COUNT];\n")
        f.write("extern const char* const gtf_rarity_names[%d];\n" % len(RARITY))
    with open(os.path.join(root, "gtf_cars.c"), "w") as f:
        f.write("// Generated by tools/gen_sprites.py. Do not edit.\n#include \"gtf_cars.h\"\n\n")
        f.write("const GTFCarModel gtf_car_models[GTF_CAR_MODEL_COUNT] = {\n")
        for name, shape, style, price, speed, accel, weight in CAR_MODELS:
            f.write(f'    {{"{name}", {price}, {speed:.2f}f, {accel:.2f}f, {int(round(weight * 100))}, {rarity_tier(weight)}}},\n')
        f.write("};\n\nconst char* const gtf_rarity_names[%d] = {%s};\n" % (len(RARITY), ", ".join(f'"{r}"' for r in RARITY)))


if __name__ == "__main__":
    main()
