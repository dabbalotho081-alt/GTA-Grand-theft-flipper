# GTF for PC: Grand Theft Flipper, Berlin

A 3D open-world crime game set in Berlin, for **Windows** and the **web browser**, with the same
46 story missions and briefings and the same seven radio stations as the Flipper Zero version.

The city is built from OpenStreetMap: all of Berlin and BER airport, 47 × 39 km, on a grid of
about 14 m, at roughly true scale next to the cars and people (a street is as wide as it really
is, and a typical block of flats is about 20 m tall). That's over a million real buildings with their real footprints and heights (inner
courtyards included), every street with its real name, the Spree, the canals and the lakes,
parks and forests, railways, beaches and the airports. The roads follow their real courses and
widths, so you can drive from your own street to anywhere else in the city.

You play from behind your character or car with a chase camera. The city is built in 3D from the
map as you move: streets with markings, pavements and kerbs, parks, trees, street lamps, the Spree
and the canals with quay walls, thousands of buildings with lit windows and shop fronts, and
landmarks like the Fernsehturm, the Brandenburger Tor, the Siegessäule, the Funkturm, the
Gedächtniskirche and the Reichstag dome. A day passes every 20 minutes, from golden hour through
a starry night, with real-time sun shadows, fog and a filmic colour grade.

## Play

- **Windows:** download `release/GTF.exe` and run it. There's nothing to install. It needs
  graphics drivers with OpenGL 3.3, which any PC from the last ten years or so has. Your progress
  is saved in `%APPDATA%\GTF\save.dat`. Press F11 or Alt+Enter for fullscreen.
- **Browser:** open `release/gtf.html` in Chrome, Edge, Firefox or Safari (it needs WebGL2). It's
  one file and works offline. Progress is saved in the browser. Double-click for fullscreen. On a
  phone or tablet you get on-screen controls.

## Controls

| Key | On foot | In a vehicle |
| --- | --- | --- |
| W / Up | Walk forward | Accelerate |
| S / Down | Step back | Brake, reverse |
| A D / Left Right | Turn | Steer |
| Mouse (click into the game first) | Turn | |
| Shift / right mouse button | Sprint | Handbrake (drift) |
| Space / Ctrl / left mouse button | Shoot or punch (aims at whoever's in front of you) | |
| E / F / Enter | Get in a vehicle | Get out |
| Q / Tab | Next weapon | |
| R | | Next radio station |
| M | City map and GPS | City map and GPS |
| Esc / P | Pause | Pause |

An Xbox-style controller works too: left stick or D-pad to move, triggers to drive, A shoot,
X get in/out, B handbrake, Y weapon, RB radio, Start pause, Back map. Esc also lets go of the
mouse.

## The buildings and streets

Every building in Berlin has its real shape and height from the city's official 3D building model
(LoD2, measured from the air): real roofs, gables, towers, steps between taller and lower parts,
and courtyards, sampled every 7 m or so. Buildings outside Berlin (in Brandenburg, round BER) use
OpenStreetMap's roof shapes instead. Roofs have their real colour, taken from Berlin's 2025 aerial
photos: for each 14 m square, the middle colour of the photo pixels on its roof (so a car or a
skylight doesn't change it). Facade colours and materials come from OpenStreetMap where it knows
them (there is no open data of facade colours for the whole city). The rest
are filled in from the kind of building: Gruenderzeit plaster with framed windows and cornices,
brick, glass office towers that light up floor by floor at night, Plattenbau panels, warehouses,
stone churches and public buildings. Houses get pitched tiled roofs and chimneys.

The streets have what's really there: 370,000 street trees, traffic lights at the 10,000 junctions
that have them, BVG bus stops with shelters, blue U-Bahn signs over the stairs, Litfasssaeulen,
benches, street lamps, zebra crossings and tram tracks. BVG double-deckers and ivory taxis drive
among the cars. Landmarks are modelled: the Fernsehturm, Brandenburger Tor, Reichstag dome,
Siegessaeule, Berliner Dom, Rotes Rathaus, Oberbaumbruecke, Hauptbahnhof, Olympiastadion,
Funkturm and Gedaechtniskirche.

## Life in the city

Drivers keep to the right, slow down for bends, keep a gap to the car in front, stop at red
lights and go on green, give way at junctions without lights and stop at zebra crossings, pull
over for police with their sirens on, pass a stopped car, and put
their foot down when there's shooting. Every junction has traffic lights on a cycle of green,
amber and a moment of red both ways. People walk along the pavements, wait at the kerb for green
before crossing, stop for a chat now and then, jump out of the way of cars, and run when there's
trouble. The police find their way to you along the streets instead of driving into walls, and
their officers follow you round corners on foot.

## GPS

Open the city map (M). You're the white arrow, pointing the way you're heading; if you scroll
away, an arrow at the edge points back to you. Arrows move the cursor, Space and Shift zoom from
the whole city down to single streets, and Q jumps between landmarks and then back to you. Enter sets a waypoint (Enter on it again clears
it). The route appears in purple on the radar and the map, with arrows on the road ahead, and a
panel above the radar gives the next turn and the street name: "300 m, turn right onto
Karl-Marx-Allee". Missions are routed in yellow by themselves; R on the map (or the pause menu)
turns that off. Drive off the route and it finds a new one.

## What's in the city

- **Story:** all 46 missions from the Flipper version, with briefings. You go to places, steal
  cars and specific models, take out targets, lose the cops, survive, shoot down the police
  helicopter, destroy a tank, race bikes and boats, and rob shops. Replay any mission you've
  reached from the menu.
- **Free roam:** the whole of Berlin, from Spandau to Köpenick.
- **Police:** one to five stars. Cop cars chase you and the officers get out. From two stars they
  shoot, and from four stars the helicopter comes. Stay out of sight for a while and the stars go
  down. Bribe pickups (stars) take one off, and a Lack & Go respray (drive onto a glowing pink ring) clears
  them for $100.
- **Shops:** stand on the glowing green ring outside a Späti with a gun out to rob the till.
- **Pickups:** weapons (pistol, SMG, shotgun, rockets) at gun shops and around the city, health
  at hospitals, body armor at police stations.
- **Vehicles:** 28 cars and bikes plus 3 boats tied up at the piers, each with its own speed and
  handling. They take damage, smoke, catch fire and explode.
- **Radio:** seven stations in every car: synthwave, techno, G-funk, classical, rock, Schlager and
  punk, all composed for GTF.

## Building

The engine is plain C with no C library, so the same code builds natively and for
WebAssembly. It draws through a small GPU interface (`src/gpu.h`) that `platform/gl.c` provides
with OpenGL 3.3 and `web/shell.html` with WebGL2; both use the same shaders (`src/shaders.c`). You need Python 3 and [Zig](https://ziglang.org) (`pip install ziglang` works):

```sh
./build.sh                                  # with zig on the PATH
ZIG="python3 -m ziglang" ./build.sh         # with Zig from pip
```

That makes `build/GTF.exe` and `build/gtf.html`. `tools/embed.py` puts the map in `data/` and the
missions, briefings and songs in `../files` into both.

The map in `data/` comes from OpenStreetMap through `tools/gen_city.py` (it needs pyosmium, numpy
and Pillow, and takes a few minutes). It's stored deflate-compressed; `src/inflate.c` unpacks it
when the game starts.

```sh
python3 tools/gen_city.py Berlin.osm.pbf preview.png   # from https://download.bbbike.org/osm/bbbike/Berlin/
```

For the real building shapes, first download Berlin's LoD2 tiles (the zip files listed at
https://gdi.berlin.de/data/a_lod2/atom/0.atom, about 2 GB) into a folder, then:

```sh
python3 tools/gen_lod2.py lod2_folder lod2.npy            # needs pyproj; about a minute
python3 tools/gen_ortho.py lod2.npy ortho_cache ortho.npy  # aerial photos for roof colours, 30 downloads
python3 tools/gen_city.py Berlin.osm.pbf preview.png lod2.npy ortho.npy
```

Tests run natively with gcc on Linux:

```sh
python3 tools/embed.py build/assets.c
SRC="src/*.c build/assets.c ../gtf_map_data.c ../gtf_cars.c"
# Every story mission, forced through step by step (no graphics):
gcc -O1 -fsanitize=address,undefined -Isrc test/missions.c test/gpu_stub.c $SRC -o test/missions -lm && ./test/missions
# Screenshots of the real renderer through Mesa (needs libegl-dev), in test/out:
gcc -O2 -Isrc test/gl_shots.c platform/gl.c $SRC -o test/gl_shots -lEGL -lm && ./test/gl_shots
```

| File | What it does |
| --- | --- |
| `src/core.c` | Maths, strings, loading the map |
| `src/world.c` | Player, driving, traffic, crowds, police, weapons, pickups, shops |
| `src/story.c` | Missions and briefings |
| `src/audio.c` | Radio synth and sound effects |
| `src/game.c` | Game states, menus, saving |
| `src/city.c` | Building the 3D city from the map, chunk by chunk |
| `src/nav.c` | The GPS: routes, progress and directions |
| `tools/gen_city.py` | The map from OpenStreetMap: tiles, building heights, street names |
| `src/models.c` | Cars, bikes, boats, the tank, the helicopter, people, landmarks |
| `src/render3d.c` | Camera, time of day, shadows, effects, the frame |
| `src/shaders.c` | The GLSL shaders |
| `src/gfx.c`, `src/hud.c` | The HUD, radar, city map and menus (drawn as an overlay) |
| `platform/win32.c`, `platform/gl.c` | Windows and OpenGL |
| `platform/web.c`, `web/shell.html` | The browser and WebGL2 |

## Credits

Map data © OpenStreetMap contributors, available under the Open Database Licence (ODbL 1.0).
Building shapes: 3D-Gebäudemodelle im Level of Detail 2 (LoD 2), Geoportal Berlin, under the
Datenlizenz Deutschland – Zero – Version 2.0.
Roof colours: Digitale farbige TrueOrthophotos Sommer 2025 (TrueDOP20RGBI), Geoportal Berlin, under the
Datenlizenz Deutschland – Zero – Version 2.0.
The text uses the DejaVu Sans fonts (Bitstream Vera licence). All music, missions, graphics and
characters are original to GTF.
