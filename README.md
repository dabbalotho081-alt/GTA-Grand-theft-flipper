# GTF - Grand Theft Flipper

A GTA 2-style top-down crime game for the Flipper Zero, set on a real map of all of Berlin,
including BER airport.

**New: GTF for PC.** A full-colour version for Windows and the web browser, using the same Berlin
map, missions and radio, is in [`pc/`](pc/README.md). Download `pc/release/GTF.exe` or open
`pc/release/gtf.html`.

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
| OK | Steal a nearby car, or shoot (hold for the SMG) | Get out (boats: only next to land) |
| Back (tap) | Switch weapon | Change radio station (bikes: get off) |
| Back (hold) | Pause menu | Pause menu |

Tapping a direction takes a step; holding it keeps you going. The first time you start playing,
a card shows these controls until you move, and the menu has a **Controls** page any time.

**Down works as OK** on every screen outside the game itself, in case your OK button is awkward
to reach (or broken). On screens with nothing to scroll (title, briefings, mission passed or
failed, Wasted, Busted) tap Down. In menus, shops, settings and the map, tap Down to move and
**hold Down** to select. While playing, Down is still the D-pad.

## Modes

**Story mode** is a 46-mission campaign in five chapters. In Chapter 1, Kai arrives at Hauptbahnhof
broke, runs jobs for Frau Lindner's kiosk empire, takes on the rival Ostkreuz crew, and ends up
fleeing the city from BER. In Chapter 2, Kai comes back a year later to settle things with Lindner.
In Chapter 3, Kai and Dario start Spree Motors, a car export business, and steal to order.
In Chapter 4, someone burns the garage down: the Ostkreuz crew is back under Mira Brandt, and Kai
has to take them apart piece by piece. In Chapter 5, Ilse, who once planned the airport's
security, recruits Kai and Dario for one last job: the BER cargo hall.

| # | Mission | Goal |
|---|---------|------|
| 1 | Welcome to Berlin | Walk from Hauptbahnhof to Rosenthaler Platz |
| 2 | Wheels | Steal a car and drive it to Kottbusser Tor |
| 3 | Hot Delivery | Package from Alexanderplatz to the East Side Gallery in 2 minutes |
| 4 | Clean Getaway | Lose a 2-star chase, then hide at Tempelhofer Feld |
| 5 | Turf War | Get a gun at Checkpoint Charlie and take out a dealer at Hermannplatz |
| 6 | Ku'damm Run | Steal a car and reach the Ku'damm in 100 seconds |
| 7 | Heat | Reach the Olympiastadion with 4 stars and a helicopter on you |
| 8 | Last Flight | Escape to BER Terminal 1 with 5 stars and tanks |
| | **Chapter 2** | |
| 9 | Homecoming | Land at BER, steal a car and meet Dario at Treptower Park |
| 10 | Gear Up | Buy body armor at the nearest Waffen Kurt, then go to Hermannplatz |
| 11 | Fast Company | Steal an Uncommon (or better) car and race to Potsdamer Platz in 150 seconds |
| 12 | Sky Watch | Shoot down the police helicopter with the rockets you're given, then lose the cops |
| 13 | Lieutenants | Take out Lindner's three lieutenants at Alexanderplatz with an SMG |
| 14 | Paint Job | Lose 3 stars at a Lack & Go respray, then meet at the Oberbaumbruecke |
| 15 | Checkpoint Run | Timed race: Checkpoint Charlie, Gendarmenmarkt, Brandenburger Tor |
| 16 | Tank Trap | Destroy the army tank with 10 rockets, then regroup at the Teufelsberg |
| 17 | The Books | Track down Frau Lindner at the Botanischer Garten |
| 18 | Kings of Berlin | Arrive at the Fernsehturm in a Rare (or better) car |
| | **Chapter 3** | |
| 19 | New Business | Steal a Rare (or better) car and deliver it to Moabit in at least 60% condition |
| 20 | Night Falcon | Steal the Nachtfalke parked at the KaDeWe and get it to the Hauptbahnhof in 2 minutes at 80%+ |
| 21 | Water Route | Take the Havel Jet moored at Strandbad Wannsee, meet a yacht off the Pfaueninsel, lose the cops |
| 22 | Shortcut | Race the Kiezrad 125 through the Tiergarten to the Siegessaeule and the Zoo |
| 23 | The Collector | Take out the collector and his two bodyguards at Schloss Charlottenburg |
| 24 | Export Empire | Steal the Hyperion at Potsdamer Platz and get it to BER, at least half intact, with 5 stars |
| | **Chapter 4** | |
| 25 | Ashes | Check the burnt garage in Moabit and take out the two arsonists |
| 26 | Burn Notice | Blow up Mira's Ostblitz at Warschauer Strasse with 3 rockets, then lose the cops |
| 27 | Cash Run | Rob two tills (any Imbiss or Waffen Kurt), lose the cops, meet at Kottbusser Tor |
| 28 | Hold the Field | Survive 60 seconds at Tempelhofer Feld with 4 stars (armor and SMG provided) |
| 29 | Bridge Run | Grab a car and race over the Oberbaumbruecke, Jannowitzbruecke and Museumsinsel |
| 30 | Undercover | Steal the Direktor at Alexanderplatz and bring it to the Ostbahnhof at 90%+ |
| 31 | Lake Chase | Take a Havel Jet at Schloss Koepenick and race down the Dahme to the Schmoeckwitz pier |
| 32 | Air Support | Shoot down Mira's helicopter with 6 rockets, then lose the cops |
| 33 | Gardens | Take out Mira's three guards at the Gaerten der Welt with a shotgun |
| 34 | Iron Rain | Destroy the tank at Flughafen Tempelhof with 10 rockets, regroup at the Viktoriapark |
| 35 | The Vault | Steal the cash van at Potsdamer Platz and get it to the Spandauer Zitadelle in 4 minutes with 4 stars |
| 36 | Last Word | Hold the Brandenburger Tor for 45 seconds against a 5-star manhunt |
| | **Chapter 5** | |
| 37 | The Big One | Meet Ilse at Hackescher Markt |
| 38 | Getaway Car | Steal the Autobahn S on the Ku'damm and get it to Moabit in 150 s at 80%+ |
| 39 | Shopping List | Buy a gun and body armor at Waffen Kurt with Ilse's $4,000, then meet at Spittelmarkt |
| 40 | Inside Man | Take out three guards at the old Tegel airport |
| 41 | Dry Run | Timed route in a fast car: Suedkreuz, Treptower Park, BER |
| 42 | Plan B | Take the Partyfloss boat down the Dahme to Gruenau and Schmoeckwitz |
| 43 | Distraction | Rob three tills, then lose the cops |
| 44 | Blackout | Blow up the security van at the Ostbahnhof |
| 45 | Heist | Drive to BER, hold the cargo hall for 45 s at 5 stars, then get the cash to Treptower Park in 5 minutes |
| 46 | Last Train | Shoot down the police chopper, lose the cops, and retire to the Wannsee beach |

Each mission opens with a briefing. On its first page, Left and Right pick any mission you've
already reached, to replay it (your progress never goes back). During play, an arrow points to the objective (a place, a
target, a car to steal or wreck, a pier, the helicopter or tank, or the nearest shop you need) and a timer shows when one is running.
Some missions hand you cash, a weapon or body armor at the start. In survival missions the heat
never drops: stay alive until the timer runs out. If you fail, OK retries the mission. Progress is saved to the SD card, so the
menu picks up where you left off.

**Classic mode** is free roam: cause trouble anywhere in Berlin and run up your money.

## Gameplay

- Steal cars and drive anywhere in Berlin, including onto the BER runways, while AI traffic follows the streets
- You get **BUSTED** if a cop catches you on foot or in a stopped car, and **WASTED** if your health runs out
- Stand in a park to heal
- Wanted level goes down over time if you stay out of trouble

## City services

There are 94 places across Berlin, each marked on the street with a sign. Walk in (or, for the
garage, drive in) to use one.

| Place | What it does |
|-------|--------------|
| **Waffen Kurt** (gun shop) | Pistol $500, SMG $1500, shotgun $1200, rocket launcher $5000, body armor $800. Buying a gun you own adds ammo |
| **Imbiss** | Doener, currywurst, falafel wrap or mate soda to heal |
| **Lack & Go** (respray) | Drive in for a new paint job that clears your wanted level for $500 |
| **Hospital** | Full treatment for $200. In Classic mode you wake up at the nearest one after getting wasted |
| **Polizei** | In Classic mode you're bailed out at the nearest one after getting busted. Walking in with stars gets you busted |
| **Safehouse** | Saves your money, weapons and armor. Classic mode continues from where you last saved |
| **Kiez Immobilien** | Estate agent: buy and sell houses (see below) |
| **Autohaus** | Car dealer: buy cars for your garages (see below) |

Getting wasted or busted in Classic mode costs $500 and your weapons, then you carry on.

### Property and cars

**Kiez Immobilien** estate agents (10 around the city) sell 100 houses, listed from cheapest to most
expensive. Up/Down browses, Left/Right jumps 10 at a time, and a mini map shows where each house is.

| Type | Garage | Price range |
|------|--------|---------------|
| Studio | 1 car | $2,000 - $7,500 |
| Flat | 2 cars | $10,000 - $31,500 |
| Townhouse | 3 cars | $24,500 - $95,500 |
| House | 4 cars | $93,000 - $207,000 |
| Villa | 5 cars | $294,000 - $357,500 |
| Mansion | 6 cars | $343,500 - $789,000 |

Prices scale with the garage size and the location. Each district has a 1-10 rating (Mitte,
Grunewald, Charlottenburg and Prenzlauer Berg rate high; Marzahn and the outskirts rate low),
shown as the "Area" blocks. Houses for sale have an outline house sign on the street, and yours are
filled. You can sell a house back for 75% of its price, but any cars inside are sold with it.

- **Park a car:** drive into one of your houses. Stolen cars count too, as long as the garage has room.
- **Take a car out:** walk into your house and pick it from the garage list. Your own cars don't raise
  your wanted level.
- **Save:** the house menu has a Save game option (Classic mode), and you continue from there.
- **Buy a car:** the **Autohaus** (8 dealers) has a showroom with all 25 models. Up/Down browses,
  and each car shows a large preview, its top speed and acceleration, its rarity, its price and how
  many you own. Bought cars go to the nearest of your houses with a free spot, so you need a house first.

### Cars

There are 25 civilian car models on the road, and every one of them can be bought. Better cars are
rarer in traffic: each common model makes up about 8.6% of the cars you see, and the legendary
Hyperion only about 0.08% (roughly 1 in 1,250). Police cars are separate and not for sale.

| # | Car | Price | Top speed | Rarity |
|---|-----|-------|-----------|--------|
| 1 | Kiezflitzer | $1,500 | 103 km/h | Common |
| 2 | Rostlaube | $2,000 | 108 km/h | Common |
| 3 | Stadtfloh | $2,500 | 112 km/h | Common |
| 4 | Kombi 90 | $3,500 | 117 km/h | Common |
| 5 | Pendler | $4,000 | 125 km/h | Common |
| 6 | Familia | $5,000 | 135 km/h | Common |
| 7 | Lieferblitz | $6,000 | 112 km/h | Common |
| 8 | Bauhof | $7,500 | 121 km/h | Common |
| 9 | Spree Coupe | $8,000 | 144 km/h | Common |
| 10 | Allwetter | $12,000 | 130 km/h | Uncommon |
| 11 | Kombi GT | $15,000 | 148 km/h | Uncommon |
| 12 | Havel Cabrio | $18,000 | 148 km/h | Uncommon |
| 13 | Direktor | $22,000 | 148 km/h | Uncommon |
| 14 | Gelaende X | $28,000 | 148 km/h | Uncommon |
| 15 | Ostblitz | $35,000 | 166 km/h | Rare |
| 16 | Tempelhof RS | $45,000 | 175 km/h | Rare |
| 17 | Kudamm Cabrio | $60,000 | 166 km/h | Rare |
| 18 | Stretch | $80,000 | 139 km/h | Rare |
| 19 | Autobahn S | $95,000 | 184 km/h | Rare |
| 20 | Donnerkeil | $120,000 | 189 km/h | Very rare |
| 21 | Nachtfalke | $180,000 | 198 km/h | Very rare |
| 22 | Weisser Blitz | $250,000 | 202 km/h | Very rare |
| 23 | Kaiserlimo | $320,000 | 157 km/h | Very rare |
| 24 | Mauerbrecher | $450,000 | 211 km/h | Legendary |
| 25 | Hyperion | $900,000 | 225 km/h | Legendary |

Each model has its own body (microcar, compact, hatchback, sedan, estate, coupe, van, pickup, SUV,
sports car, muscle car, cabrio, limo, supercar or hypercar) and paint (dark, light or racing stripe),
so you can tell them apart in traffic. Getting into a car shows its name. Houses and garages are
saved to the SD card, and the city map has a Houses filter.

### Weapons

| Weapon | Notes |
|--------|-------|
| Pistol | Single shots. Free ammo at the weapon pickups around the city |
| SMG | Fires continuously while OK is held |
| Shotgun | Three-pellet spread, short range, double damage |
| Rocket launcher | Explodes on impact. The best answer to helicopters and tanks |
| Body armor | Absorbs damage before your health |

### City map

Hold Back for the pause menu and open **City Map** to see the whole city, with the D-pad to scroll.
OK cycles the filter between all places and each type of shop. In story mode the current
objective is circled.

### Odd jobs (Classic mode)

Open **Odd Jobs** from the pause menu (hold Back). Leaving your vehicle, running out of time or
getting wasted or busted ends the shift, and you keep what you earned. Every fifth job pays a
$500 streak bonus.

| Job | Needs | What you do |
|-----|-------|-------------|
| Taxi driver | A car | Stop next to the waving fare, then drive them to a landmark or district. Faster trips pay more |
| Doener delivery | A car or bike | Pick up an order at the nearest Imbiss and deliver it to a house before it gets cold |
| Vigilante | A gun | Hunt down criminals who run from you. From the fourth one on, they shoot back. No stars for these |
| Car export | Nothing | A buyer orders a car of a minimum rarity. Steal one (the arrow points at a match in traffic) and deliver it. You're paid an eighth of its value, scaled by its condition, and the buyer keeps the car |
| Street race | A car or bike | Four checkpoints across the city against the clock |
| Getaway driver | A car | Stop at a shop to collect a robbery crew (3 stars), lose the cops, then drop them at a hideout |
| Boat smuggling | A boat | Collect a crate at a pier and deliver it to another pier on the same lake or river (2 stars) |

### Vehicle damage

Crashes, gunfire, rammed cars and explosions damage vehicles. A badly damaged vehicle smokes. At
zero it catches fire and explodes three seconds later, which can set nearby cars alight. Stay in
a burning car and you'll be wasted, unless your body armor soaks up the blast. Lack & Go
respray garages repair the damage as well as clearing your stars. Your health bar shows a
vehicle bar underneath while you drive.

### Motorbikes and boats

Three motorbikes join the 25 cars: the Mofa 25 scooter, the Kiezrad 125 and the Strassenfeger
sport bike. Bikes can ride through parks (Tiergarten is a great shortcut), they're sold at the
Autohaus and they fit in your garages. Crash a bike hard and you'll go over the handlebars.

Boats (Spreekahn, Partyfloss and the fast Havel Jet) cruise the Spree, Havel and lakes. Steal one
from the shore, and get off by pulling up next to land. Cops can't follow you onto the water,
but the helicopter can. Boats can't be bought or parked in a garage.

### Robberies, hidden packages and weather

- **Robberies:** walk into an Imbiss or Waffen Kurt with a gun and choose **Rob the till!** for
  $150-450 (or $400-1,200 at the gun shop) and two or three stars. The till stays empty for
  five minutes.
- **Hidden packages:** 50 packages are hidden in parks and on footpaths around Berlin. Each is
  worth $1,000, and finding all 50 pays $100,000.
- **Weather:** spells of rain come and go, and in December to February (by your Flipper's clock)
  it snows instead. Wet roads lower grip, so top speed and braking drop (snow more than rain).

### Police bribes

Ten districts (Mitte, Kreuzberg, Neukoelln, Friedrichshain, Prenzlauer Berg, Wedding,
Schoeneberg, Charlottenburg, Lichtenberg and Treptow) have a star pickup on a street near the
middle. Drive or walk over one with the cops after you and you lose a star; it's back two
minutes later. Without stars you can't use one up.

### Car tuning

Drive into a **Lack & Go** with stars or damage and you get the usual respray. Drive in with a
clean car and it's a tuning shop instead: an **engine tune** (+20% top speed, $2,500) and
**armor plating** (the car takes half damage, $3,000). Upgrades stay on that car until it's
wrecked.

### Rampages (Classic mode)

Six skull markers sit around Berlin. Walk into one and it hands you a weapon and starts the
clock: waste enough people in time and you're paid. Each can be won once per session; if you
fail, the skull comes back after ten seconds.

| Where | Weapon | Goal | Reward |
|-------|--------|------|--------|
| Warschauer Strasse | Pistol | 6 in 45 s | $1,500 |
| Kottbusser Tor | SMG | 10 in 60 s | $2,500 |
| Hermannplatz | Shotgun | 8 in 60 s | $2,500 |
| Mauerpark | SMG | 12 in 75 s | $3,000 |
| Gesundbrunnen | Shotgun | 10 in 75 s | $3,000 |
| Kurfuerstendamm | Rockets | 15 in 90 s | $5,000 |

### U-Bahn (Classic mode)

Ten stations have a **U** sign by the entrance: Hauptbahnhof, Alexanderplatz, Friedrichstrasse,
Potsdamer Platz, Zoologischer Garten, Kottbusser Tor, Hermannplatz, Warschauer Strasse,
Olympiastadion and Spandauer Zitadelle. Walk into one, pick a station and ride there for $20. The City Map shows every station (and
rampage) on "All places" or on their own filters.
The U-Bahn won't take you with cops on your tail, on an odd job or during a rampage.

### Awards

Twenty awards for milestones, from your first stolen car to $1,000,000 in your pocket: car
theft, demolition, five stars, helicopters and tanks, odd jobs, robberies, distance driven and
walked, story chapters, packages, houses and money. They pop up as you earn them, and
**Awards** in the menu lists them all with your progress. They're worked out from your stats
and saves, so earlier play already counts.

### Cheats

Type these on the pause menu (hold Back while playing) with the arrows; U D L R are Up, Down,
Left and Right. A box confirms each one.

| Code | Effect |
|------|--------|
| U U D D L R L R | All weapons (99 ammo each) and body armor |
| R R R R U U U U | +$50,000 |
| L L L L D D D D | Health and armor full |
| D D D D D D U U | Clear your stars |
| U U U U U U D D | Five stars |
| L R L R U U D D | A Hyperion, parked next to you |
| R L R L R L U D | Change the weather |

### Stats and settings

The pause menu has a **Stats** page (play time, distance driven and walked, cars stolen, cars
blown up, fares, deliveries, criminals caught, packages and more) and a **Settings** page to
turn vibration, the loading music, the car radio, weather and the intro slideshow on or off.
Stats also shows a **completion** percentage: story missions count for half, hidden packages
for 30% and collecting the cars on sale for 20%. While driving, a speedometer shows under your
money. The Flipper vibrates on crashes, hits
and explosions.

### Pedestrians

Pedestrians react to what they see and hear. They run away, with a "!" over their heads, when they:

- see you carrying a gun nearby
- see you hurt someone (they need line of sight, so a building blocks their view)
- hear a gunshot or an explosion
- get shot and survive (wounded people run more slowly)
- see a car racing toward them

### Wanted levels

| Stars | Response |
|-------|----------|
| 1-2 | Cops on foot |
| 3 | Cops in cars |
| 4 | Cops shoot, and a **helicopter** circles you with a searchlight and fires over buildings |
| 5 | A **tank** joins: it crushes traffic and fires exploding shells when it has a clear shot |

The helicopter can be shot down with 6 hits and the tank with 12.

The game opens with a 45-second loading screen: a slideshow of real photos of Berlin, cut on the
beat of an original theme played on the Flipper's speaker ([preview](docs/loading_theme.wav)).
It opens and closes on the **GTF BERLIN** logo, and in between the camera slowly pans across the
Fernsehturm, Alexanderplatz, the Brandenburger Tor, the Oberbaumbruecke, the Berliner Dom, the
Museumsinsel, the U-Bahn, the Siegessaeule and the Gendarmenmarkt, each with a caption naming the
place and its district. Each cut flashes white like a camera shutter.

The theme, "Spree Nights", is a synthwave track in A minor at 128 BPM over Am - F - C - G: a
galloping bass intro, arpeggios, a pumping lead hook with a drum hit on every beat, a breakdown
and a riser, then the hook an octave higher. It is composed in `tools/gen_music.py`, which writes
the notes (`files/music.gtfsong`), the song list (`gtf_songs.h`) and the preview. It is also on the car radio.

**Hold Down for 3 seconds to skip** (a bar fills up while you hold it; tapping any other
button pops up a reminder). Back quits the app. To skip it every time, switch **Settings >
Intro slideshow** off and the game starts on the title screen. Tips
are now on the title screen. The music can be turned off in Settings, and doesn't play in silent
(stealth) mode; the slideshow still runs.

The photos are 1-bit dithered with `tools/gen_loading.py`, which writes `files/loading.gtfpix`
(about 18 KB, streamed from the SD card two photos at a time) and `gtf_slides.h` (captions, camera
moves and the logo). See the photo credits below.

![The loading screen](docs/loading.png)

## Car radio

Every car and boat has a radio, GTA-style, with seven stations. Each one comes tuned to a random station; **tap Back**
while driving to flip through the stations and then off. The station name and the song playing
show up as you get in or change station, and the car remembers its station. Bikes have no radio.

The stations play "live": they keep going while you're on foot, so getting back in picks up
wherever the broadcast has got to. The radio pauses for menus and shops, can be switched off
under **Settings > Car radio**, and stays quiet in silent (stealth) mode.

| Station | Style | Songs |
|---------|-------|-------|
| Spree FM | Synthwave | Neon Kanal - "Spree Nights" (the loading theme), Die Lichter - "Ringbahn" |
| Kiez 130 | Berlin techno | Betonwerk - "Lagerhalle", Rauschen - "Nachtbus N8" |
| West Coast 92 | G-funk | DJ Kurfuerst - "Low Rider Allee", Kiez Kartell - "Sonnenallee Sunset" |
| Klassik 1800 | Classical | Beethoven - "Ode an die Freude" and "Fuer Elise", Grieg - "In the Hall of the Mountain King" (getting faster and faster) |
| Ostrock 89 | Rock | Die Plattenbauer - "Trabant Turbo", Grenzgang - "Mauerspecht" |
| Schlager 1-2-3 | Schlager | Die Froehlichen Fuenf - "Spreewaldgurke" (a polka), Heidi und die Herzbuben - "Sommer am Wannsee" |
| Kiez Punk | Punk | Die Abrissbirnen - "Spaeti bis Sechs", Kabelbrand - "U8 nach Nirgendwo" |

All the artists are made up and all the songs are original, except the Klassik station's
public-domain pieces. Each station runs 1.5 to 2 minutes before it loops. The Flipper's speaker
plays one note at a time, so the drums are quick pitch-dive "kicks" and clicks, and chords become
arpeggios. Everything is written in `tools/gen_music.py`
([15-second sample of each station](docs/radio_preview.wav)).

![The car radio](docs/radio.png)

## Graphics

The Flipper's screen is 128 x 64 pixels in black and white, so the game gets its detail from:

- **3D buildings** in the GTA 2 style. Roofs lean away from the screen center as you move, with walls
  underneath. Blocks have three heights, and roofs have hatching, parapets, vents, and skylights.
- **Sprites** with outlines and drop shadows: four car types, police cars with flashing light bars,
  airliners, and walking animations for the player, pedestrians, and cops
- **Effects**: rippling water, trees and bushes, zebra crossings, muzzle flashes, sparks, tire smoke
  when braking hard, and screen shake on crashes and hits
- **HUD** with a heart and health bar, wanted stars, money, ammo, and the area name
- **Title screen** with a Berlin skyline, including the Brandenburger Tor and the Fernsehturm, and rotating tips

Sprites are written as ASCII art in `tools/gen_sprites.py`, which generates `gtf_sprites.h`.
The same script holds the list of car models and generates `gtf_cars.c`.

![Screenshots](docs/screenshots.png)

![Story mode, helicopter and tank](docs/story.png)

![Shops, weapons and the city map](docs/shops.png)

![Houses, garages and the car dealer](docs/property.png)

![All 25 car models](docs/cars.png)

![Chapter 2 missions](docs/chapter2.png)

![Odd jobs, damage, bikes, boats and weather](docs/extras.png)

![More jobs and Chapter 3](docs/chapter3.png)

![Chapter 4: Old Debts](docs/chapter4.png)

![Chapter 5: The Big One](docs/chapter5.png)

## Memory

A Flipper app has to fit its code and built-in data in RAM alongside the firmware, so GTF keeps
anything it doesn't need every frame on the SD card and loads it only while it's in use:

| On the SD card (`files/`) | In RAM only while... |
|---------------------------|----------------------|
| `berlin.gtfmap`, the street map | always, but only the 3x3 chunks around you (4.6 KB) |
| `music.gtfsong`, all the songs | a song is playing, just that song (up to 1.3 KB) |
| `briefings.txt`, mission briefings | a briefing is on screen (256 bytes) |
| `missions.bin`, the story missions | always, but only the mission being played (about 200 bytes) |
| `overview.gtfbmp`, the city overview | the City Map or the estate agent is open (4.4 KB) |
| `loading.gtfpix`, the photos | the loading screen runs, one photo at a time (2 KB) |

Free RAM is shown in the top-right corner of the title screen and at the top of the **Stats**
page (with the lowest it has been since the Flipper started), which helps if the app won't open
or stops responding on your Flipper.

Moving between map chunks slides the 3x3 window across and only reads the new row or column of
chunks from the SD card. The game ticks at a steady 20 per second whatever buttons you press.

Vehicle sprites are stored facing up only, and turned and shaded as they're drawn. Together this
keeps the app's code and data to about 75 KB.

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
├── gtf_story.c/.h         # Story missions, briefings, save file
├── gtf_shops.c/.h         # Shops, respray, hospitals, police, safehouse saves
├── gtf_property.c/.h      # Houses, garages, estate agents, car deliveries
├── gtf_cars.c/.h          # Generated table of the 31 vehicle models
├── gtf_jobs.c/.h          # Taxi, delivery and vigilante jobs
├── gtf_extras.c/.h        # Packages, weather, vibration, stats and settings
├── gtf_loading.c/.h       # Loading screen: photo slideshow, logo, hold-to-skip
├── gtf_music.c/.h         # Plays the loading theme and the car radio on the speaker
├── gtf_songs.h            # Generated song and station list (notes are in files/)
├── gtf_slides.h           # Generated slide list and logo
├── gtf_draw.c             # Rendering (map, sprites, HUD)
├── gtf_map.c/.h           # Streams map chunks from the SD card
├── gtf_map_data.c/.h      # Generated landmarks, districts, pickups, planes
├── gtf_sprites.h          # Generated sprite bitmaps (vehicles facing up; rotated when drawn)
├── files/berlin.gtfmap    # Generated map, installed with the app
├── files/loading.gtfpix   # Generated loading-screen photos
├── files/music.gtfsong    # Generated notes for the theme and the radio
├── files/overview.gtfbmp  # Generated city overview for the map screens
├── files/briefings.txt    # Mission briefings (plain text, editable)
├── files/missions.bin     # Generated story missions
├── tools/gen_berlin_map.py
├── tools/gen_sprites.py
├── tools/gen_loading.py
├── tools/gen_music.py
├── tools/gen_missions.py  # The story missions, as data
└── images/gtf_10px.png    # App icon
```

## Photo credits

The loading screen shows these photos, cropped, resized and dithered to 1 bit by
`tools/gen_loading.py`. Thanks to the photographers for sharing them under open licenses.

| Slide | Photo | By | License |
|-------|-------|----|---------|
| Opening title card | [Der Himmel über Berlin](https://www.flickr.com/photos/21617436@N00/52254567364) | abbilder | [CC BY 2.0](https://creativecommons.org/licenses/by/2.0/) |
| Fernsehturm | [Berlin TV Tower](https://www.flickr.com/photos/16801915@N06/52517743803) | Reading Tom | [CC BY 2.0](https://creativecommons.org/licenses/by/2.0/) |
| Alexanderplatz | [World Time Clock, AlexanderPlatz, Berlin, Germany](https://wordpress.org/photos/photo/29661f3cc6/) | Michael Burridge | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) |
| Brandenburger Tor | [Brandenburger Tor / The Brandenburg Gate - Berlin at sunset.](https://www.flickr.com/photos/58415659@N00/51955624645) | kitmasterbloke | [CC BY 2.0](https://creativecommons.org/licenses/by/2.0/) |
| Oberbaumbruecke | [Oberbaum Bridge](https://www.flickr.com/photos/22083482@N03/51966448887) | George M. Groutas | [CC BY 2.0](https://creativecommons.org/licenses/by/2.0/) |
| Berliner Dom | [Berlin Cathedral (Berliner Dom)](https://www.flickr.com/photos/14265068@N00/37075380572) | Dave Hamster | [CC BY 2.0](https://creativecommons.org/licenses/by/2.0/) |
| Museumsinsel | [Bode-Museum](https://www.flickr.com/photos/21617436@N00/51574277985) | abbilder | [CC BY 2.0](https://creativecommons.org/licenses/by/2.0/) |
| U-Bahn | [U Bahn](https://www.flickr.com/photos/10345599@N03/52472805267) | Francisco Anzola | [CC BY 2.0](https://creativecommons.org/licenses/by/2.0/) |
| Siegessaeule | [Free Berlin Victory Column trees](https://www.rawpixel.com/image/5927792/photo-image-public-domain-trees-statue) | rawpixel | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) |
| Gendarmenmarkt | [Catedral Francesa en la plaza Gendarmenmarkt, Berlín](https://www.flickr.com/photos/26984243@N07/52495791896) | Carlos Reusser | [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) |
| Closing title card | [Skyline Berlin](https://www.flickr.com/photos/21617436@N00/53771784998) | abbilder | [CC BY 2.0](https://creativecommons.org/licenses/by/2.0/) |

## License of map data

Map data © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright),
available under the Open Database License (ODbL) 1.0. The game shows this credit on its menu
screen. Landmark and district positions are approximate.
