#!/usr/bin/env python3
"""Builds guitar DI test riffs from the clean electric guitar recordings that
ship with Logic Pro (Alchemy "Mono Clean" and "Mute Guitar"), retuned to drop
tunings. Real strings give the amp models real pick attacks, string noise and
decays to work with, which synthetic plucks do not.

    python3 Tools/make_test_di.py renders/di

Writes 48 kHz mono WAVs peaking around -6 dBFS, like a hot humbucker DI:
  death.wav   drop-B gallops, palm mutes and an open chord
  black.wav   tremolo-picked minor chords in C standard
  sludge.wav  slow drop-A chords left to ring and feed back into the amp
  crust.wav   d-beat power chords in C standard
  vocal.wav   a male voice (Alchemy "Solo Tom") cut into shouted syllables
The samples are Apple's; the renders are for local listening only.
"""
import sys
from pathlib import Path

import numpy as np
import soundfile as sf
from scipy.signal import resample_poly

ALCHEMY = Path("/Library/Application Support/Logic/Alchemy Samples/Guitars/Electric Guitars")
RATE = 48000

# Recorded fundamentals of the samples used (measured).
CLEAN = {"C1": 65.41, "E1": 82.41, "G#1": 103.83, "C2": 130.81, "E2": 164.81, "G#2": 207.65, "C3": 261.63}
MUTE = {"C2": 65.41, "E2": 82.41, "G#2": 103.83, "C3": 130.81, "E3": 164.81}

_cache = {}


def sample(kind, freq):
    """The nearest recorded note, resampled to `freq`, at 48 kHz."""
    table, folder = (CLEAN, "Mono Clean") if kind == "clean" else (MUTE, "Mute Guitar")
    name = min(table, key=lambda k: abs(np.log(table[k] / freq)))
    key = (kind, name)
    if key not in _cache:
        data, sr = sf.read(ALCHEMY / folder / f"{folder} {name}.wav")
        if data.ndim > 1:
            data = data.mean(axis=1)
        data = resample_poly(data, RATE, sr)
        # Start at the pick attack.
        onset = np.argmax(np.abs(data) > 0.02 * np.abs(data).max())
        _cache[key] = data[max(0, onset - 48):] / np.abs(data).max()
    data = _cache[key]
    ratio = table[name] / freq  # >1 means play slower (lower)
    up, down = int(round(ratio * 1000)), 1000
    return resample_poly(data, up, down)


def note(out, t, freq, length, kind="mute", velocity=1.0, release=0.012):
    s = sample(kind, freq)
    n = min(int(length * RATE), len(s), len(out) - int(t * RATE))
    if n <= 0:
        return
    env = np.ones(n)
    r = min(n, int(release * RATE))
    env[n - r:] = np.linspace(1, 0, r) ** 2
    start = int(t * RATE)
    out[start:start + n] += s[:n] * env * velocity


def chord(out, t, root, length, kind="clean", velocity=1.0, intervals=(0, 7, 12), strum=0.008):
    for i, semis in enumerate(intervals):
        note(out, t + i * strum, root * 2 ** (semis / 12), length, kind, velocity * (1.0 - 0.15 * i))


def hz(midi):
    return 440.0 * 2 ** ((midi - 69) / 12)


B1, C2, D2, Eb2, F2, Fs2, G2, A1, Bb1 = hz(35), hz(36), hz(38), hz(39), hz(41), hz(42), hz(43), hz(33), hz(34)


def death():
    out = np.zeros(int(9.5 * RATE))
    s = 60 / 180 / 4
    t = 0.05
    for bar in range(3):
        for step in (0, 2, 3, 4, 6, 7, 8, 10, 11, 12, 14, 15):
            note(out, t + step * s, B1, s * 0.92, "mute", 0.9 + 0.1 * np.random.rand())
        t += 16 * s
    # Chromatic power chords.
    for root in (C2, Eb2, D2, Fs2):
        chord(out, t, root, 2 * s * 0.95, "clean", 0.8, (0, 7))
        t += 2 * s
    # Open chord, let ring, then stop dead.
    chord(out, t, B1, 2.2, "clean", 0.9, (0, 7, 12))
    t += 2.4
    # Fast single-note run.
    for k, root in enumerate((B1, C2, B1, D2, B1, Eb2, B1, C2) * 2):
        note(out, t + k * s, root, s * 0.9, "mute", 0.85)
    return out


def black():
    out = np.zeros(int(9.0 * RATE))
    s = 60 / 200 / 4 / 2  # 32nd-note tremolo at 200 bpm
    t = 0.05
    progression = [(hz(48), (0, 7, 15)), (hz(46), (0, 7, 15)), (hz(44), (0, 7, 16)), (hz(43), (0, 7, 15))]
    for root, shape in progression:
        for k in range(int(1.9 / s)):
            # Alternate picking: up-strokes a touch softer.
            v = 0.55 if k % 2 else 0.65
            chord(out, t + k * s, root, s * 1.1, "clean", v, shape, strum=0.002)
        t += 1.9
    chord(out, t, hz(48), 1.0, "clean", 0.8, (0, 7, 12, 15))
    return out


def sludge():
    out = np.zeros(int(10.0 * RATE))
    t = 0.05
    for root, length in ((A1, 2.4), (Bb1, 1.2), (C2, 1.2), (A1, 3.5)):
        chord(out, t, root, length, "clean", 0.95, (0, 7, 12), strum=0.025)
        t += length
    # Two heavy mutes to finish.
    note(out, t, A1, 0.25, "mute", 1.0)
    note(out, t + 0.35, A1, 0.25, "mute", 1.0)
    return out


def crust():
    out = np.zeros(int(8.0 * RATE))
    e = 60 / 165 / 2
    t = 0.05
    for root in (C2, C2, Eb2, F2, C2, C2, G2, Fs2):
        for k in range(4):
            chord(out, t + k * e / 2, root, e / 2 * 0.9, "clean", 0.85, (0, 7, 12), strum=0.004)
        t += 2 * e
    return out


VOCALS = Path("/Library/Application Support/Logic/Alchemy Samples/Vocals/Solo Vocals/Sustain/Tom Sustain")


def vocal():
    """Short barked syllables and a held note, like a growled line."""
    takes = [VOCALS / "Solo Tom Ahh" / "Solo Tom Ahh A2.wav", VOCALS / "Solo Tom Mixed" / "Solo Tom Oh F2.wav",
             VOCALS / "Solo Tom Mixed" / "Solo Tom Oh C3.wav", VOCALS / "Solo Tom Ahh" / "Solo Tom Ahh F3.wav"]
    voices = []
    for path in takes:
        data, sr = sf.read(path)
        if data.ndim > 1:
            data = data.mean(axis=1)
        data = resample_poly(data, RATE, sr)
        onset = np.argmax(np.abs(data) > 0.05 * np.abs(data).max())
        voices.append(data[onset:] / np.abs(data).max())
    out = np.zeros(int(7.0 * RATE))
    t = 0.1
    pattern = [(0, 0.35), (1, 0.35), (0, 0.2), (2, 0.6), (1, 0.3), (3, 0.3), (0, 1.6)]
    for take, length in pattern:
        v = voices[take]
        n = min(int(length * RATE), len(v))
        env = np.ones(n)
        a, r = int(0.015 * RATE), int(0.06 * RATE)
        env[:a] = np.linspace(0, 1, a)
        env[n - r:] = np.linspace(1, 0, r)
        start = int(t * RATE)
        out[start:start + n] += v[:n] * env
        t += length + 0.12
    return out


def main():
    folder = Path(sys.argv[1] if len(sys.argv) > 1 else "renders/di")
    folder.mkdir(parents=True, exist_ok=True)
    np.random.seed(7)
    for name, fn in (("death", death), ("black", black), ("sludge", sludge), ("crust", crust), ("vocal", vocal)):
        y = fn()
        y *= 0.5 / np.abs(y).max()  # -6 dBFS peak
        sf.write(folder / f"{name}.wav", y.astype(np.float32), RATE, subtype="PCM_24")
        print(f"wrote {folder / name}.wav ({len(y) / RATE:.1f} s)")


if __name__ == "__main__":
    main()
