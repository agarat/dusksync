#!/usr/bin/env python3
"""The music of Dusksync, an original piece for small orchestra. Writes the score as MIDI and records it with the
FluidR3 instruments (MIT license). Needs fluidsynth, fluid-soundfont-gm and ffmpeg."""
import array
import random
import subprocess
import tempfile
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
FONT = "/usr/share/sounds/sf2/FluidR3_GM.sf2"
RATE, TICKS = 48000, 480
NOTES = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}
# name: channel, instrument, volume, pan, reverb
PLAYERS = {
    "horn": (2, 60, 88, 44, 85), "harp": (3, 46, 100, 40, 60),
    "violins": (4, 48, 92, 46, 75), "strings": (5, 49, 84, 72, 80), "cellos": (6, 42, 84, 84, 65), "basses": (7, 43, 92, 90, 55),
    "choir": (8, 52, 58, 64, 100), "timpani": (10, 47, 92, 64, 80), "celesta": (11, 8, 62, 34, 80),
}


def number(name):
    return NOTES[name[0]] + name.count("#") - name.count("b") + 12 * (int(name[-1]) + 1)


class Score:
    def __init__(self, tempo):
        self.tempo, self.events, self.random = tempo, [], random.Random(7)
        for channel, program, volume, pan, reverb in PLAYERS.values():
            self.add(0, 0xC0 | channel, program)
            for control, value in ((7, volume), (10, pan), (91, reverb), (93, 0), (11, 100)):
                self.add(0, 0xB0 | channel, control, value)

    def add(self, beat, *data):
        self.events.append((max(0, round(beat * TICKS)), len(self.events), bytes(data)))

    def note(self, player, beat, name, beats, loud, human=.012):
        channel, key = PLAYERS[player][0], number(name)
        start = beat + self.random.uniform(0, human)
        self.add(start, 0x90 | channel, key, max(1, min(127, loud + self.random.randint(-4, 4))))
        self.add(start + beats, 0x80 | channel, key, 0)

    def swell(self, player, beat, beats, low, high):
        """Breath: up and down again."""
        for i in range(25):
            t = i / 24
            self.add(beat + beats * t, 0xB0 | PLAYERS[player][0], 11, round(low + (high - low) * (1 - (2 * t - 1) ** 2)))

    def line(self, player, beat, notes, loud, joined=.97):
        for item in notes.split():
            name, beats = item.split(":")
            if name != "-":
                self.note(player, beat, name, float(beats) * joined, loud)
            beat += float(beats)

    def record(self, seconds):
        """Samples, stereo and interleaved, from the start to that second."""
        track, last = bytearray(b"\0\xff\x51\x03" + round(60e6 / self.tempo).to_bytes(3, "big")), 0
        end = (max([round(seconds * self.tempo / 60 * TICKS)] + [e[0] for e in self.events]), 0, b"\xff\x2f\0")
        for tick, _, data in sorted(self.events) + [end]:
            delta, last = tick - last, tick
            track += bytes(0x80 | delta >> shift & 127 for shift in (21, 14, 7) if delta >> shift) + bytes([delta & 127]) + data
        with tempfile.TemporaryDirectory() as folder:
            midi, sound = Path(folder, "score.mid"), Path(folder, "sound.raw")
            midi.write_bytes(b"MThd\0\0\0\6\0\0\0\1" + TICKS.to_bytes(2, "big") + b"MTrk" + len(track).to_bytes(4, "big") + track)
            subprocess.run(["fluidsynth", "-niq", "-r", str(RATE), "-g", ".5", "-o", "synth.chorus.active=0", "-o", "synth.polyphony=512",
                            "-o", "synth.reverb.room-size=0.82", "-o", "synth.reverb.damp=0.35", "-o", "synth.reverb.width=0.9",
                            "-o", "synth.reverb.level=0.75", "-T", "raw", "-O", "s16", "-F", sound, FONT, midi], check=True)
            return array.array("h", sound.read_bytes())[:round(seconds * RATE) * 2]


def level(samples, top=29000):
    peak = max(max(samples), -min(samples))
    return array.array("h", (round(v * top / peak) for v in samples))


def save(name, samples, *options):
    with tempfile.NamedTemporaryFile(suffix=".wav") as file:
        with wave.open(file.name, "wb") as out:
            out.setparams((2, 2, RATE, 0, "NONE", ""))
            out.writeframes(samples.tobytes())
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", file.name, "-map_metadata", "-1", "-bitexact", *options, ROOT / name], check=True)


def chord(score, beat, beats, loud, **notes):
    for player, names in notes.items():
        for name in names.split():
            score.note(player, beat, name, beats, loud, 0)


def call(score, last):
    """The opening of both pieces: a harp, and the horn over the strings. last: length of the final note."""
    for i, name in enumerate("D3 A3 D4 F#4 A4 D5 E5 F#5 A5 D6".split()):
        score.note("harp", i * .11, name, 4, 74 + 2 * i, 0)
    chord(score, .3, last + 1.6, 84, strings="D3 A3 D4 F#4 A4", cellos="D2 A2", basses="D2")
    chord(score, .3, last + 1.6, 70, choir="A3 D4 F#4")
    score.line("horn", .5, f"A3:.5 D4:.5 E4:.5 A4:{last}", 92)
    score.line("violins", .5, f"A4:.5 D5:.5 E5:.5 A5:{last}", 86)
    score.note("timpani", 2, "D3", 2, 84)
    score.note("celesta", 2, "A6", 2, 60)


score = Score(120)  # the HOME Menu allows three seconds
call(score, 2.6)
save("consoles/3ds/sound.wav", level(score.record(2.9)), "-af", "afade=t=out:st=2.2:d=0.7", "-ar", "32000", "-c:a", "pcm_s16le")

score = Score(120)
call(score, 2.4)
chord(score, 4.5, 2, 86, strings="Bb2 F3 D4 F4 Bb4", cellos="Bb2", basses="Bb1", choir="Bb3 D4 F4")
score.line("horn", 4.5, "D4:1 F4:.5 G4:.5", 90)
score.line("violins", 4.5, "D5:1 F5:.5 G5:.5", 86)
chord(score, 6.5, 2, 90, strings="C3 G3 E4 G4 C5", cellos="C3", basses="C2", choir="C4 E4 G4")
score.line("horn", 6.5, "E4:1 G4:.5 E4:.5", 94)
score.line("violins", 6.5, "E5:1 G5:.5 E5:.5", 90)
for i in range(10):
    score.note("timpani", 7.25 + i / 8, "A2", .2, 40 + 5 * i, 0)
for i, name in enumerate("A3 D4 F#4 A4 D5 F#5 A5 D6 F#6 A6".split()):
    score.note("harp", 7.95 + i * .07, name, 4, 74 + 2 * i, 0)
chord(score, 8.5, 5, 96, strings="D3 A3 D4 F#4 A4 D5", cellos="D2 A2", basses="D2", choir="A3 D4 F#4 A4", horn="F#4 A4", violins="F#5 D6")
score.note("timpani", 8.5, "D3", 3, 100)
score.note("celesta", 8.5, "D7", 3, 64)
save("consoles/wii/sound.wav", level(score.record(7.5)), "-af", "afade=t=out:st=5.3:d=2.2", "-ar", "32000", "-c:a", "pcm_s16le")
