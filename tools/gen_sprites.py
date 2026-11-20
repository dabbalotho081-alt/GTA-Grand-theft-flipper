#!/usr/bin/env python3
"""Generate gtf_sprites.h from the ASCII art below.

'#' is black ink, '.' is white detail, ' ' is transparent. Every sprite gets a 1px white
outline (mask) so it stays readable on any background. Directional sprites are drawn facing
up and rotated for the other directions.
"""
import os

CARS = {
    "sedan": """
 #####
#.###.#
#######
##...##
#.....#
#.###.#
#.###.#
#.###.#
##...##
#######
 #.#.#
""",
    "coupe": """
 #####
#.....#
#.....#
#.###.#
#.#.#.#
#.....#
#.....#
#.###.#
#.....#
 #####
""",
    "van": """
 #####
#.###.#
#######
##...##
#######
#.....#
#.###.#
#.....#
#.###.#
#.....#
#.###.#
#######
 #.#.#
""",
    "sports": """
  ###
 #.#.#
#######
##...##
#.....#
##...##
#######
#.###.#
#######
 ## ##
""",
}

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

    car_names = list(CARS)
    rows = []
    for name in car_names:
        rows.append("{" + ", ".join(o.sprite(d, True) for d in directions(parse(CARS[name]))) + "}")
    defs.append(f"#define GTF_SPRITE_CAR_TYPES {len(car_names)}")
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


if __name__ == "__main__":
    main()
