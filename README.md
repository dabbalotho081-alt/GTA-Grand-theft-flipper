# GTF - Grand Theft Flipper

A GTA 2-style top-down crime game for the Flipper Zero, set on a real map of central Berlin.

![Berlin map used by the game](docs/berlin_map.png)

## The map

The city is built from real OpenStreetMap data for Berlin Mitte and Tiergarten
(about 5.4 x 3.3 km, from the Siegessäule to Karl-Marx-Allee). One tile is about 28 m.

- Real streets, with main roads two lanes wide and sidewalks
- The Spree and other waterways, plus bridges where the roads cross them
- Tiergarten and the other parks
- Pedestrian squares such as Pariser Platz and Alexanderplatz
- Tunnels are left out, so the Tiergarten tunnel does not cut through the park

As you move around, the bottom of the screen shows the nearest landmark, for example
Brandenburger Tor, Reichstag, Hauptbahnhof, Potsdamer Platz, Checkpoint Charlie,
Gendarmenmarkt, Museumsinsel, Berliner Dom, Fernsehturm, or Alexanderplatz.

You start at the Brandenburger Tor. Weapons can be picked up at Checkpoint Charlie,
Alexanderplatz, Hauptbahnhof, Potsdamer Platz, and Hackescher Markt.

## Controls

| Button | On foot | In car |
|--------|---------|--------|
| D-pad (hold) | Walk | Accelerate / steer; hold the opposite direction to brake and reverse |
| OK | Steal a nearby car, or shoot if armed | Get out |
| Back | Pause menu | Get out |

## Gameplay

- Steal cars and drive through Berlin's real streets while AI traffic follows the roads
- **Wanted level** (1-5 stars) goes up when you steal cars, run people over, or shoot
- Cops chase you on foot, then in cars from 3 stars, and shoot at you from 4 stars
- You get **BUSTED** if a cop catches you on foot or in a stopped car, and **WASTED** if your health runs out
- Stand in a park to heal
- Wanted level goes down over time if you stay out of trouble

## Building

With [uFBT](https://github.com/flipperdevices/flipperzero-ufbt):

```bash
pip install ufbt
ufbt            # builds dist/gtf.fap
ufbt launch     # builds, installs and runs on a connected Flipper
```

Or place this folder in `applications_user/` of a firmware tree and run `./fbt fap_gtf`.
Copy `gtf.fap` to `apps/Games/` on the SD card.

## Regenerating the map

`gtf_map_data.c` / `gtf_map_data.h` are generated. To rebuild them, download the area in
0.01° chunks from the OSM API (`https://api.openstreetmap.org/api/0.6/map?bbox=...`, covering
lat 52.500-52.530 and lon 13.350-13.430) into a folder, then run:

```bash
python3 tools/gen_berlin_map.py <chunk folder> [preview.png]
```

The script needs Pillow. The bounding box, map size, landmarks, and weapon locations are set at
the top of the script.

## Structure

```
├── application.fam        # Flipper app manifest
├── gtf.c                  # App entry point and main loop
├── gtf.h                  # Game structs and constants
├── gtf_game.c             # Game logic, AI, physics
├── gtf_draw.c             # Rendering (map, sprites, HUD)
├── gtf_map.h              # Tile lookup into the packed map
├── gtf_map_data.c/.h      # Generated Berlin map, landmarks, pickups
├── tools/gen_berlin_map.py
└── images/gtf_10px.png    # App icon
```

## License of map data

Map data © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright),
available under the Open Database License (ODbL) 1.0. The game shows this credit on its menu screen.
