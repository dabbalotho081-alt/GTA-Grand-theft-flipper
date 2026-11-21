#!/usr/bin/env python3
"""Composes all of GTF's music and writes files/music.gtfsong (the notes) and gtf_songs.h.

  - the loading-screen theme, "Spree Nights"
  - the car radio: five stations that play "live" while you drive

Everything is original except the Klassik station, which plays public-domain works by
Beethoven and Grieg. The Flipper's speaker plays one note at a time, so drums are short
pitch-dive blips ("kicks") and clicks, and chords are played as arpeggios.

Notes are written as text: "E5:2~" is E5 for 2 units with vibrato. Suffixes:
  :n   length in units (default 1)        ~  vibrato
  _    legato (no gap before the next)     !  kick: a pitch-dive drum hit
  .    short blip (hi-hat, muted strings)   <X slide in from note X
  -    a rest

Usage: tools/gen_music.py [docs dir for WAV previews]
"""

import os
import re
import sys
import wave

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

GAP_MS = 30
SHORT_MS = 28
SLIDE_MS = 120
KICK_MS = 45
VIB_PERIOD_MS = 160

FX_VIB = 1
FX_LEG = 2
FX_KICK = 4
FX_SHORT = 8

NAMES = {"C": 0, "C#": 1, "Db": 1, "D": 2, "D#": 3, "Eb": 3, "E": 4, "F": 5, "F#": 6, "Gb": 6, "G": 7,
         "G#": 8, "Ab": 8, "A": 9, "A#": 10, "Bb": 10, "B": 11, "E#": 5, "B#": 12}


def midi(name):
    m = re.fullmatch(r"([A-G][#b]?)(-?\d)", name)
    assert m, name
    return 12 * (int(m.group(2)) + 1) + NAMES[m.group(1)]


def hz(note):
    return 440 * 2 ** ((note - 69) / 12)


class Song:
    def __init__(self, title, artist, unit_ms):
        self.title, self.artist, self.unit_ms = title, artist, unit_ms
        self.notes = []  # (midi or 0, units, fx, slide offset)

    def note(self, name, units=1, fx=0, slide=None):
        n = midi(name)
        off = midi(slide) - n if slide else 0
        assert -7 <= off <= 7, (name, slide)
        self.notes.append((n, units, fx, off))

    def rest(self, units):
        if units:
            self.notes.append((0, units, 0, 0))

    def seq(self, text, transpose=0):
        for tok in text.split():
            m = re.fullmatch(r"([A-G][#b]?\d|-)(?::(\d+))?([~_!.]*)(?:<([A-G][#b]?\d))?", tok)
            assert m, tok
            name, units, flags, slide = m.groups()
            units = int(units or 1)
            if name == "-":
                self.rest(units)
                continue
            fx = (FX_VIB if "~" in flags else 0) | (FX_LEG if "_" in flags else 0) | \
                 (FX_KICK if "!" in flags else 0) | (FX_SHORT if "." in flags else 0)
            n = midi(name) + transpose
            off = midi(slide) + transpose - n if slide else 0
            assert -7 <= off <= 7, tok
            self.notes.append((n, units, fx, off))

    def units(self):
        return sum(n[1] for n in self.notes)

    def ms(self):
        return self.units() * self.unit_ms


def up(name, octaves=1):
    m = re.fullmatch(r"([A-G][#b]?)(-?\d)", name)
    return m.group(1) + str(int(m.group(2)) + octaves)


def shift(name, semis):
    """Transposes a note name by semitones (sharps for the result)."""
    n = midi(name) + semis
    return ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"][n % 12] + str(n // 12 - 1)


def pumped_bar(song, bass, melody, octave=0):
    """One 4/4 bar on a sixteenth grid: a kick on the bass note on every beat, the lead in between.
    melody is a list of (note, eighths) adding up to 8."""
    grid = []
    for name, eighths in melody:
        for u in range(eighths * 2):
            grid.append((up(name, octave) if octave and name != "-" else name, u == 0))
    assert len(grid) == 16, melody
    u = 0
    while u < 16:
        if u % 4 == 0:
            song.note(bass, 1, FX_KICK)
            u += 1
            continue
        name = grid[u][0]
        length = 1
        while u + length < 16 and (u + length) % 4 and grid[u + length][0] == name and not grid[u + length][1]:
            length += 1
        if name == "-":
            song.rest(length)
        else:
            held = u + length < 16 and (u + length) % 4 == 0 and grid[u + length][0] == name
            song.note(name, length, (FX_VIB if length >= 3 else 0) | (FX_LEG if held else 0))
        u += length


# --- The loading theme -----------------------------------------------------------------

def spree_nights():
    """128 BPM synthwave in A minor, 24 bars over Am - F - C - G: exactly the loading screen."""
    s = Song("Spree Nights", "Neon Kanal", 117)
    roots = {"Am": "A3", "F": "F3", "C": "C4", "G": "G3"}
    triads = {"Am": ["A4", "C5", "E5"], "F": ["F4", "A4", "C5"], "C": ["C5", "E5", "G5"], "G": ["G4", "B4", "D5"]}
    hook = [
        ("Am", [("E5", 2), ("A5", 1), ("G5", 1), ("E5", 2), ("C5", 1), ("D5", 1)]),
        ("Am", [("E5", 3), ("D5", 1), ("C5", 2), ("B4", 1), ("C5", 1)]),
        ("F", [("A4", 2), ("C5", 1), ("F5", 1), ("E5", 2), ("C5", 1), ("A4", 1)]),
        ("F", [("C5", 4), ("F5", 2), ("E5", 2)]),
        ("C", [("G5", 2), ("E5", 1), ("C5", 1), ("G5", 2), ("A5", 1), ("G5", 1)]),
        ("C", [("E5", 3), ("D5", 1), ("C5", 2), ("D5", 1), ("E5", 1)]),
        ("G", [("D5", 2), ("B4", 1), ("G4", 1), ("B4", 2), ("D5", 1), ("G5", 1)]),
        ("G", [("B4", 2), ("D5", 2), ("E5", 4)]),
    ]

    def gallop(chord, full):
        r = roots[chord]
        for _ in range(4):
            s.seq(f"{r} {r} {up(r)} {r}" if full else f"{r} - {up(r)} -")

    def arps(chord, last_bar=False):
        a, b, c = triads[chord]
        pattern = [b, c, up(a), c, a, b, c, up(a), up(b), up(a), c, b]
        i = 0
        for beat in range(4):
            s.note(roots[chord], 1, FX_KICK)
            if last_bar and beat == 3:
                s.seq(f"{b} {c} {up(a)}")
                continue
            for _ in range(3):
                s.note(pattern[i % len(pattern)])
                i += 1

    gallop("Am", False), gallop("Am", False), gallop("F", True), gallop("F", True)
    arps("C"), arps("C"), arps("G"), arps("G", last_bar=True)
    for chord, melody in hook:
        pumped_bar(s, roots[chord], melody)
    s.seq("A5:16~<E5 G5:8~ E5:8~<G5 F5:12~ E5:4~")
    s.seq("F4 A4 C5 F4 A4 C5 F5 A4 C5 F5 A5 C5 F5 A5 C6 E6")
    for chord, melody in hook[4:7]:
        pumped_bar(s, roots[chord], melody, octave=1)
    s.seq("A3!")
    s.seq("A5:11~<E5 -:4")
    assert s.units() == 24 * 16
    return s


# --- Spree FM: synthwave ----------------------------------------------------------------

def ringbahn():
    """112 BPM synthwave in E minor over Em - C - G - D."""
    s = Song("Ringbahn", "Die Lichter", 134)
    roots = {"Em": "E3", "C": "C4", "G": "G3", "D": "D4"}
    triads = {"Em": "E4 G4 B4", "C": "C4 E4 G4", "G": "G4 B4 D5", "D": "D4 F#4 A4"}
    chords = ["Em", "C", "G", "D"]
    # Intro: rising arpeggios over the kick.
    for chord in chords * 2:
        a, b, c = triads[chord].split()
        for beat in range(4):
            s.note(roots[chord], 1, FX_KICK)
            s.seq(f"{a} {b} {c}" if beat % 2 == 0 else f"{up(a)} {c} {b}")
    melody = [
        [("B4", 2), ("E5", 2), ("G5", 2), ("F#5", 1), ("E5", 1)],
        [("G5", 3), ("E5", 1), ("C5", 2), ("E5", 2)],
        [("D5", 2), ("G5", 2), ("B5", 2), ("A5", 1), ("G5", 1)],
        [("F#5", 4), ("A5", 2), ("F#5", 2)],
        [("B5", 2), ("A5", 1), ("G5", 1), ("F#5", 2), ("E5", 2)],
        [("G5", 2), ("E5", 2), ("C5", 2), ("D5", 1), ("E5", 1)],
        [("D5", 2), ("B4", 2), ("D5", 2), ("G5", 2)],
        [("F#5", 2), ("E5", 2), ("D5", 2), ("E5", 2)],
    ]
    for rep in range(2):
        for i, bar in enumerate(melody):
            pumped_bar(s, roots[chords[i % 4]], bar)
    # Outro: the arpeggios fade to a held E.
    for chord in chords:
        a, b, c = triads[chord].split()
        for beat in range(4):
            s.note(roots[chord], 1, FX_KICK)
            s.seq(f"{up(a)} {c} {b}")
    s.seq("E3! E5:15~<B4")
    return s


# --- Kiez 130: Berlin techno ------------------------------------------------------------

HAT = "A7."


def lagerhalle():
    """130 BPM techno in A minor: four-on-the-floor kicks, off-beat bass, a sliding acid line."""
    s = Song("Lagerhalle", "Betonwerk", 115)
    acid = ["A3", "A3", "C4", "A3", "E4_", "A3", "G3", "A3", "C4_", "D4<C4", "A3", "A4"]

    def bar(kind, octave=0):
        i = 0
        for beat in range(4):
            if kind != "breakdown":
                s.seq("A2!")
            else:
                s.rest(1)
            if kind == "hats":
                s.seq(f"- {HAT} -")
            elif kind == "bass":
                s.seq(f"- A3. {HAT}")
            else:
                for _ in range(3):
                    tok = acid[i % len(acid)]
                    if octave:
                        m = re.match(r"([A-G][#b]?\d)(.*)", tok)
                        tok = up(m.group(1)) + re.sub(r"<([A-G][#b]?\d)", lambda x: "<" + up(x.group(1)), m.group(2))
                    s.seq(tok)
                    i += 1

    for _ in range(4):
        bar("hats")
    for _ in range(4):
        bar("bass")
    for _ in range(8):
        bar("acid")
    for _ in range(3):
        bar("breakdown")
    s.seq("A3 A3 A3 A3 C4 C4 C4 C4 E4 E4 E4 E4 A4 C5 E5 A5")  # riser
    for _ in range(4):
        bar("acid", octave=1)
    for _ in range(2):
        bar("bass")
    return s


def nachtbus():
    """126 BPM minimal techno in D minor: stabbed arpeggios over Dm - Bb - F - C."""
    s = Song("Nachtbus N8", "Rauschen", 119)
    roots = ["D3", "Bb2", "F3", "C3"]
    stabs = ["D4 F4 A4", "D4 F4 Bb4", "C4 F4 A4", "C4 E4 G4"]
    for _ in range(2):
        for r in roots:
            for beat in range(4):
                s.seq(f"{r}! - {HAT} -" if beat % 2 == 0 else f"{r}! - {up(r)}. {HAT}")
    for rep in range(3):
        for r, chord in zip(roots, stabs):
            a, b, c = chord.split()
            for beat in range(4):
                if beat == 3 and rep == 2:
                    s.seq(f"{r}! {up(c)} {up(b)} {up(a)}")
                else:
                    s.seq(f"{r}! {a}. {b}. {c}" if beat % 2 == 0 else f"{r}! {c}. {b} {HAT}")
    lead = "D5:4~ F5:2 E5:2 D5:4~ A4:4 Bb4:4~ D5:2 F5:2 A5:6~ G5:2 F5:4 E5:2 D5:2 C5:4~ E5:4 G5:8~ F5:4 E5:4"
    s.seq(lead)
    for r in roots:
        for beat in range(4):
            s.seq(f"{r}! {HAT} {up(r)}. {HAT}")
    s.seq("D3! D5:15~<A4")
    return s


# --- West Coast 92: G-funk ------------------------------------------------------------------
# On a triplet grid: 12 units per beat, so 8+4 is a swung eighth pair.

def low_rider():
    """The original GTF theme, extended: a swung bass riff answered by a sliding whistle lead."""
    s = Song("Low Rider Allee", "DJ Kurfuerst", 54)
    riff = {
        "Gm": "G3:8 G3:4 -:4 Bb3:4 C4:4",
        "Eb": "Eb3:8 Eb3:4 -:4 G3:4 Bb3:4",
        "Cm": "C4:8 C4:4 -:4 Eb4:4 F4:4",
        "D": "D4:8 D4:4 -:4 F#4:4 A4:4",
    }
    lead_a = {
        "Gm": "F5:8~_<D5 D5:4 F5:4 G5:8~<F5",
        "Eb": "G5:4_ F5:4 D5:8~_ C5:8~<D5",
        "Cm": "Eb5:8~<C5 D5:4 C5:4 Bb4:8~",
        "D": "A4:4 C5:4_ D5:16~<A4",
    }
    lead_b = {
        "Gm": "Bb5:8~<G5 G5:4 F5:4 D5:8~",
        "Eb": "Eb5:4 F5:4 G5:8~_ Bb5:8~<G5",
        "Cm": "G5:8~ F5:4 Eb5:4 C5:8~<Eb5",
        "D": "D5:4 F#5:4_ A5:16~<D5",
    }
    for lead in (lead_a, lead_a, lead_b, lead_a):
        for chord in ("Gm", "Eb", "Cm", "D"):
            s.seq(riff[chord])
            s.seq(lead[chord])
    s.seq("G3:8 G3:4 -:12 G5:24~<D5")
    return s


def sonnenallee():
    """Slow G-funk in F minor over Fm - Bbm - Eb - C: a walking bass and a lazy whistle."""
    s = Song("Sonnenallee Sunset", "Kiez Kartell", 58)
    bass = {
        "Fm": "F3:8 F3:4 Ab3:8 C4:4",
        "Bbm": "Bb3:8 Bb3:4 Db4:8 F4:4",
        "Eb": "Eb3:8 Eb3:4 G3:8 Bb3:4",
        "C": "C4:8 C4:4 E4:8 G4:4",
    }
    leads = [
        {"Fm": "C6:8~<Ab5 Ab5:4 F5:12~", "Bbm": "Db6:8~<Bb5 Bb5:4 F5:12~",
         "Eb": "Eb6:8~<C6 Bb5:4 G5:12~", "C": "E5:8 G5:4 C6:12~<G5"},
        {"Fm": "Ab5:4 C6:8~ Bb5:4 Ab5:8~", "Bbm": "F5:4 Ab5:8 Bb5:12~<F5",
         "Eb": "G5:8 Bb5:4 Eb6:12~<Bb5", "C": "C6:8~ Bb5:4 G5:4 E5:8~"},
    ]
    for lead in leads + leads:
        for chord in ("Fm", "Bbm", "Eb", "C"):
            s.seq(bass[chord])
            s.seq(lead[chord])
    s.seq("F3:8 F3:4 -:12 F5:24~<C5")
    return s


# --- Klassik 1800: public-domain classics ---------------------------------------------------

def ode_to_joy():
    """Beethoven, Symphony No. 9: the "Ode to Joy" theme, then its second half an octave up."""
    s = Song("Ode an die Freude", "L. van Beethoven", 125)
    q, h, dq, e = 4, 8, 6, 2
    a = f"F#5:{q} F#5:{q} G5:{q} A5:{q} A5:{q} G5:{q} F#5:{q} E5:{q} D5:{q} D5:{q} E5:{q} F#5:{q}"
    phrase1 = a + f" F#5:{dq}~ E5:{e} E5:{h}~"
    phrase2 = a + f" E5:{dq}~ D5:{e} D5:{h}~"
    middle = (f"E5:{q} E5:{q} F#5:{q} D5:{q} E5:{q} F#5:{e} G5:{e} F#5:{q} D5:{q} "
              f"E5:{q} F#5:{e} G5:{e} F#5:{q} E5:{q} D5:{q} E5:{q} A4:{h}~")
    for part in (phrase1, phrase2, middle, phrase2):
        s.seq(part)
    s.seq(middle, transpose=12)
    s.seq(phrase2, transpose=12)
    s.seq(f"-:{h}")
    return s


def fur_elise():
    """Beethoven, "Fuer Elise": the opening theme, three times, with the left-hand arpeggios."""
    s = Song("Fuer Elise", "L. van Beethoven", 150)
    turn = "E5 D#5 E5 B4 D5 C5"
    first = f"{turn} A4:2 E3 C4 E4 A4 B4:2 E3 E4 G#4 B4 C5:2 E3 E4 E5 D#5"
    second = f"{turn} A4:2 E3 C4 E4 A4 B4:2 E3 E4 C5 B4 A4:4 E5 D#5"
    s.seq("E5 D#5")
    for _ in range(3):
        s.seq(first)
        s.seq(second)
    s.seq(f"{turn} A4:8~")
    return s


def mountain_king():
    """Grieg, "In the Hall of the Mountain King": the theme, getting faster and faster."""
    parts = []
    theme = ("B3 C#4 D4 E4 F#4 D4 F#4:2 E#4 C#4 E#4:2 E4 C4 E4:2 "
             "B3 C#4 D4 E4 F#4 D4 F#4 B4 A4 F#4 D4 F#4 A4:4")
    for i, unit in enumerate((170, 140, 115, 95, 80)):
        s = Song("Halle des Bergkoenigs", "Edvard Grieg", unit)
        s.seq(theme)
        s.seq(theme, transpose=7 if i % 2 else 0)
        if i == 4:
            s.seq("B3! B4:2 - F#4:2 - B3:6~")
        parts.append(s)
    return parts


# --- Ostrock 89: rock -------------------------------------------------------------------------

def trabant_turbo():
    """140 BPM rock in E minor: palm-muted chugs, a riff, and a sliding solo."""
    s = Song("Trabant Turbo", "Die Plattenbauer", 107)
    riff = "E3. E3. G3:2 E3. E3. A3:2 E3. E3. B3 A3 G3:2 E3:2"
    riff2 = "E3. E3. G3:2 E3. E3. A3:2 E3. E3. D4 B3 A3:2 G3:2"
    for _ in range(2):
        s.seq(riff)
        s.seq(riff2)
    # Call and response: the riff, then a lead fill.
    fills = ["E5:4~<B4 D5:2 B4:2 G4:4 -:4", "A4:2 B4:2 D5:8~<B4 -:4",
             "G5:4~<E5 E5:2 D5:2 B4:4 -:4", "D5:2 E5:10~<D5 -:4"]
    for f in fills:
        s.seq(riff)
        s.seq(f)
    solo = [
        [("E5", 2), ("G5", 2), ("A5", 2), ("B5", 2)],
        [("A5", 4), ("G5", 2), ("E5", 2)],
        [("D5", 2), ("E5", 2), ("G5", 2), ("E5", 2)],
        [("B4", 8)],
        [("E5", 2), ("G5", 2), ("A5", 2), ("B5", 2)],
        [("D6", 4), ("B5", 2), ("A5", 2)],
        [("G5", 2), ("A5", 2), ("B5", 2), ("G5", 2)],
        [("E5", 8)],
    ]
    for bar in solo:
        pumped_bar(s, "E3", bar)
    for _ in range(2):
        s.seq(riff)
        s.seq(riff2)
    s.seq("E3! E4:7~ E3! E5:7~<B4")
    return s


def mauerspecht():
    """96 BPM rock ballad in G: arpeggiated verse, a sung-style lead and a big ending."""
    s = Song("Mauerspecht", "Grenzgang", 156)
    chords = ["G3 B3 D4 G4", "D3 F#3 A3 D4", "E3 G3 B3 E4", "C3 E3 G3 C4"]
    for _ in range(2):
        for ch in chords:
            a, b, c, d = ch.split()
            s.seq(f"{a} {b} {c} {d} {c} {b} {c} {d} {a} {b} {c} {d} {up(a)} {d} {c} {b}")
    lead = [
        "D5:4~ B4:2 G4:2 A4:4~ B4:4",
        "A4:4~ F#4:2 D4:2 A4:6~ -:2",
        "B4:4~ G4:2 E4:2 B4:2 C5:2 D5:4~",
        "C5:4 E5:4 D5:6~<C5 -:2",
        "D5:4~ B4:2 G4:2 D5:2 E5:2 G5:4~",
        "F#5:4~ E5:2 D5:2 A4:6~ -:2",
        "G5:4~<E5 E5:2 B4:2 E5:2 F#5:2 G5:4~",
        "E5:4 G5:4 D5:8~",
    ]
    for i, line in enumerate(lead):
        # A kick on the downbeat takes the first unit of each line's opening note.
        root = chords[i % 4].split()[0]
        first, rest = line.split(" ", 1)
        assert ":4" in first
        s.seq(f"{root}! {first.replace(':4', ':3', 1)} {rest}")
    s.seq("G3! D5 G5:14~<D5")
    return s


# --- Schlager 1-2-3: oom-pah and disco Schlager -------------------------------------------------

def beat_bar(song, roots, melody):
    """A 4/4 bar on a sixteenth grid with a bass "oom" on each beat (one root per beat) and the
    melody (note, eighths) in between: the pumped bar again, with a root for every beat."""
    grid = []
    for name, eighths in melody:
        for u in range(eighths * 2):
            grid.append((name, u == 0))
    assert len(grid) == 16, melody
    u = 0
    while u < 16:
        if u % 4 == 0:
            song.note(roots[u // 4], 1, FX_KICK)
            u += 1
            continue
        name = grid[u][0]
        length = 1
        while u + length < 16 and (u + length) % 4 and grid[u + length][0] == name and not grid[u + length][1]:
            length += 1
        if name == "-":
            song.rest(length)
        else:
            held = u + length < 16 and (u + length) % 4 == 0 and grid[u + length][0] == name
            song.note(name, length, (FX_VIB if length >= 3 else 0) | (FX_LEG if held else 0))
        u += length


def spreewaldgurke():
    """A fast polka in C: oom-pah, a bouncy tune, a trio in F, and the tune again."""
    s = Song("Spreewaldgurke", "Die Froehlichen Fuenf", 75)
    chords = {"C": ("C3", "E4 G4"), "G": ("G2", "D4 G4"), "F": ("F3", "A4 C5")}

    def oompah(ch, beats=4):
        root, pah = chords[ch]
        a, b = pah.split()
        for k in range(beats):
            s.seq(f"{root}! -" + f" {a}. {b}." if k % 2 else f"{root}! - {up(root)}. -")

    for ch in ["C", "C", "G", "C"]:
        oompah(ch)
    tune = [
        ("C", [("E5", 1), ("G5", 1), ("E5", 1), ("C5", 1), ("D5", 1), ("E5", 1), ("F5", 1), ("D5", 1)]),
        ("G", [("D5", 1), ("F5", 1), ("D5", 1), ("B4", 1), ("C5", 1), ("D5", 1), ("E5", 1), ("C5", 1)]),
        ("C", [("C5", 1), ("E5", 1), ("G5", 1), ("C6", 1), ("B5", 1), ("G5", 1), ("A5", 1), ("G5", 1)]),
        ("C", [("G5", 2), ("E5", 2), ("C5", 2), ("-", 2)]),
        ("F", [("F5", 1), ("A5", 1), ("F5", 1), ("C5", 1), ("D5", 1), ("F5", 1), ("A5", 1), ("F5", 1)]),
        ("C", [("E5", 1), ("G5", 1), ("E5", 1), ("C5", 1), ("E5", 1), ("G5", 1), ("C6", 1), ("G5", 1)]),
        ("G", [("D5", 1), ("G5", 1), ("F5", 1), ("D5", 1), ("B4", 1), ("D5", 1), ("G5", 1), ("B4", 1)]),
        ("C", [("C5", 2), ("G4", 2), ("C5", 4)]),
    ]
    roots = {"C": "C3", "G": "G2", "F": "F3"}
    for rep in range(2):
        for ch, mel in tune:
            beat_bar(s, [roots[ch], up(roots[ch]) if ch != "G" else "D3", roots[ch], "G2" if ch == "C" else roots[ch]], mel)
    # Trio in F: a slower, singing tune.
    trio = [
        ("F", [("A5", 3), ("G5", 1), ("F5", 2), ("C5", 2)]),
        ("C", [("G5", 3), ("F5", 1), ("E5", 2), ("C5", 2)]),
        ("C", [("E5", 2), ("G5", 2), ("C6", 2), ("B5", 1), ("A5", 1)]),
        ("F", [("A5", 6), ("-", 2)]),
    ]
    for ch, mel in trio * 2:
        beat_bar(s, [roots[ch], roots[ch], roots[ch], roots[ch]], mel)
    for ch, mel in tune:
        beat_bar(s, [roots[ch], up(roots[ch]) if ch != "G" else "D3", roots[ch], "G2" if ch == "C" else roots[ch]], mel)
    s.seq("C3! C6:3 - G2! - C3! C5:6~")
    return s


def sommer_am_wannsee():
    """Disco Schlager in G at 120 BPM: octave bass, a sunny chorus, and a key change at the end."""
    s = Song("Sommer am Wannsee", "Heidi und die Herzbuben", 125)
    prog = [("G", "G3"), ("D", "D3"), ("Em", "E3"), ("C", "C3")]
    for _ in range(2):
        for _, r in prog:
            for _ in range(4):
                s.seq(f"{r}! - {up(r)}. -")
    verse = [
        [("B4", 2), ("D5", 2), ("G5", 3), ("F#5", 1)],
        [("A5", 4), ("F#5", 2), ("D5", 2)],
        [("E5", 2), ("G5", 2), ("B5", 3), ("A5", 1)],
        [("G5", 4), ("E5", 2), ("C5", 2)],
    ]
    chorus = [
        [("D5", 1), ("G5", 1), ("G5", 2), ("A5", 1), ("B5", 1), ("B5", 2)],
        [("A5", 2), ("F#5", 2), ("D5", 4)],
        [("E5", 1), ("G5", 1), ("B5", 2), ("C6", 1), ("B5", 1), ("A5", 2)],
        [("G5", 2), ("E5", 2), ("C5", 2), ("D5", 2)],
    ]
    for part in (verse, verse, chorus, chorus):
        for (ch, r), mel in zip(prog, part):
            pumped_bar(s, r, mel)
    # Key change up a tone for the last chorus.
    for (ch, r), mel in zip(prog, chorus):
        pumped_bar(s, shift(r, 2), [(shift(n, 2) if n != "-" else n, e) for n, e in mel])
    s.seq("A3! A5:15~<E5")
    return s


# --- Kiez Punk: fast and loud ----------------------------------------------------------------------

def spaeti_bis_sechs():
    """180 BPM punk in E: palm-muted chugs, a shouted verse, a big chorus."""
    s = Song("Spaeti bis Sechs", "Die Abrissbirnen", 83)

    def chug(root, bars=1):
        r, f = root, shift(root, 7)
        for _ in range(bars):
            s.seq(f"{r}. {r}. {f}. {r}. {r}. {r}. {f}. {r}. {r}. {r}. {f}. {r}. {f} {r} {f} {r}")

    for r in ["E3", "E3", "C3", "D3"]:
        chug(r)
    verse = [
        ("E3", [("B4", 1), ("B4", 1), ("B4", 1), ("A4", 1), ("G4", 2), ("E4", 2)]),
        ("E3", [("B4", 1), ("B4", 1), ("D5", 1), ("B4", 1), ("A4", 4)]),
        ("C3", [("G4", 1), ("G4", 1), ("G4", 1), ("A4", 1), ("B4", 2), ("G4", 2)]),
        ("D3", [("A4", 2), ("F#4", 2), ("D4", 4)]),
    ]
    chorus = [
        ("C3", [("E5", 2), ("E5", 2), ("D5", 2), ("C5", 2)]),
        ("G3", [("D5", 2), ("D5", 2), ("B4", 4)]),
        ("D3", [("A4", 2), ("B4", 2), ("C5", 2), ("D5", 2)]),
        ("E3", [("E5", 6), ("-", 2)]),
    ]
    for part in (verse, verse, chorus, verse, chorus, chorus):
        for r, mel in part:
            pumped_bar(s, r, mel)
    for r in ["E3", "C3", "D3", "E3"]:
        chug(r)
    s.seq("E3! E4. - E3! E5:12~")
    return s


def u8_nach_nirgendwo():
    """Punk in A minor: a two-chord stomp that never quite gets anywhere."""
    s = Song("U8 nach Nirgendwo", "Kabelbrand", 88)
    hook = [
        ("A3", [("C5", 1), ("C5", 1), ("C5", 1), ("B4", 1), ("A4", 2), ("C5", 2)]),
        ("G3", [("B4", 1), ("B4", 1), ("B4", 1), ("A4", 1), ("G4", 4)]),
        ("F3", [("A4", 2), ("C5", 2), ("F5", 2), ("E5", 2)]),
        ("E3", [("E5", 4), ("B4", 2), ("G#4", 2)]),
    ]
    shout = [
        ("A3", [("A5", 2), ("A5", 2), ("G5", 2), ("E5", 2)]),
        ("A3", [("A5", 2), ("A5", 2), ("C6", 4)]),
        ("F3", [("A5", 2), ("G5", 2), ("F5", 2), ("E5", 2)]),
        ("E3", [("E5", 2), ("G#5", 2), ("B5", 4)]),
    ]
    for r in ["A3", "A3", "G3", "E3"]:
        f = shift(r, 7)
        s.seq(f"{r}. {r}. {f}. {r}. " * 4)
    for part in (hook, hook, shout, hook, shout, shout):
        for r, mel in part:
            pumped_bar(s, r, mel)
    s.seq("A3! A4. - A3! A5:12~")
    return s


# --- Stations -------------------------------------------------------------------------------

def build():
    theme = spree_nights()
    stations = [
        ("Spree FM", "Synthwave", [theme, ringbahn()]),
        ("Kiez 130", "Berlin techno", [lagerhalle(), nachtbus()]),
        ("West Coast 92", "G-funk", [low_rider(), sonnenallee()]),
        ("Klassik 1800", "Classical", [ode_to_joy(), fur_elise()] + mountain_king()),
        ("Ostrock 89", "Rock", [trabant_turbo(), mauerspecht()]),
        ("Schlager 1-2-3", "Schlager", [spreewaldgurke(), sommer_am_wannsee()]),
        ("Kiez Punk", "Punk", [spaeti_bis_sechs(), u8_nach_nirgendwo()]),
    ]
    return theme, stations


def c_string(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def write_header(theme, stations):
    songs = []
    index = {}
    for s in [theme] + [song for _, _, ss in stations for song in ss]:
        if id(s) not in index:
            index[id(s)] = len(songs)
            songs.append(s)
    # The notes go on the SD card (three bytes each: MIDI note, units, effects); the app only
    # keeps the song that's playing in RAM.
    blob = bytearray(b"GTFS")
    offsets = []
    for s in songs:
        offsets.append((len(blob) - 4) // 3)
        for n, units, fx, off in s.notes:
            assert units < 256 and 0 <= n < 128
            blob += bytes((n, units, fx | ((off + 8) << 4 if off else 0)))
    with open(os.path.join(ROOT, "files", "music.gtfsong"), "wb") as f:
        f.write(blob)

    out = ["// Generated by tools/gen_music.py. Do not edit.", "#pragma once", ""]
    out.append(f"#define SONG_COUNT {len(songs)}")
    out.append(f"#define MAX_SONG_NOTES {max(len(s.notes) for s in songs)}")
    out.append("static const Song SONGS[SONG_COUNT] = {")
    for i, s in enumerate(songs):
        out.append(f"    {{{c_string(s.artist)}, {c_string(s.title)}, {offsets[i]}, {len(s.notes)}, {s.unit_ms}, {s.ms()}}},")
    out.append("};")
    out.append("")
    out.append("#define THEME_SONG 0")
    flat = []
    out.append(f"#define STATION_COUNT {len(stations)}")
    out.append("static const Station STATIONS[STATION_COUNT] = {")
    for name, genre, ss in stations:
        first = len(flat)
        flat += [index[id(s)] for s in ss]
        total = sum(s.ms() for s in ss)
        out.append(f"    {{{c_string(name)}, {c_string(genre)}, {first}, {len(ss)}, {total}}},")
    out.append("};")
    out.append("")
    out.append("static const uint8_t PLAYLIST[] = {" + ", ".join(map(str, flat)) + "};")
    with open(os.path.join(ROOT, "gtf_songs.h"), "w") as f:
        f.write("\n".join(out) + "\n")
    return songs


def render(songs, path, rate=11025, seconds=None):
    """Square-wave preview with the same timing and effects as gtf_music.c."""
    samples = bytearray()
    for s in songs:
        phase = 0.0
        start = len(samples)
        for n, units, fx, off in s.notes:
            length = units * s.unit_ms
            freq = hz(n) if n else 0
            frm = hz(n + off) if off else 0
            for i in range(int(length * rate / 1000)):
                t = i * 1000 / rate
                on = freq and ((fx & FX_LEG) or t < length - GAP_MS) and not ((fx & FX_SHORT) and t >= SHORT_MS)
                f = freq
                if frm and t < SLIDE_MS:
                    f = frm + (freq - frm) * t / SLIDE_MS
                if (fx & FX_KICK) and t < KICK_MS:
                    f = freq * (1 + 1.5 * (1 - t / KICK_MS))
                if (fx & FX_VIB) and t > SLIDE_MS:
                    ph = t % VIB_PERIOD_MS
                    tri = ph / (VIB_PERIOD_MS / 2) if ph < VIB_PERIOD_MS / 2 else 2 - ph / (VIB_PERIOD_MS / 2)
                    f *= 1 + 0.015 * (tri * 2 - 1)
                if on:
                    phase = (phase + f / rate) % 1.0
                    samples.append(128 + (40 if phase < 0.5 else -40))
                else:
                    samples.append(128)
            if seconds and len(samples) - start >= seconds * rate:
                break
        if seconds:
            del samples[start + seconds * rate:]
            samples.extend(b"\x80" * (rate // 2))
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(1)
        w.setframerate(rate)
        w.writeframes(bytes(samples))


if __name__ == "__main__":
    theme, stations = build()
    songs = write_header(theme, stations)
    assert theme.units() == 24 * 16
    for name, genre, ss in stations:
        total = sum(s.ms() for s in ss) / 1000
        print(f"{name:14} {genre:14} {total:6.1f} s: " + ", ".join(f"{s.title} ({s.ms() / 1000:.0f}s)" for s in ss))
    print(f"{len(songs)} songs, {sum(len(s.notes) for s in songs)} notes")
    if len(sys.argv) > 1:
        render([theme], os.path.join(sys.argv[1], "loading_theme.wav"))
        # One song from each station, 15 seconds each.
        render([ss[0] if name != "Klassik 1800" else ss[2] for name, _, ss in stations],
               os.path.join(sys.argv[1], "radio_preview.wav"), rate=8000, seconds=15)
