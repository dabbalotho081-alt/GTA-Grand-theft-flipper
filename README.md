# GTF - Grand Theft Flipper

A GTA 2-style top-down crime game for the Flipper Zero, set on a real map of all of Berlin,
including BER airport.

![Map of Berlin used by the game](docs/berlin_map.png)

## The map

The whole city is built from OpenStreetMap data. It covers about 47 x 39 km, from Spandau to
Müggelheim and from Frohnau down to BER at Schönefeld, at about 28 m per tile
(1664 x 1376 tiles).

- Every main road, motorway, and residential street, with sidewalks along the big roads
- The Spree, Havel, Wannsee, Tegeler See, Müggelsee, and the canals, plus bridges
- Parks, forests, allotments, and fields, which you can walk through
- Pedestrian squares such as Pariser Platz and Alexanderplatz
- **BER airport** with its runways, taxiways, aprons, the terminal, and parked planes
- The old runways at Tempelhofer Feld and Tegel
- Tunnels are left out

The map is too big for the Flipper's RAM, so it ships as `berlin.gtfmap` (about 940 KB)
inside the app. It is unpacked to the SD card the first time the app runs. The game only keeps
the 3 x 3 chunks around you in memory (32 x 32 tiles each) and loads new ones as you move.

![BER airport](docs/ber_airport.png)

### Place names

The bottom of the screen shows where you are. Near a landmark it shows the landmark's name,
for example Brandenburger Tor, Reichstag, Alexanderplatz, East Side Gallery, Tempelhofer Feld,
Kurfürstendamm, Olympiastadion, Spandauer Zitadelle, Schloss Köpenick, or BER Terminal 1.
Everywhere else it shows the district: Kreuzberg, Neukölln, Spandau, Marzahn, Köpenick,
Wannsee, Flughafen BER, and so on.

You start at the Brandenburger Tor. Weapons can be picked up at Checkpoint Charlie,
Alexanderplatz, Hauptbahnhof, Potsdamer Platz, Hackescher Markt, Kottbusser Tor,
Hermannplatz, Kurfürstendamm, Olympiastadion, Spandauer Zitadelle, Gärten der Welt, and BER
Terminal 1.

## Controls

| Button | On foot | In car |
|--------|---------|--------|
| D-pad (hold) | Walk | Accelerate / steer; hold the opposite direction to brake and reverse |
| OK | Steal a nearby car, or shoot if armed | Get out |
| Back | Pause menu | Get out |

## Gameplay

- Steal cars and drive anywhere in Berlin, including onto the BER runways, while AI traffic follows the streets
- **Wanted level** (1-5 stars) goes up when you steal cars, run people over, or shoot
- Cops chase you on foot, then in cars from 3 stars, and shoot at you from 4 stars
- You get **BUSTED** if a cop catches you on foot or in a stopped car, and **WASTED** if your health runs out
- Stand in a park to heal
- Wanted level goes down over time if you stay out of trouble

## Graphics

The Flipper's screen is 128 x 64 pixels in black and white, so the game gets its detail from:

- **3D buildings** in the GTA 2 style. Roofs lean away from the screen center as you move, with walls
  underneath. Blocks have three heights, and roofs have hatching, parapets, vents, and skylights.
- **Sprites** with outlines and drop shadows: four car types, police cars with flashing light bars,
  airliners, and walking animations for the player, pedestrians, and cops
- **Effects**: rippling water, trees and bushes, zebra crossings, muzzle flashes, sparks, tire smoke
  when braking hard, and screen shake on crashes and hits
- **HUD** with a heart and health bar, wanted stars, money, ammo, and the area name
- **Title screen** with a Berlin skyline, including the Brandenburger Tor and the Fernsehturm

Sprites are written as ASCII art in `tools/gen_sprites.py`, which generates `gtf_sprites.h`.

![Screenshots](docs/screenshots.png)

## Building

With [uFBT](https://github.com/flipperdevices/flipperzero-ufbt):

```bash
pip install ufbt
ufbt            # builds dist/gtf.fap
ufbt launch     # builds, installs and runs on a connected Flipper
```

Or place this folder in `applications_user/` of a firmware tree and run `./fbt fap_gtf`.
Copy `gtf.fap` to `apps/Games/` on the SD card. The first start takes a little longer while
the map is unpacked.

## Regenerating the map

`files/berlin.gtfmap` and `gtf_map_data.c/.h` are generated from an OpenStreetMap extract:

```bash
pip install osmium pillow
curl -O https://download.bbbike.org/osm/bbbike/Berlin/Berlin.osm.pbf
python3 tools/gen_berlin_map.py Berlin.osm.pbf [preview_dir]
```

The bounding box, map size, landmarks, districts, weapon spots, and planes are set at the top
of the script.

### Map file format

`berlin.gtfmap` is little-endian:

- Header: `"GTFM"`, version (u16), width and height in tiles (u16 each), chunk size (u16)
- Chunk index: one u32 file offset per chunk, row by row, plus one end offset
- Chunks: run-length encoded `(count, tile)` byte pairs, with tiles row by row inside the chunk

Tile values: 0 building, 1 main road, 2 street, 3 sidewalk/pedestrian, 4 park, 5 water,
6 runway, 7 airport tarmac.

## Structure

```
├── application.fam        # Flipper app manifest
├── gtf.c                  # App entry point and main loop
├── gtf.h                  # Game structs and constants
├── gtf_game.c             # Game logic, AI, physics
├── gtf_draw.c             # Rendering (map, sprites, HUD)
├── gtf_map.c/.h           # Streams map chunks from the SD card
├── gtf_map_data.c/.h      # Generated landmarks, districts, pickups, planes
├── gtf_sprites.h          # Generated sprite bitmaps
├── files/berlin.gtfmap    # Generated map, installed with the app
├── tools/gen_berlin_map.py
├── tools/gen_sprites.py
└── images/gtf_10px.png    # App icon
```

## License of map data

Map data © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright),
available under the Open Database License (ODbL) 1.0. The game shows this credit on its menu
screen. Landmark and district positions are approximate.
