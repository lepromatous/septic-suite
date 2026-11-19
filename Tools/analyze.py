#!/usr/bin/env python3
"""Compares renders objectively: levels, dynamics, a loudness-matched
1/3-octave spectrum against a reference, and spectrograms.

    python3 Tools/analyze.py --ref renders/ref/death-nameless.wav renders/v1/death-*.wav --plot out.png

Band levels are relative to each file's own overall level, so two tones at
different volumes compare on shape alone. Deviation is the RMS difference in
dB across 60 Hz-10 kHz, weighted towards where guitars live.
"""
import argparse
from pathlib import Path

import numpy as np
import soundfile as sf
from scipy.signal import welch, butter, sosfilt

CENTRES = np.array([31.5, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600,
                    2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 16000])


def load(path):
    y, sr = sf.read(path)
    if y.ndim > 1:
        y = y.mean(axis=1)
    return y, sr


def active(y, sr):
    """Samples within 30 dB of the loudest 50 ms frame: the playing, not the silence."""
    hop = int(0.05 * sr)
    frames = [y[i:i + hop] for i in range(0, len(y) - hop, hop)]
    rms = np.array([np.sqrt(np.mean(f ** 2)) + 1e-12 for f in frames])
    keep = rms > rms.max() * 10 ** (-30 / 20)
    return np.concatenate([f for f, k in zip(frames, keep) if k]), rms


def bands(y, sr):
    f, p = welch(y, sr, nperseg=16384)
    out = []
    for c in CENTRES:
        lo, hi = c / 2 ** (1 / 6), c * 2 ** (1 / 6)
        m = (f >= lo) & (f < hi)
        out.append(10 * np.log10(p[m].sum() + 1e-20))
    out = np.array(out)
    return out - 10 * np.log10(np.sum(10 ** (out / 10)))


def metrics(path):
    y, sr = load(path)
    a, frame_rms = active(y, sr)
    rms = np.sqrt(np.mean(a ** 2))
    peak = np.abs(y).max()
    b = bands(a, sr)
    f, p = welch(a, sr, nperseg=8192)

    def energy(lo, hi):
        m = (f >= lo) & (f < hi)
        return p[m].sum()

    total = energy(20, 20000)
    sos = butter(4, [2000, 6000], "bandpass", fs=sr, output="sos")
    # Fizz: how spiky the upper mids are in time. Smooth, saturated amps
    # are dense; buzzy, ill-filtered ones are crackly (high crest).
    hm = sosfilt(sos, a)
    return {
        "file": Path(path).name,
        "rms_db": 20 * np.log10(rms + 1e-12),
        "peak_db": 20 * np.log10(peak + 1e-12),
        "crest_db": 20 * np.log10(peak / (rms + 1e-12)),
        "sub<80": 10 * np.log10(energy(20, 80) / total),
        "low80-250": 10 * np.log10(energy(80, 250) / total),
        "mid250-1k": 10 * np.log10(energy(250, 1000) / total),
        "hmid1-4k": 10 * np.log10(energy(1000, 4000) / total),
        "pres4-8k": 10 * np.log10(energy(4000, 8000) / total),
        "fizz>8k": 10 * np.log10(energy(8000, 20000) / total),
        "centroid": float(np.sum(f * p) / np.sum(p)),
        "fizz_crest": 20 * np.log10(np.abs(hm).max() / (np.sqrt(np.mean(hm ** 2)) + 1e-12)),
        "bands": b,
        "y": y,
        "sr": sr,
    }


WEIGHT = np.where((CENTRES >= 60) & (CENTRES <= 10000), 1.0, 0.0)


def deviation(b, ref):
    d = (b - ref) * WEIGHT
    return np.sqrt(np.sum(d ** 2) / WEIGHT.sum())


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("files", nargs="+")
    ap.add_argument("--ref")
    ap.add_argument("--plot")
    args = ap.parse_args()

    ref = metrics(args.ref) if args.ref else None
    rows = ([ref] if ref else []) + [metrics(f) for f in args.files]
    keys = ["rms_db", "peak_db", "crest_db", "sub<80", "low80-250", "mid250-1k", "hmid1-4k", "pres4-8k", "fizz>8k",
            "centroid", "fizz_crest"]
    print(f"{'file':34s}" + "".join(f"{k:>11s}" for k in keys) + ("   dev" if ref else ""))
    for r in rows:
        line = f"{r['file'][:34]:34s}" + "".join(f"{r[k]:11.1f}" for k in keys)
        if ref:
            line += f"{deviation(r['bands'], ref['bands']):6.1f}"
        print(line)
    if ref:
        print("\nband diffs vs ref (dB), 1/3 octave:")
        print(f"{'':20s}" + "".join(f"{int(c) if c >= 100 else c:>6}" for c in CENTRES[3:26]))
        for r in rows[1:]:
            print(f"{r['file'][:20]:20s}" + "".join(f"{d:6.1f}" for d in (r['bands'] - ref['bands'])[3:26]))

    if args.plot:
        import matplotlib
        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
        n = len(rows)
        fig, axes = plt.subplots(n + 1, 1, figsize=(12, 2.6 * (n + 1)))
        ax = axes[0]
        for r in rows:
            ax.semilogx(CENTRES, r["bands"], marker="o", ms=3, label=r["file"], lw=2.5 if r is ref else 1.2)
        ax.set_xlim(30, 16000)
        ax.grid(True, which="both", alpha=0.3)
        ax.legend(fontsize=7)
        ax.set_title("Loudness-matched 1/3-octave spectrum")
        for ax, r in zip(axes[1:], rows):
            ax.specgram(r["y"], NFFT=2048, Fs=r["sr"], noverlap=1536, cmap="magma", vmin=-130, vmax=-20)
            ax.set_ylim(0, 12000)
            ax.set_title(r["file"], fontsize=9)
        fig.tight_layout()
        fig.savefig(args.plot, dpi=80)
        print("wrote", args.plot)


if __name__ == "__main__":
    main()
