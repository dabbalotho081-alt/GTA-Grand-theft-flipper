# GTF - Grand Theft Flipper

A GTA 2-style top-down crime game for the Flipper Zero.

## Gameplay

Navigate a procedurally generated city on foot or by car. Steal vehicles, evade the cops, and rack up your score.

### Controls

| Button | On Foot | In Car |
|--------|---------|--------|
| D-Pad  | Walk    | Steer  |
| OK     | Enter car / Shoot | Exit car |
| Back   | Menu / Exit car | Exit car |

### Features

- **Top-down scrolling city** with roads, buildings, parks, and water
- **Steal cars** from the streets and drive around at high speed
- **Wanted system** (1-5 stars) - cops chase you when you cause trouble
- **NPC pedestrians** roaming the sidewalks
- **Weapon pickups** - find guns on certain street corners
- **Health system** - heal in parks, avoid cop bullets
- **Score tracking** - earn points from car theft, running over NPCs, and taking down cops

### Wanted Levels

| Stars | Response |
|-------|----------|
| 1     | One cop on foot |
| 2     | Two cops on foot |
| 3     | Cops in cars |
| 4     | Cops shoot at you |
| 5     | Maximum pursuit |

Wanted level decays over time if you stay out of trouble.

## Building

Place this folder inside `applications_external/` in your Flipper Zero firmware source tree, then build:

```bash
./fbt fap_gtf
```

Install the resulting `.fap` file to your Flipper Zero's SD card under `apps/Games/`.

## Structure

```
├── application.fam    # Flipper app manifest
├── gtf.c              # App entry point and main loop
├── gtf.h              # Game structs and constants
├── gtf_game.c         # Game logic, AI, physics
├── gtf_draw.c         # Rendering (map, sprites, HUD)
├── gtf_map.h          # Procedural city map generation
└── images/
    └── gtf_10px.png   # App icon
```
