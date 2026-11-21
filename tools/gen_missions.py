#!/usr/bin/env python3
"""The story missions: writes files/missions.bin (read from the SD card one mission at a time)
and gtf_missions.h (the count and the record size).

Each mission: M(title, start=place, reward=$, cash=$ to start with, weapon=..., ammo=n, armor=n,
steps=[...]). Each step: S(type, place, text=..., and any of:
  time=seconds  wanted=stars to set  car=True (must be in a vehicle)  value=number (min rarity
  for StealCar/Goto, targets for Kill, tills for Rob)  model=car for StealModel/DestroyCar
  hint=shop the arrow points to  vehicle=Car/Bike/Boat  health=min % for a delivered car).

The briefing text for each mission is in files/briefings.txt.
Step types, weapons, shops and car models are read from the C headers, so they always match.
"""

import os
import re
import struct

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def read(name):
    with open(os.path.join(ROOT, name)) as f:
        return f.read()


def enum(text, first, last, prefix):
    body = text[text.index(first):text.index(last)]
    return {n: i for i, n in enumerate(re.findall(prefix + r"(\w+)", body))}


STEP_TYPES = enum(read("gtf_story.h"), "typedef enum {", "} StepType;", r"\n\s+Step")
WEAPONS = enum(read("gtf.h"), "WeaponNone,", "WEAPON_COUNT", r"Weapon")
SHOPS = enum(read("gtf.h"), "ShopGun,", "} ShopType;", r"Shop")
KINDS = {"Car": 0, "Bike": 1, "Boat": 2}
MODELS = {n: int(v) for n, v in re.findall(r"#define GTF_MODEL_(\w+) (\d+)", read("gtf_cars.h"))}
MAX_STEPS = 4


def S(type, place=None, text="", time=0, wanted=0, car=False, value=0, model=None, hint=None, vehicle=None, health=0):
    assert type in STEP_TYPES, type
    return dict(type=STEP_TYPES[type], place=place, text=text, time=time, wanted=wanted, car=car,
                value=MODELS[model] if model else value, hint=SHOPS[hint] + 1 if hint else 0,
                vehicle=KINDS[vehicle] + 1 if vehicle else 0, health=health)


def M(title, start, reward, steps, cash=0, weapon="None", ammo=0, armor=0):
    assert 1 <= len(steps) <= MAX_STEPS, title
    return dict(title=title, start=start, reward=reward, cash=cash, weapon=WEAPONS[weapon], ammo=ammo,
                armor=armor, steps=steps)


MISSIONS = [
    # --- Chapter 1: Kai arrives in Berlin -------------------------------------
    M("Welcome to Berlin", start="Hauptbahnhof", reward=50, steps=[
        S("Goto", "Rosenthaler Platz", text="Go to Rosenthaler Platz"),
    ]),
    M("Wheels", start="Rosenthaler Platz", reward=80, steps=[
        S("StealCar", text="Steal a car"),
        S("Goto", "Kottbusser Tor", text="Drive to Kottbusser Tor", car=True),
    ]),
    M("Hot Delivery", start="Kottbusser Tor", reward=120, steps=[
        S("Goto", "Alexanderplatz", text="Get the package"),
        S("Goto", "East Side Gallery", text="Deliver it!", time=120),
    ]),
    M("Clean Getaway", start="East Side Gallery", reward=150, steps=[
        S("LoseCops", text="Lose the cops", wanted=2),
        S("Goto", "Tempelhofer Feld", text="Hide at Tempelhofer Feld"),
    ]),
    M("Turf War", start="Tempelhofer Feld", reward=200, steps=[
        S("GetWeapon", "Checkpoint Charlie", text="Get a gun"),
        S("Kill", "Hermannplatz", text="Take out the dealer", value=1),
    ]),
    M("Ku'damm Run", start="Hermannplatz", reward=250, steps=[
        S("StealCar", text="Steal a car"),
        S("Goto", "Kurfuerstendamm", text="Race to the Ku'damm!", time=100, car=True),
    ]),
    M("Heat", start="Kurfuerstendamm", reward=350, steps=[
        S("Goto", "Olympiastadion", text="Reach the Olympiastadion", wanted=4),
    ]),
    M("Last Flight", start="Treptower Park", reward=1000, steps=[
        S("Goto", "BER Terminal 1", text="Escape to BER Terminal 1", wanted=5),
    ]),
    # --- Chapter 2: settling things with Frau Lindner -------------------------
    M("Homecoming", start="BER Terminal 1", reward=300, steps=[
        S("StealCar", text="Find some wheels"),
        S("Goto", "Treptower Park", text="Go to Treptower Park", car=True),
    ]),
    M("Gear Up", start="Treptower Park", reward=300, cash=1000, weapon="Pistol", ammo=30, steps=[
        S("GetArmor", text="Buy armor at Waffen Kurt", hint="Gun"),
        S("Goto", "Hermannplatz", text="Go to Hermannplatz"),
    ]),
    M("Fast Company", start="Hermannplatz", reward=450, steps=[
        S("StealCar", text="Steal an Uncommon car+", value=1),
        S("Goto", "Potsdamer Platz", text="Race to Potsdamer Platz", time=150, car=True, value=1),
    ]),
    M("Sky Watch", start="Potsdamer Platz", reward=600, weapon="Rocket", ammo=8, steps=[
        S("DownHeli", text="Shoot down the chopper", wanted=4),
        S("LoseCops", text="Lose the cops", hint="Spray"),
    ]),
    M("Lieutenants", start="Hackescher Markt", reward=700, weapon="SMG", ammo=90, steps=[
        S("Kill", "Alexanderplatz", text="Take out 3 lieutenants", value=3),
    ]),
    M("Paint Job", start="Alexanderplatz", reward=600, cash=1500, steps=[
        S("StealCar", text="Grab a car"),
        S("LoseCops", text="Respray at Lack & Go", wanted=3, hint="Spray"),
        S("Goto", "Oberbaumbruecke", text="Go to Oberbaumbruecke"),
    ]),
    M("Checkpoint Run", start="Oberbaumbruecke", reward=800, steps=[
        S("StealCar", text="Pick your ride"),
        S("Goto", "Checkpoint Charlie", text="Checkpoint 1/3", time=75, car=True),
        S("Goto", "Gendarmenmarkt", text="Checkpoint 2/3", time=40, car=True),
        S("Goto", "Brandenburger Tor", text="Checkpoint 3/3", time=45, car=True),
    ]),
    M("Tank Trap", start="Olympiastadion", reward=1200, weapon="Rocket", ammo=10, steps=[
        S("DestroyTank", text="Destroy the tank", wanted=5),
        S("Goto", "Teufelsberg", text="Go to the Teufelsberg"),
    ]),
    M("The Books", start="Teufelsberg", reward=1500, weapon="Pistol", ammo=40, steps=[
        S("Goto", "Botanischer Garten", text="Go to Botanischer Garten"),
        S("Kill", "Botanischer Garten", text="Stop Frau Lindner", value=1),
    ]),
    M("Kings of Berlin", start="Botanischer Garten", reward=3000, steps=[
        S("StealCar", text="Steal a Rare car+", value=2),
        S("Goto", "Fernsehturm", text="Drive to the Fernsehturm", wanted=3, car=True, value=2),
    ]),
    # --- Chapter 3: Spree Motors ----------------------------------------------
    M("New Business", start="Fernsehturm", reward=800, steps=[
        S("StealCar", text="Steal a Rare car+", value=2),
        S("Goto", "Moabit", text="Deliver it to Moabit", car=True, value=2, health=60),
    ]),
    M("Night Falcon", start="Moabit", reward=1200, steps=[
        S("StealModel", "KaDeWe", text="Steal the Nachtfalke", model="NACHTFALKE"),
        S("Goto", "Hauptbahnhof", text="Deliver it, 80%+ shape", time=120, wanted=2, car=True, value=3, health=80),
    ]),
    M("Water Route", start="Strandbad Wannsee", reward=1200, steps=[
        S("StealModel", "Strandbad Wannsee", text="Take the Havel Jet", model="HAVEL_JET"),
        S("Goto", "Pfaueninsel", text="Meet off the Pfaueninsel", wanted=4, vehicle="Boat"),
        S("LoseCops", text="Lose the cops", wanted=2),
    ]),
    M("Shortcut", start="Brandenburger Tor", reward=900, steps=[
        S("StealModel", "Brandenburger Tor", text="Grab the Kiezrad 125", model="KIEZRAD_125"),
        S("Goto", "Siegessaeule", text="Race to the Siegessaeule", time=35, vehicle="Bike"),
        S("Goto", "Zoologischer Garten", text="On to the Zoo!", time=30, vehicle="Bike"),
    ]),
    M("The Collector", start="Zoologischer Garten", reward=1500, weapon="SMG", ammo=90, steps=[
        S("Kill", "Schloss Charlottenburg", text="Take out all three", value=3),
    ]),
    M("Export Empire", start="Schloss Charlottenburg", reward=5000, steps=[
        S("StealModel", "Potsdamer Platz", text="Steal the Hyperion", model="HYPERION"),
        S("Goto", "BER Terminal 1", text="Deliver it to BER", wanted=5, car=True, value=4, health=50),
    ]),
    # --- Chapter 4: Old Debts -------------------------------------------------
    M("Ashes", start="Fernsehturm", reward=900, weapon="Pistol", ammo=40, steps=[
        S("Goto", "Moabit", text="Check the garage"),
        S("Kill", "Moabit", text="Take out the arsonists", value=2),
    ]),
    M("Burn Notice", start="Moabit", reward=1000, weapon="Rocket", ammo=3, steps=[
        S("DestroyCar", "Warschauer Strasse", text="Blow up the Ostblitz", model="OSTBLITZ"),
        S("LoseCops", text="Lose the cops", wanted=2, hint="Spray"),
    ]),
    M("Cash Run", start="Warschauer Strasse", reward=1100, weapon="Pistol", ammo=30, steps=[
        S("Rob", text="Rob two tills", value=2, hint="Food"),
        S("LoseCops", text="Lose the cops", hint="Spray"),
        S("Goto", "Kottbusser Tor", text="Meet at Kottbusser Tor"),
    ]),
    M("Hold the Field", start="Kottbusser Tor", reward=1300, weapon="SMG", ammo=99, armor=100, steps=[
        S("Goto", "Tempelhofer Feld", text="Go to Tempelhofer Feld"),
        S("Survive", text="Hold out!", time=60, wanted=4),
    ]),
    M("Bridge Run", start="East Side Gallery", reward=1000, steps=[
        S("StealCar", text="Grab a fast car"),
        S("Goto", "Oberbaumbruecke", text="Bridge 1/3", time=40, car=True),
        S("Goto", "Jannowitzbruecke", text="Bridge 2/3", time=45, car=True),
        S("Goto", "Museumsinsel", text="Bridge 3/3", time=40, car=True),
    ]),
    M("Undercover", start="Museumsinsel", reward=1100, steps=[
        S("StealModel", "Alexanderplatz", text="Steal the Direktor", model="DIREKTOR"),
        S("Goto", "Ostbahnhof", text="Drive it to Ostbahnhof", car=True, health=90),
    ]),
    M("Lake Chase", start="Schloss Koepenick", reward=1300, steps=[
        S("StealModel", "Schloss Koepenick", text="Take the Havel Jet", model="HAVEL_JET"),
        S("Goto", "Schmoeckwitz", text="Race to Schmoeckwitz", time=150, wanted=3, vehicle="Boat"),
        S("LoseCops", text="Lose the cops", wanted=2),
    ]),
    M("Air Support", start="Olympiastadion", reward=1400, weapon="Rocket", ammo=6, armor=50, steps=[
        S("DownHeli", text="Shoot down the chopper", wanted=4),
        S("LoseCops", text="Lose the cops", wanted=2),
    ]),
    M("Gardens", start="Marzahn", reward=1800, weapon="Shotgun", ammo=40, armor=50, steps=[
        S("Kill", "Gaerten der Welt", text="Take out Mira's guards", value=3),
    ]),
    M("Iron Rain", start="Flughafen Tempelhof", reward=1800, weapon="Rocket", ammo=10, armor=100, steps=[
        S("DestroyTank", text="Destroy the tank", wanted=5),
        S("Goto", "Viktoriapark", text="Regroup at Viktoriapark"),
    ]),
    M("The Vault", start="Viktoriapark", reward=2500, armor=100, steps=[
        S("StealModel", "Potsdamer Platz", text="Steal the cash van", model="LIEFERBLITZ"),
        S("Goto", "Spandauer Zitadelle", text="Get it to the Zitadelle", time=240, wanted=4, car=True, health=40),
    ]),
    M("Last Word", start="Spandauer Zitadelle", reward=6000, weapon="SMG", ammo=99, armor=100, steps=[
        S("Goto", "Brandenburger Tor", text="Go to Brandenburger Tor"),
        S("Survive", text="Hold the gate!", time=45, wanted=5),
    ]),
    # --- Chapter 5: The Big One ----------------------------------------------------------------
    M("The Big One", start="Moabit", reward=1500, steps=[
        S("Goto", "Hackescher Markt", text="Go to Hackescher Markt"),
    ]),
    M("Getaway Car", start="Hackescher Markt", reward=2000, steps=[
        S("StealModel", "Kurfuerstendamm", text="Steal the Autobahn S", model="AUTOBAHN_S"),
        S("Goto", "Moabit", text="Bring it to Moabit", time=150, car=True, health=80),
    ]),
    M("Shopping List", start="Moabit", reward=1500, cash=4000, steps=[
        S("GetWeapon", text="Buy a gun", hint="Gun"),
        S("GetArmor", text="Buy body armor", hint="Gun"),
        S("Goto", "Spittelmarkt", text="Meet at Spittelmarkt"),
    ]),
    M("Inside Man", start="Spittelmarkt", reward=2500, weapon="SMG", ammo=80, armor=50, steps=[
        S("Goto", "Ex-Flughafen Tegel", text="Go to old Tegel airport"),
        S("Kill", "Ex-Flughafen Tegel", text="Take out the guards", value=3),
    ]),
    M("Dry Run", start="Potsdamer Platz", reward=2500, steps=[
        S("StealCar", text="Grab a fast car", value=1),
        S("Goto", "Suedkreuz", text="Run 1/3: Suedkreuz", time=70, car=True),
        S("Goto", "Treptower Park", text="Run 2/3: Treptower Park", time=80, car=True),
        S("Goto", "BER Airport", text="Run 3/3: BER", time=150, car=True),
    ]),
    M("Plan B", start="Schloss Koepenick", reward=2500, steps=[
        S("StealModel", "Schloss Koepenick", text="Take the Partyfloss", model="PARTYFLOSS"),
        S("Goto", "Gruenau", text="Test the route: Gruenau", time=120, vehicle="Boat"),
        S("Goto", "Schmoeckwitz", text="On to Schmoeckwitz", time=120, vehicle="Boat"),
    ]),
    M("Distraction", start="Kottbusser Tor", reward=3000, weapon="Pistol", ammo=40, steps=[
        S("Rob", text="Rob three tills", value=3, hint="Food"),
        S("LoseCops", text="Now lose the cops", hint="Spray"),
    ]),
    M("Blackout", start="Ostbahnhof", reward=3000, weapon="Rocket", ammo=4, steps=[
        S("DestroyCar", "Ostbahnhof", text="Wreck the security van", model="LIEFERBLITZ"),
        S("LoseCops", text="Lose the cops", wanted=2),
    ]),
    M("Heist", start="Treptower Park", reward=8000, weapon="SMG", ammo=99, armor=100, steps=[
        S("StealCar", text="Get a getaway car", value=1),
        S("Goto", "BER Terminal 1", text="Drive to the cargo hall", car=True),
        S("Survive", text="Hold out! Dario drills", time=45, wanted=5),
        S("Goto", "Treptower Park", text="Get the cash to Treptow", time=300, wanted=4, car=True, health=30),
    ]),
    M("Last Train", start="Treptower Park", reward=10000, weapon="Rocket", ammo=8, armor=100, steps=[
        S("DownHeli", text="Shoot down the chopper", wanted=4),
        S("LoseCops", text="Lose the cops", wanted=2),
        S("Goto", "Strandbad Wannsee", text="Retire to Wannsee"),
    ]),
]


def check(missions):
    """Text has to fit the Flipper's screen and every place has to exist on the map."""
    data = read("gtf_map_data.c")
    places = set(re.findall(r'"([^"]+)"', data))
    for i, m in enumerate(missions, 1):
        assert len(f"{i}. {m['title']}") <= 20, m["title"]
        assert m["start"] in places, m["start"]
        for s in m["steps"]:
            assert len(s["text"]) <= 24, s["text"]
            assert s["place"] is None or s["place"] in places, s["place"]


def cstr(s):
    return (s or "").encode("latin-1") + b"\0"


def record(m):
    out = cstr(m["title"]) + cstr(m["start"])
    out += struct.pack("<BHHBBB", len(m["steps"]), m["reward"], m["cash"], m["weapon"], m["ammo"], m["armor"])
    for s in m["steps"]:
        out += struct.pack("<B", s["type"]) + cstr(s["place"]) + cstr(s["text"])
        out += struct.pack("<HBBBBBB", s["time"], s["wanted"], 1 if s["car"] else 0, s["value"], s["hint"],
                           s["vehicle"], s["health"])
    return out


def main():
    check(MISSIONS)
    records = [record(m) for m in MISSIONS]
    # "GTFQ", count, then each record's offset, then the records.
    head = b"GTFQ" + struct.pack("<B", len(records))
    offset = len(head) + 2 * (len(records) + 1)
    table = b""
    for r in records:
        table += struct.pack("<H", offset)
        offset += len(r)
    table += struct.pack("<H", offset)
    with open(os.path.join(ROOT, "files", "missions.bin"), "wb") as f:
        f.write(head + table + b"".join(records))
    biggest = max(len(r) for r in records)
    with open(os.path.join(ROOT, "gtf_missions.h"), "w") as f:
        f.write("// Generated by tools/gen_missions.py. Do not edit.\n#pragma once\n\n")
        f.write(f"#define GTF_MISSION_COUNT {len(records)}\n")
        f.write(f"#define MISSION_RECORD_MAX {biggest} // bytes: the largest mission in files/missions.bin\n")
    print(f"{len(records)} missions, {sum(len(m['steps']) for m in MISSIONS)} steps, "
          f"{offset} bytes; the largest mission is {biggest} bytes")


if __name__ == "__main__":
    main()
