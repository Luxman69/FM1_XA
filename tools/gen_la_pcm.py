#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""FM1-LA: the PCM bank, made from scratch (no sampled instruments, nothing taken from any synthesizer).

    tools/gen_la_pcm.py OUT.h [--wav DIR]

Two kinds of sound, as in an LA synthesizer:

  * one-shot attacks (and a few loops), 32 kHz 16-bit: plucks, hammers, breath, bells, a bow, a brass
    blat... each synthesized here (Karplus-Strong strings, modal bars and bells, filtered noise);
  * cyclic waves, 512 points, eight band-limited copies each (one an octave), read like an oscillator.

Python standard library only (the CI has no numpy), and deterministic: the same header every time.
With --wav DIR every one-shot is also written as a WAV, to listen to.
"""
import math
import random
import struct
import sys
from pathlib import Path

SR = 32000
WT_LEN = 512
WT_NMIP = 8
WT_F0 = 55.0           # mip k plays fundamentals up to WT_F0 * 2^k Hz (the last one: everything above)
OUT_SR = 44100.0
TWO_PI = 2.0 * math.pi


def midi_hz(n):
    return 440.0 * 2.0 ** ((n - 69) / 12.0)


# ---------------------------------------------------------------- helpers ---

def normalize(x, peak=0.9):
    m = max(1e-9, max(abs(v) for v in x))
    return [v * peak / m for v in x]


def fade_out(x, ms=6.0):
    n = min(len(x), int(SR * ms / 1000))
    for i in range(n):
        x[len(x) - n + i] *= 1.0 - (i + 1) / n
    return x


def fade_in(x, ms=0.5):
    n = min(len(x), max(1, int(SR * ms / 1000)))
    for i in range(n):
        x[i] *= i / n
    return x


def svf(x, fc, q, mode="bp"):
    """TPT state-variable filter (fixed cutoff), low / band / high pass"""
    g = math.tan(math.pi * min(fc, 0.45 * SR) / SR)
    k = 1.0 / q
    a1 = 1.0 / (1.0 + g * (g + k))
    a2 = g * a1
    a3 = g * a2
    ic1 = ic2 = 0.0
    out = []
    for v0 in x:
        v3 = v0 - ic2
        v1 = a1 * ic1 + a2 * v3
        v2 = ic2 + a2 * ic1 + a3 * v3
        ic1 = 2 * v1 - ic1
        ic2 = 2 * v2 - ic2
        out.append(v2 if mode == "lp" else v1 if mode == "bp" else v0 - k * v1 - v2)
    return out


def onepole_lp(x, fc):
    a = math.exp(-TWO_PI * fc / SR)
    y = 0.0
    out = []
    for v in x:
        y = (1 - a) * v + a * y
        out.append(y)
    return out


def noise(rng, n):
    return [rng.uniform(-1.0, 1.0) for _ in range(n)]


def env_ad(n, att, dec, shape=1.0):
    """attack (s) linear, then exponential decay (s to fall 60 dB)"""
    na = max(1, int(att * SR))
    out = []
    for i in range(n):
        if i < na:
            out.append((i / na) ** shape)
        else:
            out.append(10.0 ** (-3.0 * (i - na) / (dec * SR)))
    return out


def modal(freqs, amps, decays, dur, f0, att=0.001):
    """a sum of decaying sines (bars, bells): freqs as ratios of f0, decays in s to -60 dB"""
    n = int(dur * SR)
    out = [0.0] * n
    na = max(1, int(att * SR))
    for r, a, d in zip(freqs, amps, decays):
        f = f0 * r
        if f >= 0.45 * SR:
            continue
        w = TWO_PI * f / SR
        k = 10.0 ** (-3.0 / (d * SR))
        g = a
        for i in range(n):
            out[i] += g * math.sin(w * i) * (min(1.0, i / na))
            g *= k
    return out


def karplus(rng, f0, dur, bright=0.5, damp=0.996, pick=0.0, excite=None):
    """Karplus-Strong string: a noise burst round a delay line with a low-pass in the loop"""
    n = int(dur * SR)
    period = SR / f0
    L = int(period)
    frac = period - L
    buf = excite[:L] if excite else noise(rng, L)
    if bright < 1.0:                                   # a darker pluck: the burst low-passed first
        buf = onepole_lp(buf + buf, 500 + bright * 9000)[L:]
    if pick > 0:                                       # plucked away from the end: a comb on the burst
        d = max(1, int(pick * L))
        buf = [buf[i] - buf[i - d] * 0.9 if i >= d else buf[i] for i in range(L)]
    m = sum(buf) / L
    buf = [v - m for v in buf]
    out = []
    idx = 0
    prev = 0.0
    for i in range(n):
        a = buf[idx]
        b = buf[(idx + 1) % L]
        y = a + (b - a) * frac                          # fractional delay (linear)
        nv = damp * 0.5 * (y + prev)
        prev = y
        buf[idx] = nv
        idx = (idx + 1) % L
        out.append(y)
    return out


def blsaw(f0, n, rolloff=1.0, phase=0.0):
    """band-limited sawtooth (additive), harmonics up to 0.45 SR"""
    out = [0.0] * n
    H = int(0.45 * SR / f0)
    for h in range(1, H + 1):
        w = TWO_PI * f0 * h / SR
        a = (1.0 / h) ** rolloff
        for i in range(n):
            out[i] += a * math.sin(w * i + phase * h)
    return out


# ------------------------------------------------------------- one-shots ---
# (name, root key, loop?) and a maker each; a loop plays from ls to the end, again and again

def mk_breath(rng):
    n = int(0.40 * SR)
    x = svf(noise(rng, n), 1300, 1.2, "bp")
    e = env_ad(n, 0.035, 0.45, 0.6)
    return [a * b for a, b in zip(x, e)]


def mk_chiff(rng):
    f0 = midi_hz(60)
    n = int(0.12 * SR)
    nz = svf(noise(rng, n), f0 * 3, 4.0, "bp")
    t = [math.sin(TWO_PI * f0 * i / SR) + 0.4 * math.sin(TWO_PI * 2 * f0 * i / SR) for i in range(n)]
    en = env_ad(n, 0.004, 0.05)
    et = env_ad(n, 0.010, 0.25)
    return [2.5 * a * b + 0.6 * c * d for a, b, c, d in zip(nz, en, t, et)]


def mk_pluck(rng):
    return karplus(rng, midi_hz(60), 0.5, bright=0.9, damp=0.997, pick=0.13)


def mk_nylon(rng):
    return karplus(rng, midi_hz(60), 0.6, bright=0.25, damp=0.998, pick=0.2)


def mk_slap(rng):
    f0 = midi_hz(36)
    x = karplus(rng, f0, 0.4, bright=1.0, damp=0.998, pick=0.05)
    n = len(x)
    click = svf(noise(rng, n), 2500, 2.0, "bp")
    e = env_ad(n, 0.0005, 0.03)
    return [a + 1.5 * b * c for a, b, c in zip(x, click, e)]


def mk_marimba(rng):
    return modal([1, 3.93, 9.2, 0.5], [1, 0.35, 0.12, 0.05], [0.5, 0.15, 0.05, 0.3], 0.5, midi_hz(60))


def mk_vibes(rng):
    return modal([1, 4.0, 10.1], [1, 0.25, 0.08], [1.8, 0.5, 0.15], 0.7, midi_hz(72))


def mk_bell(rng):
    r = [0.56, 0.92, 1.19, 1.70, 2.00, 2.74, 3.00, 3.76, 4.07]
    a = [1.0, 0.67, 1.0, 1.8, 2.67, 1.67, 1.46, 1.33, 1.33]
    d = [1.6, 1.2, 0.9, 0.75, 0.6, 0.5, 0.45, 0.35, 0.3]
    return modal(r, a, d, 0.8, midi_hz(72) / 0.56 * 0.5)


def mk_glass(rng):
    return modal([1, 2.32, 4.25, 6.63, 9.38], [1, 0.6, 0.35, 0.2, 0.1], [1.0, 0.6, 0.4, 0.25, 0.15], 0.5,
                 midi_hz(84))


def mk_hammer(rng):
    f0 = midi_hz(60)
    n = int(0.5 * SR)
    out = [0.0] * n
    B = 0.0004                                         # string stiffness: the partials a little sharp
    for h in range(1, 28):
        f = f0 * h * math.sqrt(1 + B * h * h)
        if f > 0.45 * SR:
            break
        a = (1.0 / h) * (0.6 + 0.4 * math.sin(math.pi * h * 0.12))
        dec = 1.2 / (1 + 0.25 * h)
        w = TWO_PI * f / SR
        k = 10.0 ** (-3.0 / (dec * SR))
        g = a
        det = 1 + 0.0007 * rng.uniform(-1, 1)          # two strings, slightly apart: a slow shimmer
        for i in range(n):
            out[i] += g * (math.sin(w * i) + 0.6 * math.sin(w * det * i))
            g *= k
    th = svf(noise(rng, n), 900, 0.8, "lp")
    e = env_ad(n, 0.0007, 0.04)
    return fade_in([a + 0.6 * b * c for a, b, c in zip(out, th, e)])


def mk_tine(rng):
    f0 = midi_hz(60)
    n = int(0.6 * SR)
    out = []
    for i in range(n):
        t = i / SR
        out.append(math.sin(TWO_PI * f0 * t) * math.exp(-t * 1.6)
                   + 0.18 * math.sin(TWO_PI * 2 * f0 * t) * math.exp(-t * 3)
                   + 0.55 * math.sin(TWO_PI * 7.03 * f0 * t + 0.5) * math.exp(-t * 45)
                   + 0.2 * math.sin(TWO_PI * 13.7 * f0 * t) * math.exp(-t * 80))
    return fade_in(out)


def mk_bow(rng):
    f0 = midi_hz(57)
    n = int(0.35 * SR)
    s = blsaw(f0, n, 1.0)
    nz = svf(noise(rng, n), 3000, 0.7, "bp")
    out = []
    for i in range(n):
        t = i / SR
        e = min(1.0, t / 0.06)
        scr = math.exp(-t * 18)
        out.append(s[i] * e * (1 + 0.3 * nz[i] * scr) + 0.8 * nz[i] * scr)
    return out


def mk_blat(rng):
    f0 = midi_hz(60)
    n = int(0.30 * SR)
    out = [0.0] * n
    H = int(0.45 * SR / f0)
    for h in range(1, H + 1):
        w = TWO_PI * f0 * h / SR
        for i in range(n):
            t = i / SR
            bright = min(1.0, t / 0.05)                 # the harmonics open over 50 ms, as a lip buzz
            out[i] += (1.0 / h) * math.sin(w * i) * (bright ** (0.25 * h))
    e = env_ad(n, 0.012, 0.6)
    return [a * b for a, b in zip(out, e)]


def mk_metal(rng):
    n = int(0.45 * SR)
    m = modal([1, 1.41, 1.73, 2.31, 2.9, 3.73], [1, 0.8, 0.7, 0.5, 0.4, 0.3], [0.5, 0.4, 0.35, 0.3, 0.25, 0.2],
              0.45, midi_hz(60) * 2)
    nz = svf(noise(rng, n), 5000, 1.5, "bp")
    e = env_ad(n, 0.0005, 0.12)
    return [a + 0.7 * b * c for a, b, c in zip(m, nz, e)]


def mk_thump(rng):
    n = int(0.3 * SR)
    out = []
    ph = 0.0
    for i in range(n):
        t = i / SR
        f = 45 + 90 * math.exp(-t * 30)
        ph += TWO_PI * f / SR
        out.append(math.sin(ph) * math.exp(-t * 9))
    return fade_in(out)


def mk_click(rng):
    n = int(0.012 * SR)
    x = svf(noise(rng, n), 3500, 1.5, "bp")
    return [v * math.exp(-i / (0.0015 * SR)) for i, v in enumerate(x)]


def mk_kalimba(rng):
    return modal([1, 5.4, 10.9, 2.0], [1, 0.3, 0.1, 0.08], [0.9, 0.12, 0.05, 0.4], 0.5, midi_hz(72))


def mk_koto(rng):
    x = karplus(rng, midi_hz(60), 0.6, bright=0.7, damp=0.9975, pick=0.08)
    n = len(x)
    c = svf(noise(rng, n), 4000, 2.0, "bp")
    e = env_ad(n, 0.0005, 0.02)
    return [a + 0.8 * b * d for a, b, d in zip(x, c, e)]


def mk_steam(rng):
    """a loop: filtered noise made periodic (filtered twice round, the second time kept)"""
    L = 8192
    base = noise(rng, L)
    x = svf(base + base, 4500, 0.9, "bp")[L:]
    return x


def mk_noise(rng):
    return noise(rng, 8192)


def mk_airloop(rng):
    L = 8192
    base = noise(rng, L)
    return svf(base + base, 900, 1.6, "bp")[L:]


def mk_vox(rng):
    """a sung "ah": a glottal pulse train through three formants; ends in a loop of whole periods"""
    f0 = midi_hz(57)
    period = SR / f0
    n = int(0.4 * SR)
    src = []
    ph = 0.0
    for i in range(n):
        ph += f0 / SR
        if ph >= 1.0:
            ph -= 1.0
        src.append((1.0 - ph) ** 3 - 0.25)              # a soft glottal pulse
    x = [0.0] * n
    for fc, q, g in [(700, 8, 1.0), (1220, 10, 0.6), (2600, 14, 0.3)]:
        y = svf(src, fc, q, "bp")
        x = [a + g * b for a, b in zip(x, y)]
    e = env_ad(n, 0.06, 100.0)
    return [a * b for a, b in zip(x, e)], int(round(period * 20))   # loop: the last 20 periods


ONESHOTS = [
    # name, root, maker, loop
    ("Breath", 60, mk_breath, False),
    ("Chiff", 60, mk_chiff, False),
    ("Pluck", 60, mk_pluck, False),
    ("Nylon", 60, mk_nylon, False),
    ("Slap", 36, mk_slap, False),
    ("Marimba", 60, mk_marimba, False),
    ("Vibes", 72, mk_vibes, False),
    ("Bell", 72, mk_bell, False),
    ("Glass", 84, mk_glass, False),
    ("Hammer", 60, mk_hammer, False),
    ("Tine", 60, mk_tine, False),
    ("Bow", 57, mk_bow, False),
    ("Blat", 60, mk_blat, False),
    ("Metal", 60, mk_metal, False),
    ("Thump", 36, mk_thump, False),
    ("Click", 60, mk_click, False),
    ("Kalimba", 72, mk_kalimba, False),
    ("Koto", 60, mk_koto, False),
    ("Vox Ah", 57, mk_vox, True),
    ("Steam", 60, mk_steam, True),
    ("Noise", 60, mk_noise, True),
    ("Air", 60, mk_airloop, True),
]

# ------------------------------------------------------------ cyclic waves ---
# each: harmonic amplitudes (and phases) as a function of the harmonic number


def formant_gain(f, formants):
    return sum(g / (1 + ((f - fc) / bw) ** 2) for fc, bw, g in formants)


WAVES = [
    ("Saw", lambda h: 1.0 / h),
    ("Square", lambda h: 1.0 / h if h % 2 else 0.0),
    ("Hollow", lambda h: [1.0, 0.25, 0.12, 0.05, 0.03][h - 1] if h <= 5 else 0.0),
    ("Organ", lambda h: {1: 1.0, 2: 0.8, 3: 0.6, 4: 0.5, 6: 0.35, 8: 0.3, 10: 0.12, 12: 0.1, 16: 0.08}.get(h, 0.0)),
    ("Spectrum", lambda h: (1.0 / h) * (1.0 + 3.0 * math.exp(-((h - 9) / 2.5) ** 2))),
    ("Digital", lambda h: (1.0 / math.sqrt(h)) * (1.0 if h in (1, 2, 3, 5, 8, 13, 21, 34, 55, 89) else 0.08)),
    ("Glassy", lambda h: 1.0 / math.sqrt(h) if int(math.isqrt(h)) ** 2 == h else 0.0),
    ("Reed", lambda h: (1.0 / h) * (1.4 if h % 2 else 0.5) * (1.0 if h < 12 else 12.0 / h)),
    ("Vox", lambda h: formant_gain(h * 130.0, [(700, 110, 1.0), (1220, 120, 0.5), (2600, 200, 0.25)])),
    ("Ooh", lambda h: formant_gain(h * 130.0, [(320, 80, 1.0), (800, 100, 0.4), (2300, 200, 0.12)])),
    ("Pulse25", lambda h: abs(math.sin(math.pi * h * 0.25)) / h),
    ("Bright", lambda h: 1.0 / (h ** 0.6)),
]


def make_wave(fn):
    sintab = [math.sin(TWO_PI * i / WT_LEN) for i in range(WT_LEN)]
    rng = random.Random(7)
    phases = [0] + [rng.randrange(WT_LEN) if True else 0 for _ in range(WT_LEN // 2)]
    amps = [0.0] + [fn(h) for h in range(1, WT_LEN // 2)]
    mips = []
    for k in range(WT_NMIP):
        fmax = WT_F0 * 2 ** k                       # the highest fundamental this copy plays
        H = min(WT_LEN // 2 - 1, int(20000.0 / fmax)) if k < WT_NMIP - 1 else 3
        H = max(1, H)
        x = [0.0] * WT_LEN
        for h in range(1, H + 1):
            a = amps[h]
            if a == 0.0:
                continue
            if h > 0.75 * H:                        # the top quarter rolled off: no hard edge
                a *= 0.5 * (1 + math.cos(math.pi * (h - 0.75 * H) / (0.25 * H)))
            p = phases[h] if fn is not WAVES[0][1] and fn is not WAVES[1][1] else 0
            for i in range(WT_LEN):
                x[i] += a * sintab[(h * i + p) % WT_LEN]
        mips.append(x)
    peak = max(max(abs(v) for v in m) for m in mips)
    return [[v * 0.9 / peak for v in m] for m in mips]


# ----------------------------------------------------------------- output ---

def q16(v):
    return max(-32768, min(32767, int(round(v * 32767))))


# 8-bit mu-law (mu = 255): the bank's points, decoded on the device by a 256-entry table (LA_ULAW)
MU = 255.0


def mu_enc(v):
    v = max(-1.0, min(1.0, v))
    y = math.copysign(math.log1p(MU * abs(v)) / math.log1p(MU), v)
    return max(-127, min(127, int(round(y * 127))))


def mu_dec(c):
    y = c / 127.0
    return math.copysign(((1 + MU) ** abs(y) - 1) / MU, y)


def write_wav(path, x):
    with open(path, "wb") as f:
        d = b"".join(struct.pack("<h", q16(v)) for v in x)
        f.write(b"RIFF" + struct.pack("<I", 36 + len(d)) + b"WAVEfmt " +
                struct.pack("<IHHIIHH", 16, 1, 1, SR, SR * 2, 2, 16) + b"data" + struct.pack("<I", len(d)) + d)


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    out = Path(sys.argv[1])
    wavdir = Path(sys.argv[sys.argv.index("--wav") + 1]) if "--wav" in sys.argv else None
    rng = random.Random(1987)
    data = []
    smp = []
    for name, root, mk, loop in ONESHOTS:
        r = mk(rng)
        ls_back = 0
        if isinstance(r, tuple):
            r, ls_back = r
        x = normalize(r)
        if not loop:
            x = fade_out(x)
            ls = le = 0
        else:
            le = len(x)
            ls = le - ls_back if ls_back else 0
        smp.append((len(data), len(x), ls, le, root, name))
        codes = [mu_enc(v) for v in x]
        data.extend(codes)
        if wavdir:
            wavdir.mkdir(parents=True, exist_ok=True)
            write_wav(wavdir / f"{len(smp) - 1:02d}_{name.replace(' ', '_')}.wav", [mu_dec(c) for c in codes])
    waves = [make_wave(fn) for _, fn in WAVES]

    w = [f"/* Generated by tools/gen_la_pcm.py: do not edit. FM1-LA's PCM bank, synthesized from scratch. */",
         "#pragma once", "#include <stdint.h>", "",
         "/* the points are 8-bit mu-law codes: LA_ULAW[(uint8_t)code] is the level, full scale 32767 */",
         f"#define LA_PCM_SR {SR}.0f",
         f"#define LA_NSMP {len(smp)}",
         f"#define LA_WT_LEN {WT_LEN}",
         f"#define LA_WT_NMIP {WT_NMIP}",
         f"#define LA_WT_F0 {WT_F0}f",
         f"#define LA_NWT {len(waves)}", "",
         "typedef struct { uint32_t off, len, ls, le; uint8_t root; } la_smp_t;   /* le 0: a one-shot */", ""]
    w.append("static const la_smp_t LA_SMP[LA_NSMP] = {")
    for off, n, ls, le, root, name in smp:
        w.append(f"    {{{off}u, {n}u, {ls}u, {le}u, {root}}},   /* {name} */")
    w.append("};")
    w.append("static const char *const LA_SMP_NAME[LA_NSMP] = {" +
             ", ".join(f'"{s[5]}"' for s in smp) + "};")
    w.append("static const char *const LA_WT_NAME[LA_NWT] = {" +
             ", ".join(f'"{n}"' for n, _ in WAVES) + "};")
    w.append("static const int16_t LA_ULAW[256] = {   /* a code (as uint8_t) -> its level */")
    for i in range(0, 256, 16):
        w.append("    " + ",".join(str(q16(mu_dec(c - 256 if c > 127 else c))) for c in range(i, i + 16)) + ",")
    w.append("};")
    w.append(f"static const int8_t LA_PCM[{len(data) + 2}] = {{")
    data += [0, 0]                                     # a guard pair: the interpolation may read one past
    for i in range(0, len(data), 20):
        w.append("    " + ",".join(str(v) for v in data[i:i + 20]) + ",")
    w.append("};")
    w.append("static const int8_t LA_WT[LA_NWT][LA_WT_NMIP][LA_WT_LEN + 1] = {   /* mu-law, as LA_PCM */")
    for name, mips in zip([n for n, _ in WAVES], waves):
        w.append(f"  {{ /* {name} */")
        for m in mips:
            v = [mu_enc(a) for a in m] + [mu_enc(m[0])]      # the first point again at the end: no wrap in the read
            w.append("    {" + ",".join(str(a) for a in v) + "},")
        w.append("  },")
    w.append("};")
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text("\n".join(w) + "\n")
    tot = 512 + len(data) + len(waves) * WT_NMIP * (WT_LEN + 1)
    print(f"gen_la_pcm: {len(smp)} samples ({len(data)} points), {len(waves)} waves, {tot} bytes -> {out}")


if __name__ == "__main__":
    main()
