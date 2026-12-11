#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""FM1-XA: listen to the digital section's waves (XA_WAVES in gen_la_pcm.py) before they go in the firmware.

    tools/xa_waves_demo.py OUT.wav

Each wave plays a short phrase (a low note, a high note, a three-note chord) with a soft attack and release,
a little detuned chorus on the chord. 44.1 kHz mono 16-bit. Python standard library only."""
import math
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import gen_la_pcm as G  # noqa: E402

SR = 44100


def play(mips, note, dur, detune=0.0):
    f = 440.0 * 2 ** ((note - 69) / 12) * 2 ** (detune / 1200)
    k = 0
    while k < G.WT_NMIP - 1 and f > G.WT_F0 * 2 ** k:
        k += 1
    w, n, out, ph = mips[k], int(dur * SR), [], 0.0
    inc = f * G.WT_LEN / SR
    for i in range(n):
        t = i / SR
        env = min(1.0, t / 0.02) * min(1.0, (dur - t) / 0.15)
        j = int(ph)
        a, b = w[j % G.WT_LEN], w[(j + 1) % G.WT_LEN]
        out.append((a + (b - a) * (ph - j)) * env)
        ph = (ph + inc) % G.WT_LEN
    return out


def mix(*xs):
    n = max(len(x) for x in xs)
    return [sum(x[i] for x in xs if i < len(x)) / len(xs) ** 0.7 for i in range(n)]


def main():
    out = []
    for name, fn in G.XA_WAVES:
        m = G.make_wave(fn)
        out += play(m, 45, 0.6) + play(m, 69, 0.6)
        out += mix(*[play(m, n, 1.2, d) for n in (57, 60, 64) for d in (-6, 6)])
        out += [0.0] * int(0.25 * SR)
        print(name)
    data = b"".join(struct.pack("<h", int(max(-1, min(1, v * 0.8)) * 32767)) for v in out)
    with open(sys.argv[1], "wb") as f:
        f.write(b"RIFF" + struct.pack("<I", 36 + len(data)) + b"WAVEfmt " +
                struct.pack("<IHHIIHH", 16, 1, 1, SR, SR * 2, 2, 16) + b"data" + struct.pack("<I", len(data)) + data)


if __name__ == "__main__":
    main()
