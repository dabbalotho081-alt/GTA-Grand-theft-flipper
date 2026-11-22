# GTF for PC: Grand Theft Flipper, Berlin

A from-scratch PC version of GTF: a top-down crime game set in a real-scale Berlin, for
**Windows** and the **web browser**. It uses the same city map (1664 × 1376 tiles, built from
OpenStreetMap), the same 46 story missions and briefings, and the same seven radio stations as
the Flipper Zero version. Everything else is new: colour graphics at 480 × 270 scaled up to fill
the screen, 3D buildings, smooth car physics with drifting, traffic, crowds, police, a
helicopter, a tank, boats and a real sound synth.

## Play

- **Windows:** download `release/GTF.exe` and run it. There's nothing to install. Your progress
  is saved in `%APPDATA%\GTF\save.dat`. Press F11 or Alt+Enter for fullscreen.
- **Browser:** open `release/gtf.html` in Chrome, Edge, Firefox or Safari. It's one file and works
  offline. Progress is saved in the browser. Double-click for fullscreen. On a phone or tablet
  you get on-screen controls.

## Controls

| Key | On foot | In a vehicle |
| --- | --- | --- |
| Arrows / WASD | Walk | Accelerate, brake/reverse, steer |
| Shift | Sprint | Handbrake (drift) |
| Space / Ctrl | Shoot or punch | |
| E / F / Enter | Get in a vehicle | Get out |
| Q / Tab | Next weapon | |
| R | | Next radio station |
| M | City map | City map |
| Esc / P | Pause | Pause |

An Xbox-style controller works too: left stick or D-pad to move, triggers to drive, A shoot,
X get in/out, B handbrake, Y weapon, RB radio, Start pause, Back map.

## What's in the city

- **Story:** all 46 missions from the Flipper version, with briefings. You go to places, steal
  cars and specific models, take out targets, lose the cops, survive, shoot down the police
  helicopter, destroy a tank, race bikes and boats, and rob shops. Replay any mission you've
  reached from the menu.
- **Free roam:** the whole of Berlin, from Spandau to Köpenick.
- **Police:** one to five stars. Cop cars chase you and the officers get out. From two stars they
  shoot, and from four stars the helicopter comes. Stay out of sight for a while and the stars go
  down. Bribe pickups (stars) take one off, and a Lack & Go respray (pink **P** signs) clears
  them for $100.
- **Shops:** stand at a Späti (green **$** signs) with a gun out to rob the till.
- **Pickups:** weapons (pistol, SMG, shotgun, rockets) at gun shops and around the city, health
  at hospitals, body armor at police stations.
- **Vehicles:** 28 cars and bikes plus 3 boats tied up at the piers, each with its own speed and
  handling. They take damage, smoke, catch fire and explode.
- **Radio:** seven stations in every car: synthwave, techno, G-funk, classical, rock, Schlager and
  punk, all composed for GTF.

## Building

The engine is plain C with no C library, so the same code builds natively and for
WebAssembly. You need Python 3 and [Zig](https://ziglang.org) (`pip install ziglang` works):

```sh
./build.sh                                  # with zig on the PATH
ZIG="python3 -m ziglang" ./build.sh         # with Zig from pip
```

That makes `build/GTF.exe` and `build/gtf.html`. The data files in `../files` are embedded
into both by `tools/embed.py`.

Tests run natively with gcc:

```sh
python3 tools/embed.py build/assets.c
SRC="src/*.c build/assets.c ../gtf_map_data.c ../gtf_cars.c"
gcc -O2 -Isrc test/sim.c $SRC -o test/sim -lm && ./test/sim            # screenshots in test/out
gcc -O1 -fsanitize=address,undefined -Isrc test/missions.c $SRC -o test/missions -lm && ./test/missions
```

`test/missions` force-plays every story mission to check that each one can be finished.

| File | What it does |
| --- | --- |
| `src/core.c` | Maths, strings, loading the map |
| `src/gfx.c` | Drawing: shapes, blending, text |
| `src/render.c` | The city, buildings, vehicles, people and effects |
| `src/world.c` | Player, driving, traffic, crowds, police, weapons, pickups, shops |
| `src/story.c` | Missions and briefings |
| `src/audio.c` | Radio synth and sound effects |
| `src/hud.c` | HUD, radar, city map, menus |
| `src/game.c` | Game states, menus, saving |
| `platform/win32.c`, `platform/web.c`, `web/shell.html` | Windows and browser layers |

## Credits

Map data © OpenStreetMap contributors, available under the Open Database Licence (ODbL 1.0).
The text uses the DejaVu Sans fonts (Bitstream Vera licence). All music, missions, graphics and
characters are original to GTF.
