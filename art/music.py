#!/usr/bin/env python3
"""Plays the music of Dusksync, an original melody for harp and ocarina, into the sounds of the Wii and the 3DS.
Usage: music.py. Standard library only."""
import array
import math
import random
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
RATE = 32000
NAMES = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}


def pitch(name):
    """D4, F#5, Bb3 -> Hz"""
    return 440 * 2 ** ((NAMES[name[0]] + name.count("#") - name.count("b") + 12 * int(name[-1]) - 57) / 12)


def harp(name, volume=.2):
    f, length = pitch(name), 2.6
    decay = 1.6 + f / 300
    return [volume * min(1, i / 60) * math.exp(-decay * i / RATE) * (
        math.sin(a := 2 * math.pi * f * i / RATE) + .45 * math.sin(2 * a) * math.exp(-4 * i / RATE)
        + .22 * math.sin(3.01 * a) * math.exp(-8 * i / RATE)) for i in range(int(length * RATE))]


def ocarina(name, seconds, volume=.2):
    f, noise, phase, breath, out = pitch(name), random.Random(1), 0, 0, []
    count = int((seconds + .12) * RATE)
    for i in range(count):
        t = i / RATE
        vibrato = .006 * min(1, max(0, t - .25) * 3) * math.sin(2 * math.pi * 5.2 * t)
        phase += 2 * math.pi * f * (1 + vibrato - .012 * math.exp(-t * 40)) / RATE
        breath += .15 * (noise.uniform(-1, 1) - breath)
        shape = min(1, t / .06) * min(1, (count - i) / (.12 * RATE))
        out.append(volume * shape * (math.sin(phase) + .12 * math.sin(2 * phase) + .05 * math.sin(3 * phase) + .06 * breath))
    return out


def play(events, seconds, loop):
    """events: (start in seconds, samples). A loop keeps the tails: what sounds past the end returns at the start."""
    size = int(seconds * RATE) // 16 * 16  # the Wii plays blocks of 32 bytes
    mix = [0.0] * size
    # Dry sound plus a few echoes: the room.
    for delay, gain in ((0, 1), (.083, .22), (.137, .17), (.211, .13), (.307, .09), (.431, .06)):
        for start, samples in events:
            at = int((start + delay) * RATE)
            for i, value in enumerate(samples):
                if at + i < size or loop:
                    mix[(at + i) % size] += gain * value
    if not loop:
        fade = int(.5 * RATE)
        for i in range(fade):
            mix[size - 1 - i] *= i / fade
    top = max(map(abs, mix))
    return array.array("h", (int(v / top * 26000) for v in mix))


def save(name, samples, channels, rate_divider=1):
    with wave.open(str(ROOT / name), "wb") as file:
        file.setparams((channels, 2, RATE // rate_divider, 0, "NONE", ""))
        file.writeframes(array.array("h", (v for v in samples[::rate_divider] for _ in range(channels))).tobytes())


BEAT = 60 / 84
CHORDS = [  # one bar of 3 beats each, as six plucked notes
    "D3 A3 E4 F4 A4 E4", "Bb2 F3 D4 A4 D5 A4", "C3 G3 E4 G4 C5 G4", "A2 E3 C4 E4 G4 E4",
    "D3 A3 F4 A4 C5 A4", "G2 D3 B3 D4 F4 D4", "Bb2 F3 C4 D4 F4 D4", "A2 E3 B3 D4 E4 C#4"]
MELODY = [  # note, beats
    ("A4", 1.5), ("C5", .5), ("E5", 1), ("D5", 2), ("F4", 1), ("G4", 1.5), ("A4", .5), ("C5", 1), ("E4", 3),
    ("F5", 1.5), ("E5", .5), ("C5", 1), ("B4", 2), ("D5", 1), ("C5", 1), ("Bb4", 1), ("F4", 1), ("E4", 3)]

events = [((bar * 3 + n / 2) * BEAT, harp(note)) for bar, chord in enumerate(CHORDS) for n, note in enumerate(chord.split())]
at = 0
for note, beats in MELODY:
    events.append((at * BEAT, ocarina(note, beats * BEAT * .94)))
    at += beats
save("consoles/wii/music.wav", play(events, 24 * BEAT, True), 1)

jingle = [(i * .11, harp(n, .22)) for i, n in enumerate("D4 A4 E5 F5 A5 E6".split())]
jingle += [(.66, ocarina("E5", .3)), (.98, ocarina("D5", .3)), (1.3, ocarina("A5", 1.0)), (1.3, harp("D3", .3)), (1.3, harp("A3", .2))]
save("consoles/3ds/sound.wav", play(jingle, 2.9, False), 2)
