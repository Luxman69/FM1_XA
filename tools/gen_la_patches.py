#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""FM1-LA: the 128 patches (16 families of 8), written here in readable Python, out as a C header.

    tools/gen_la_patches.py OUT.h

All the patches and their names are original to FM1-LA. The structure follows la_types.h; the
sample and wave names are tools/gen_la_pcm.py's.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import gen_la_pcm as pcm  # noqa: E402

SMP = {n: i for i, (n, *_r) in enumerate(pcm.ONESHOTS)}
WAV = {n: i for i, (n, _f) in enumerate(pcm.WAVES)}
SRC = {"saw": 0, "sqr": 1, "pcm": 2, "wave": 3}
STRUCT = {1: "SS", 2: "SS", 3: "PS", 4: "PS", 5: "SP", 6: "PP", 7: "PP"}


# ---------------------------------------------------------------- builders ---

def E(a=1, d=0, s=100, r=40, l0=0, l1=100, t3=0, l3=None, end=0, d2=0, l2=None):
    """envelope: L0 -a-> L1 -d-> L2 (default the sustain) -d2-> L3 -t3-> SUS; release r -> END"""
    l2 = s if l2 is None else l2
    l3 = s if l3 is None else l3
    return {"t": [a, d, d2, t3, r], "l": [l0, l1, l2, l3, s, end]}


FLAT = E(1, 0, 100, 1, l0=100)


def part(src, idx=0, coarse=0, fine=0, keyf=100, pw=50, pwm=0, cut=100, res=0, fenv=0, fkey=50, fvel=20,
         flfo=0, lvl=100, avel=40, alfo=0, penv=1, vib=1, tvf=None, tva=None):
    if src == "pcm":
        idx = SMP[idx]
    elif src == "wave":
        idx = WAV[idx]
    return dict(src=SRC[src], idx=idx, coarse=coarse, fine=fine, keyf=keyf, pw=pw, pwm=pwm, cut=cut, res=res,
                fenv=fenv, fkey=fkey, fvel=fvel, flfo=flfo, lvl=lvl, avel=avel, alfo=alfo, penv=penv, vib=vib,
                tvf=tvf or FLAT, tva=tva or E())


def saw(**k): return part("saw", **k)
def sqr(**k): return part("sqr", **k)
def smp(name, **k): return part("pcm", name, **k)
def wav(name, **k): return part("wave", name, **k)
def off(kind="saw"): return part(kind if kind in ("saw", "sqr") else kind, "Click" if kind == "pcm" else 0, lvl=0)


def tone(st, p1, p2, pe=(0, 0, 0, 0, 0, 0, 0), lfo1=(80, 60, 20), lfo2=40):
    """pe: (L0, T1, L1, T2, L2, T3, L3), levels in 10 cents"""
    kinds = "".join("P" if p["src"] >= 2 else "S" for p in (p1, p2))
    assert kinds == STRUCT[st], f"structure {st} wants {STRUCT[st]}, got {kinds}"
    return dict(st=st, pe=pe, lfo1=lfo1, lfo2=lfo2, p=[p1, p2])


PATCHES = []
FAMILIES = []


def family(name):
    FAMILIES.append(name)


def patch(name, up, lo=None, mode=None, split=60, ushift=0, lshift=0, detune=6, bal=50, chorus=40, reverb=40,
          level=80, spread=30):
    assert len(name) <= 15, name
    if mode is None:
        mode = 1 if lo else 0
    PATCHES.append(dict(name=name, mode=mode, split=split, ushift=ushift, lshift=lshift, detune=detune, bal=bal,
                        chorus=chorus, reverb=reverb, level=level, spread=spread, up=up, lo=lo or up))


# common tones ------------------------------------------------------------

def pad_tone(wave="Saw", atk=62, rel=70, cut=52, fenv=18, res=12, pcm_attack=None, coarse=0, fine=0, lfo2=35,
             pwm=0, alfo=0):
    sus = saw(coarse=coarse, fine=fine, cut=cut, res=res, fenv=fenv, fkey=40, pwm=pwm,
              tvf=E(atk + 4, 70, 40, rel, l0=0), tva=E(atk, 0, 100, rel), alfo=alfo)
    if wave == "Square":
        sus = sqr(coarse=coarse, fine=fine, pw=45, pwm=pwm or 40, cut=cut, res=res, fenv=fenv, fkey=40,
                  tvf=E(atk + 4, 70, 40, rel), tva=E(atk, 0, 100, rel), alfo=alfo)
    if pcm_attack:
        return tone(3, smp(pcm_attack, lvl=55, coarse=coarse, tva=E(1, 50, 0, 40)), sus, lfo2=lfo2)
    return tone(1, sus, saw(coarse=coarse, fine=-fine - 7, cut=cut - 4, res=res, fenv=fenv, fkey=40, lvl=80,
                            tvf=E(atk + 6, 70, 40, rel), tva=E(atk + 2, 0, 100, rel)), lfo2=lfo2)


def wave_tone(w1, w2=None, atk=40, rel=62, attack=None, lvl2=80, fine2=7, coarse2=0, alfo=0, lfo2=40,
              lfo1=(80, 60, 20)):
    p1 = wav(w1, tva=E(atk, 0, 100, rel), alfo=alfo)
    if attack:
        return tone(6, smp(attack, lvl=70, tva=E(1, 50, 0, 40)), p1, lfo2=lfo2, lfo1=lfo1)
    return tone(6, p1, wav(w2 or w1, fine=fine2, coarse=coarse2, lvl=lvl2, tva=E(atk + 3, 0, 100, rel),
                           alfo=alfo), lfo2=lfo2, lfo1=lfo1)


def pluck_tone(sample, sus_wave="saw", cut=60, dec=66, rel=48, lvl2=60, fenv=30, res=10):
    s = (saw if sus_wave == "saw" else sqr)(cut=cut, res=res, fenv=fenv, fkey=60, lvl=lvl2,
                                            tvf=E(1, dec - 4, 0, rel), tva=E(1, dec, 0, rel))
    return tone(3, smp(sample, lvl=90, tva=E(1, 0, 100, rel)), s, lfo1=(80, 70, 10))


def brass_tone(cut=50, fenv=40, atk=38, rel=50, res=8, blat=True, coarse=0, fine=4):
    s1 = saw(coarse=coarse, cut=cut, res=res, fenv=fenv, fkey=50, fvel=50,
             tvf=E(atk + 6, 60, 55, rel), tva=E(atk, 0, 100, rel))
    if blat:
        return tone(3, smp("Blat", coarse=coarse, lvl=55, tva=E(1, 50, 0, 40)), s1,
                    pe=(-8, 40, 0, 0, 0, 0, 0), lfo1=(82, 62, 22))
    return tone(1, s1, saw(coarse=coarse, fine=fine, cut=cut, res=res, fenv=fenv, fvel=50, lvl=80,
                           tvf=E(atk + 8, 60, 55, rel), tva=E(atk + 2, 0, 100, rel)),
                pe=(-8, 40, 0, 0, 0, 0, 0), lfo1=(82, 62, 22))


def bell_ring(r2=7, fine2=0, dec=70, rel=60, cut1=100, lvl=100):
    """a digital bell: two synth partials, the second ring-modulated by the first"""
    p1 = sqr(pw=50, cut=cut1, lvl=40, tva=E(1, dec - 6, 0, rel))
    p2 = sqr(coarse=r2, fine=fine2, pw=50, cut=100, lvl=lvl, tva=E(1, dec, 0, rel))
    return tone(2, p1, p2, lfo1=(80, 70, 6))


def bass_tone(sample=None, cut=40, fenv=40, res=20, dec=60, sus=60, wave="saw", rel=35):
    s = (saw if wave == "saw" else sqr)(cut=cut, res=res, fenv=fenv, fkey=30, fvel=40,
                                        tvf=E(1, dec, 0, rel), tva=E(1, dec + 6, sus, rel))
    if sample:
        return tone(3, smp(sample, lvl=80, tva=E(1, 0, 100, rel)), s, lfo1=(80, 80, 0))
    return tone(1, s, sqr(coarse=-12, cut=cut, lvl=55, tva=E(1, dec + 6, sus, rel)), lfo1=(80, 80, 0))


def organ_tone(w="Organ", w2=None, perc=None, vib=30, rel=36, coarse2=12, lvl2=50):
    p1 = wav(w, tva=E(1, 0, 100, rel))
    if perc:
        return tone(6, p1, wav(perc, coarse=coarse2, lvl=lvl2, tva=E(1, 58, 0, rel)), lfo1=(84, 1, vib))
    return tone(6, p1, wav(w2 or "Hollow", coarse=coarse2, lvl=lvl2, tva=E(1, 0, 100, rel)), lfo1=(84, 1, vib))


def wind_tone(sample="Breath", w="Hollow", atk=46, rel=48, vib=(82, 64, 26), noise=40):
    return tone(6, smp(sample, lvl=noise, tva=E(1, 0, 100, rel)), wav(w, tva=E(atk, 0, 100, rel)), lfo1=vib)


# ---------------------------------------------------------------- the bank ---

family("Pads")
patch("Glass Horizon", wave_tone("Glassy", attack="Glass", atk=58, rel=70),
      pad_tone(atk=64, rel=72, cut=58), detune=7, chorus=70, reverb=60)
patch("Velvet Dusk", pad_tone(atk=66, rel=72, cut=48, fenv=22), pad_tone("Square", atk=68, rel=72, cut=50),
      detune=9, chorus=60, reverb=55)
patch("Silver Mist", pad_tone(pcm_attack="Chiff", atk=60, cut=60, res=20, fenv=20),
      wave_tone("Spectrum", atk=66, rel=72), detune=6, chorus=70, reverb=65)
patch("Nocturne", pad_tone(atk=68, rel=74, cut=44, fenv=16, alfo=10, lfo2=30),
      wave_tone("Ooh", atk=70, rel=74), bal=55, detune=5, chorus=60, reverb=70)
patch("Warm Analog", pad_tone(atk=58, rel=66, cut=50, fenv=25, res=18),
      pad_tone(atk=60, rel=66, cut=46, coarse=-12), bal=60, detune=8, chorus=55, reverb=40)
patch("Halo Sweep", pad_tone(atk=66, rel=72, cut=40, fenv=40, res=45, lfo2=20),
      wave_tone("Bright", atk=68, rel=72, lvl2=60), detune=7, chorus=65, reverb=65)
patch("Dream Strata", wave_tone("Vox", "Spectrum", atk=64, rel=72, fine2=9),
      pad_tone(pcm_attack="Bell", atk=62, rel=72, cut=56), detune=5, chorus=75, reverb=70)
patch("PWM Haze", pad_tone("Square", atk=60, rel=68, cut=56, pwm=70, lfo2=38),
      pad_tone("Square", atk=62, rel=68, cut=52, pwm=60, lfo2=44, coarse=-12), detune=6, chorus=60, reverb=50)

family("Strings")
STR = lambda atk=56, rel=62, cut=60: tone(3, smp("Bow", lvl=45, tva=E(1, 50, 0, 40)),
                                          saw(cut=cut, res=6, fenv=12, fkey=60, fvel=30, tvf=E(atk, 60, 70, rel),
                                              tva=E(atk, 0, 100, rel)), lfo1=(84, 64, 24))
patch("LA Strings", STR(), pad_tone(atk=58, rel=62, cut=58, fenv=10), detune=8, chorus=65, reverb=55)
patch("Chamber Bows", STR(50, 56, 64), STR(52, 56, 58), lshift=-12, detune=4, chorus=40, reverb=60)
patch("Slow Strings", STR(66, 70, 56), pad_tone(atk=68, rel=70, cut=54), detune=9, chorus=70, reverb=65)
patch("Pizz Garden", pluck_tone("Pluck", cut=56, dec=58, rel=40, lvl2=50), pluck_tone("Nylon", dec=56, rel=40),
      detune=4, chorus=30, reverb=55)
patch("Tremolo Bows", tone(3, smp("Bow", lvl=40, tva=E(1, 50, 0, 40)),
                           saw(cut=60, fenv=10, alfo=70, tvf=E(54, 60, 70, 60), tva=E(52, 0, 100, 60)),
                           lfo2=86, lfo1=(84, 70, 18)), STR(), detune=6, chorus=50, reverb=55)
patch("Octave Strings", STR(), STR(54, 62, 54), ushift=12, detune=5, bal=40, chorus=60, reverb=55)
patch("Synth Strings", pad_tone(atk=52, rel=60, cut=62, fenv=14), pad_tone(atk=54, rel=60, cut=58, fine=10),
      detune=12, chorus=80, reverb=45)
patch("Cello Solo", tone(3, smp("Bow", lvl=55, tva=E(1, 50, 0, 40)),
                        saw(cut=52, res=10, fenv=16, fvel=40, tvf=E(50, 60, 70, 56), tva=E(48, 0, 100, 56)),
                        lfo1=(82, 58, 34)), lshift=-12, ushift=-12, mode=0, chorus=20, reverb=45)

family("Brass")
patch("Bright Brass", brass_tone(cut=54, fenv=45), brass_tone(cut=52, fenv=40, blat=False), detune=6,
      chorus=40, reverb=40)
patch("Soft Horns", brass_tone(cut=44, fenv=24, atk=46, rel=54), brass_tone(cut=42, fenv=20, atk=48, blat=False,
                                                                          rel=54), lshift=-12, detune=4,
      chorus=40, reverb=55)
patch("Stab Brass", tone(3, smp("Blat", lvl=70, tva=E(1, 50, 0, 40)),
                         saw(cut=48, fenv=55, fvel=50, tvf=E(1, 58, 20, 40), tva=E(20, 60, 40, 40))),
      brass_tone(cut=50, fenv=50, atk=24, rel=40), detune=6, chorus=30, reverb=40)
patch("Brass Swell", brass_tone(cut=40, fenv=45, atk=62, rel=58), pad_tone(atk=64, rel=60, cut=48), detune=7,
      chorus=55, reverb=50)
patch("Trumpet Lead", brass_tone(cut=56, fenv=40, atk=34, rel=44), mode=0, chorus=20, reverb=40)
patch("Fanfare", brass_tone(cut=58, fenv=50, atk=30), brass_tone(cut=56, fenv=45, atk=30, blat=False),
      ushift=7, detune=3, bal=40, chorus=35, reverb=50)
patch("Low Brass", brass_tone(cut=44, fenv=35, atk=40, coarse=-12), mode=0, chorus=25, reverb=45)
patch("Brass Pad", brass_tone(cut=46, fenv=30, atk=52, rel=60), wave_tone("Reed", atk=54, rel=60, lvl2=50),
      detune=6, chorus=60, reverb=55)

family("Keys")
EP = lambda s="Tine", cut=52, lvl2=55: tone(3, smp(s, lvl=90, tva=E(1, 0, 100, 50)),
                                           sqr(cut=cut, fenv=20, fvel=50, lvl=lvl2, tvf=E(1, 66, 20, 50),
                                               tva=E(1, 72, 0, 50)), lfo1=(80, 70, 0))
patch("LA Piano", tone(3, smp("Hammer", lvl=95, tva=E(1, 0, 100, 48)),
                       saw(cut=50, fenv=30, fvel=60, fkey=70, lvl=50, tvf=E(1, 66, 10, 48),
                           tva=E(1, 74, 0, 48))), EP("Hammer", 60, 40), detune=3, chorus=20, reverb=40)
patch("Tine EP", EP(), EP("Tine", 48, 40), detune=4, chorus=55, reverb=35)
patch("Glass EP", EP("Tine"), tone(6, smp("Glass", lvl=60, tva=E(1, 0, 100, 50)),
                                   wav("Hollow", lvl=60, tva=E(1, 72, 0, 50))), detune=5, chorus=60,
      reverb=45)
patch("Clav Pluck", tone(3, smp("Click", lvl=80, tva=E(1, 0, 100, 30)),
                         sqr(pw=25, cut=56, res=30, fenv=40, fvel=60, tvf=E(1, 56, 20, 30),
                             tva=E(1, 66, 0, 30))), mode=0, chorus=20, reverb=25)
patch("Harpsi Mix", pluck_tone("Pluck", "sqr", cut=70, dec=64, rel=40), pluck_tone("Koto", cut=66, dec=62),
      ushift=12, detune=3, bal=45, chorus=20, reverb=45)
patch("Pianet", EP("Tine", 46, 60), mode=0, chorus=30, reverb=30)
patch("Digi Keys", EP("Tine"), bell_ring(r2=14, dec=68, rel=50), bal=60, detune=4, chorus=50, reverb=40)
patch("Toy Piano", tone(6, smp("Glass", lvl=80, tva=E(1, 0, 100, 40)),
                        wav("Glassy", coarse=12, lvl=40, tva=E(1, 62, 0, 40))), mode=0, chorus=20, reverb=40)

family("Bells")
patch("Crystal Bells", bell_ring(r2=7, fine2=6, dec=72, rel=64), wave_tone("Glassy", attack="Glass", rel=64),
      chorus=60, reverb=65)
patch("Tubular", tone(6, smp("Bell", lvl=100, tva=E(1, 0, 100, 60)),
                      wav("Glassy", lvl=40, tva=E(1, 76, 0, 60))), mode=0, ushift=-12, chorus=30, reverb=60)
patch("Music Box", tone(6, smp("Glass", lvl=90, tva=E(1, 0, 100, 56)),
                        wav("Hollow", coarse=24, lvl=30, tva=E(1, 66, 0, 56))), mode=0, ushift=12,
      chorus=30, reverb=60)
patch("Vibe Bars", tone(6, smp("Vibes", lvl=100, tva=E(1, 0, 100, 56)),
                        wav("Hollow", lvl=30, alfo=50, tva=E(1, 72, 0, 56)), lfo2=70), mode=0,
      chorus=40, reverb=50)
patch("Marimba", tone(6, smp("Marimba", lvl=100, tva=E(1, 0, 100, 40)),
                      wav("Hollow", lvl=20, tva=E(1, 58, 0, 40))), mode=0, chorus=15, reverb=40)
patch("Kalimba", tone(6, smp("Kalimba", lvl=100, tva=E(1, 0, 100, 46)),
                      wav("Hollow", lvl=25, tva=E(1, 62, 0, 46))), mode=0, chorus=20, reverb=50)
patch("Glass Chimes", bell_ring(r2=19, fine2=0, dec=70, rel=62), bell_ring(r2=12, fine2=5, dec=74, rel=64),
      ushift=12, detune=5, chorus=60, reverb=70)
patch("Gamelan", tone(7, smp("Metal", lvl=60, tva=E(1, 0, 100, 60)),
                      wav("Glassy", coarse=5, lvl=80, tva=E(1, 74, 0, 60))),
      tone(6, smp("Bell", lvl=80, tva=E(1, 0, 100, 60)), wav("Hollow", lvl=30, tva=E(1, 70, 0, 60))),
      detune=8, chorus=40, reverb=60)

family("Leads")
patch("Square Lead", tone(1, sqr(pw=50, cut=70, res=10, fenv=10, tvf=E(1, 60, 80, 40), tva=E(4, 0, 100, 36)),
                          off(), lfo1=(84, 66, 24)), mode=0, chorus=0, reverb=30)
patch("Saw Lead", tone(1, saw(cut=72, res=14, fenv=12, tvf=E(1, 60, 80, 40), tva=E(4, 0, 100, 36)), off(),
                       lfo1=(84, 66, 24)), mode=0, chorus=0, reverb=30)
patch("Reso Lead", tone(1, saw(cut=46, res=70, fenv=40, fvel=50, tvf=E(1, 62, 30, 40), tva=E(4, 0, 100, 38)),
                        saw(fine=8, cut=50, res=50, fenv=35, lvl=70, tvf=E(1, 62, 30, 40), tva=E(4, 0, 100, 38)),
                        lfo1=(84, 66, 26)), mode=0, chorus=40, reverb=40)
patch("Whistle Lead", tone(6, smp("Chiff", lvl=50, tva=E(1, 50, 0, 40)), wav("Hollow", tva=E(30, 0, 100, 42)),
                           lfo1=(86, 60, 34)), mode=0, ushift=12, chorus=20, reverb=50)
patch("Fifth Lead", tone(1, saw(cut=64, res=20, fenv=20, tvf=E(1, 60, 60, 40), tva=E(4, 0, 100, 38)),
                         saw(coarse=7, cut=62, res=20, fenv=20, lvl=70, tvf=E(1, 60, 60, 40),
                             tva=E(4, 0, 100, 38)), lfo1=(84, 66, 20)), mode=0, chorus=30, reverb=40)
patch("Vox Lead", tone(6, smp("Vox Ah", lvl=70, tva=E(20, 0, 100, 44)), wav("Vox", lvl=70, tva=E(30, 0, 100, 44)),
                       lfo1=(84, 60, 30)), mode=0, chorus=40, reverb=50)
patch("Wah Lead", tone(1, saw(cut=48, res=60, flfo=70, fenv=10, tva=E(4, 0, 100, 38)), off(), lfo2=72,
                       lfo1=(84, 66, 16)), mode=0, chorus=30, reverb=40)
patch("PWM Lead", tone(1, sqr(pw=40, pwm=70, cut=68, res=10, fenv=14, tvf=E(1, 60, 70, 40), tva=E(4, 0, 100, 38)),
                       off(), lfo2=48, lfo1=(84, 66, 22)), mode=0, chorus=30, reverb=35)

family("Bass")
patch("Fretless LA", tone(3, smp("Thump", lvl=60, tva=E(1, 0, 100, 34)),
                          saw(cut=38, res=10, fenv=20, fvel=40, tvf=E(20, 64, 30, 36), tva=E(14, 70, 60, 36)),
                          pe=(-6, 46, 0, 0, 0, 0, 0)), mode=0, ushift=-12, chorus=20, reverb=20)
patch("Slap LA", bass_tone("Slap", cut=50, fenv=50, res=25, dec=58, sus=40), mode=0, chorus=10, reverb=15)
patch("Synth Bass", bass_tone(cut=36, fenv=45, res=35, dec=58, sus=60), mode=0, ushift=-12, chorus=0,
      reverb=10)
patch("Reso Bass", bass_tone(cut=30, fenv=55, res=70, dec=56, sus=50), mode=0, ushift=-12, chorus=0, reverb=10)
patch("Pluck Bass", bass_tone("Pluck", cut=40, fenv=35, dec=60, sus=30), mode=0, ushift=-12, chorus=10,
      reverb=15)
patch("Sub Bass", tone(1, sqr(cut=30, fenv=10, tva=E(1, 0, 100, 34)), saw(coarse=-12, cut=26, lvl=60,
                                                                       tva=E(1, 0, 100, 34)),
                       lfo1=(80, 80, 0)), mode=0, ushift=-12, chorus=0, reverb=5)
patch("Pick Bass", bass_tone("Click", cut=44, fenv=40, dec=62, sus=50, wave="sqr"), mode=0, ushift=-12,
      chorus=10, reverb=15)
patch("Digital Bass", tone(4, smp("Thump", lvl=70, tva=E(1, 0, 100, 34)),
                           sqr(coarse=12, cut=60, lvl=40, tva=E(1, 60, 20, 34))),
      bass_tone(cut=36, fenv=40, dec=60, sus=60), mode=1, ushift=-12, lshift=-12, chorus=10, reverb=10)

family("Voices")
patch("Ah Choir", wave_tone("Vox", atk=58, rel=64, attack="Vox Ah"), wave_tone("Vox", "Ooh", atk=60, rel=64),
      detune=9, chorus=70, reverb=70)
patch("Ooh Choir", wave_tone("Ooh", atk=60, rel=66, fine2=8), wave_tone("Ooh", "Vox", atk=62, rel=66, lvl2=40),
      lshift=-12, detune=7, chorus=70, reverb=70)
patch("Breath Voice", wind_tone("Breath", "Vox", atk=56, rel=60), wave_tone("Ooh", atk=58, rel=60), detune=6,
      chorus=60, reverb=65)
patch("Vox Pad", wave_tone("Vox", atk=64, rel=70), pad_tone(atk=66, rel=70, cut=48), detune=8, chorus=75,
      reverb=70)
patch("Spirit Voice", wave_tone("Ooh", atk=66, rel=72, attack="Bell"), wave_tone("Glassy", atk=68, rel=72,
                                                                                 lvl2=50),
      detune=6, chorus=70, reverb=75)
patch("Airy Chorus", wind_tone("Air", "Vox", atk=58, rel=64, noise=30), wave_tone("Vox", atk=60, rel=64),
      detune=10, chorus=80, reverb=70)
patch("Whisper", wind_tone("Steam", "Ooh", atk=50, rel=56, noise=60), mode=0, chorus=60, reverb=70)
patch("Choir Bells", wave_tone("Vox", atk=60, rel=66), bell_ring(r2=7, dec=70, rel=62), detune=5, bal=60,
      chorus=70, reverb=70)

family("Organ")
patch("Drawbars", organ_tone("Organ", "Hollow", vib=0), mode=0, chorus=0, reverb=25)
patch("Perc Organ", organ_tone("Organ", perc="Hollow", coarse2=19, lvl2=60, vib=0), mode=0, chorus=30,
      reverb=30)
patch("Church Pipe", tone(6, smp("Chiff", lvl=40, tva=E(1, 50, 0, 40)), wav("Hollow", tva=E(30, 0, 100, 56)),
                          lfo1=(80, 80, 0)), organ_tone("Organ", "Hollow", vib=0, rel=56, coarse2=-12),
      detune=2, chorus=20, reverb=75)
patch("Reed Organ", organ_tone("Reed", "Square", vib=20, coarse2=0, lvl2=40), mode=0, chorus=30, reverb=35)
patch("Combo Organ", organ_tone("Square", "Pulse25", vib=30, coarse2=12), mode=0, chorus=20, reverb=30)
patch("Rock Organ", organ_tone("Organ", "Bright", vib=24, coarse2=12, lvl2=40), mode=0, chorus=60, reverb=35)
patch("Theatre", organ_tone("Organ", "Hollow", vib=40, coarse2=12), organ_tone("Hollow", "Organ", vib=40,
                                                                            coarse2=-12), detune=5,
      chorus=60, reverb=55)
patch("Accordion LA", organ_tone("Reed", "Reed", vib=0, coarse2=0, lvl2=70), mode=0, chorus=50, reverb=30)

family("Plucked")
patch("Nylon Gtr", pluck_tone("Nylon", cut=52, dec=66, lvl2=40), mode=0, chorus=20, reverb=40)
patch("Steel Pluck", pluck_tone("Pluck", cut=64, dec=68, lvl2=50), pluck_tone("Pluck", cut=60, dec=66),
      detune=6, chorus=50, reverb=45)
patch("Koto Dream", pluck_tone("Koto", cut=60, dec=66, lvl2=40), wave_tone("Spectrum", atk=62, rel=66),
      bal=60, chorus=50, reverb=60)
patch("Harp LA", pluck_tone("Nylon", "sqr", cut=56, dec=70, lvl2=40, rel=56), pluck_tone("Pluck", dec=68, rel=56),
      ushift=12, bal=40, detune=3, chorus=30, reverb=65)
patch("Jangle", pluck_tone("Pluck", cut=70, dec=64), pluck_tone("Pluck", cut=70, dec=64), ushift=12, detune=10,
      chorus=60, reverb=45)
patch("Dulcimer", pluck_tone("Koto", "sqr", cut=66, dec=66), pluck_tone("Koto", cut=62, dec=66), detune=9,
      chorus=40, reverb=50)
patch("Pluck Pad", pluck_tone("Pluck", cut=58, dec=64), pad_tone(atk=62, rel=66, cut=50), bal=55, chorus=60,
      reverb=60)
patch("Muted Pluck", pluck_tone("Pluck", cut=46, dec=52, lvl2=40, rel=34), mode=0, chorus=20, reverb=25)

family("Winds")
patch("Flute LA", wind_tone("Breath", "Hollow", atk=44, noise=35), mode=0, chorus=20, reverb=50)
patch("Pan Flute", wind_tone("Chiff", "Hollow", atk=40, noise=55, vib=(84, 60, 30)), mode=0, chorus=20,
      reverb=60)
patch("Shakuhachi", tone(6, smp("Breath", lvl=70, tva=E(1, 0, 100, 50)), wav("Hollow", tva=E(48, 0, 100, 50)),
                         pe=(-15, 54, 0, 0, 0, 0, 0), lfo1=(80, 66, 36)), mode=0, chorus=10, reverb=60)
patch("Clarinet", wind_tone("Breath", "Square", atk=40, noise=20, vib=(82, 66, 18)), mode=0, chorus=10,
      reverb=45)
patch("Oboe", wind_tone("Breath", "Reed", atk=38, noise=20, vib=(84, 62, 22)), mode=0, chorus=10, reverb=45)
patch("Recorder", wind_tone("Chiff", "Hollow", atk=36, noise=35, vib=(80, 70, 14)), mode=0, ushift=12,
      chorus=10, reverb=45)
patch("Ocarina", tone(6, smp("Chiff", lvl=40, tva=E(1, 50, 0, 40)), wav("Hollow", coarse=0, tva=E(38, 0, 100, 44)),
                      lfo1=(84, 64, 26)), mode=0, ushift=12, chorus=20, reverb=55)
patch("Wind Ensemble", wind_tone("Breath", "Reed", atk=44), wind_tone("Breath", "Hollow", atk=46), ushift=12,
      bal=45, detune=5, chorus=40, reverb=55)

family("Atmos")
patch("Wind Sweep", tone(6, smp("Air", lvl=100, tva=E(66, 0, 100, 72)), wav("Ooh", lvl=30, tva=E(70, 0, 100, 72))),
      pad_tone(atk=70, rel=74, cut=40, fenv=40, res=50), detune=8, chorus=70, reverb=75)
patch("Ice Field", wave_tone("Glassy", atk=66, rel=72, attack="Glass", alfo=20, lfo2=60),
      wave_tone("Spectrum", "Glassy", atk=68, rel=72, coarse2=12), detune=7, chorus=80, reverb=75)
patch("Deep Space", pad_tone(atk=72, rel=74, cut=36, fenv=30, res=55, lfo2=18, coarse=-12),
      wave_tone("Ooh", atk=72, rel=74), detune=10, chorus=80, reverb=80)
patch("Ocean Air", tone(6, smp("Steam", lvl=80, alfo=80, tva=E(64, 0, 100, 72)),
                        wav("Vox", lvl=40, tva=E(68, 0, 100, 72)), lfo2=18), pad_tone(atk=68, rel=72, cut=44),
      detune=6, chorus=70, reverb=80)
patch("Steam Pad", tone(6, smp("Steam", lvl=50, tva=E(56, 0, 100, 70)), wav("Bright", tva=E(62, 0, 100, 70))),
      pad_tone(atk=64, rel=70, cut=50), detune=7, chorus=70, reverb=70)
patch("Shimmer", wave_tone("Glassy", "Bright", atk=60, rel=70, coarse2=12, alfo=30, lfo2=74),
      wave_tone("Spectrum", atk=62, rel=70), ushift=12, detune=8, chorus=80, reverb=80)
patch("Night Rain", tone(6, smp("Noise", lvl=30, tva=E(60, 0, 100, 70)), wav("Glassy", lvl=60, alfo=60,
                                                                            tva=E(60, 0, 100, 70)), lfo2=80),
      pad_tone(atk=66, rel=72, cut=46), detune=6, chorus=70, reverb=80)
patch("Aurora", pad_tone(atk=70, rel=74, cut=42, fenv=45, res=40, lfo2=24),
      wave_tone("Vox", "Glassy", atk=72, rel=74, coarse2=12, lvl2=40), detune=9, chorus=80, reverb=80)

family("Digital")
patch("Spectrum", wave_tone("Spectrum", atk=30, rel=56), wave_tone("Digital", atk=34, rel=56), detune=6,
      chorus=50, reverb=50)
patch("Bit Glass", wave_tone("Digital", attack="Glass", atk=20, rel=56), bell_ring(r2=24, dec=66, rel=56),
      chorus=50, reverb=55)
patch("Formant Wave", wave_tone("Vox", "Digital", atk=40, rel=58), wave_tone("Ooh", atk=42, rel=58), detune=6,
      chorus=60, reverb=55)
patch("Prime Tones", wave_tone("Digital", "Glassy", atk=24, rel=56, coarse2=7), mode=0, chorus=60, reverb=55)
patch("Ring Tones", bell_ring(r2=5, fine2=12, dec=74, rel=60), bell_ring(r2=9, fine2=-8, dec=72, rel=60),
      detune=4, chorus=60, reverb=60)
patch("Hollow Wave", wave_tone("Hollow", "Pulse25", atk=36, rel=56, coarse2=12, lvl2=40), mode=0, chorus=50,
      reverb=50)
patch("Cyber Pad", wave_tone("Digital", "Bright", atk=60, rel=66, alfo=40, lfo2=78),
      pad_tone(atk=62, rel=66, cut=44, fenv=30, res=40), detune=7, chorus=70, reverb=60)
patch("Ring Pad", tone(4, wav("Spectrum", lvl=60, tva=E(60, 0, 100, 66)),
                       saw(coarse=7, cut=70, lvl=70, tva=E(64, 0, 100, 66))), pad_tone(atk=62, rel=66, cut=50),
      detune=5, chorus=70, reverb=65)

family("Splits")
patch("Bass + Piano", PATCHES[24]["up"], PATCHES[50]["up"], mode=2, split=55, lshift=-12, chorus=20, reverb=40)
patch("Bass + Strings", STR(), PATCHES[48]["up"], mode=2, split=55, lshift=-12, chorus=60, reverb=55)
patch("Bass + Brass", brass_tone(cut=54, fenv=45), bass_tone(cut=36, fenv=45, res=35, dec=58, sus=60), mode=2,
      split=55, lshift=-12, chorus=40, reverb=40)
patch("Bass + Pad", pad_tone(atk=58, rel=66, cut=54), PATCHES[52]["up"], mode=2, split=55, lshift=-12,
      chorus=60, reverb=55)
patch("Bass + EP", EP(), bass_tone("Slap", cut=50, fenv=50, res=25, dec=58, sus=40), mode=2, split=55,
      lshift=-12, chorus=50, reverb=35)
patch("Bass + Lead", PATCHES[41]["up"], PATCHES[50]["up"], mode=2, split=55, lshift=-12, chorus=20, reverb=35)
patch("Pad + Bells", bell_ring(r2=7, fine2=6, dec=72, rel=64), pad_tone(atk=60, rel=68, cut=50), mode=2,
      split=67, chorus=60, reverb=65)
patch("Choir + Flute", wind_tone("Breath", "Hollow", atk=44, noise=35), wave_tone("Vox", atk=58, rel=64),
      mode=2, split=67, chorus=60, reverb=65)

family("Hits")
patch("Ensemble Hit", tone(3, smp("Blat", lvl=80, tva=E(1, 0, 100, 40)),
                           saw(cut=60, fenv=40, tvf=E(1, 56, 10, 40), tva=E(1, 62, 0, 50))),
      tone(6, smp("Bow", lvl=80, tva=E(1, 0, 100, 40)), wav("Vox", lvl=50, tva=E(1, 60, 0, 50))),
      lshift=-12, detune=5, chorus=40, reverb=60)
patch("Metal Hit", tone(7, smp("Metal", lvl=100, tva=E(1, 0, 100, 50)),
                        wav("Glassy", coarse=7, lvl=60, tva=E(1, 66, 0, 50))), mode=0, chorus=30, reverb=60)
patch("Poly Stab", tone(1, saw(cut=60, fenv=40, res=20, tvf=E(1, 54, 20, 36), tva=E(1, 60, 0, 36)),
                        saw(fine=12, cut=56, fenv=40, lvl=80, tvf=E(1, 54, 20, 36), tva=E(1, 60, 0, 36))),
      mode=0, chorus=60, reverb=50)
patch("Rise Hit", tone(1, saw(cut=40, fenv=60, res=50, tvf=E(56, 30, 0, 40, l1=100), tva=E(54, 40, 0, 40)),
                       sqr(coarse=12, cut=50, fenv=40, lvl=60, tvf=E(56, 30, 0, 40), tva=E(54, 40, 0, 40)),
                       pe=(-60, 56, 0, 0, 0, 0, 0)), mode=0, chorus=50, reverb=60)
patch("Noise Hit", tone(6, smp("Noise", lvl=80, tva=E(1, 56, 0, 44)), smp("Thump", lvl=100,
                                                                              tva=E(1, 0, 100, 40))),
      mode=0, chorus=20, reverb=60)
patch("Impact", tone(6, smp("Thump", lvl=100, tva=E(1, 0, 100, 50)), smp("Metal", coarse=-12, lvl=80,
                                                                          tva=E(1, 0, 100, 50))),
      mode=0, ushift=-12, chorus=10, reverb=70)
patch("Bell Hit", tone(6, smp("Bell", lvl=100, tva=E(1, 0, 100, 56)), smp("Blat", lvl=60, tva=E(1, 0, 100, 40))),
      mode=0, chorus=40, reverb=65)
patch("Chord Stab", tone(1, saw(cut=58, fenv=30, tvf=E(1, 56, 30, 34), tva=E(1, 62, 0, 34)),
                         saw(coarse=7, cut=58, fenv=30, lvl=80, tvf=E(1, 56, 30, 34), tva=E(1, 62, 0, 34))),
      tone(1, saw(coarse=4, cut=58, fenv=30, tvf=E(1, 56, 30, 34), tva=E(1, 62, 0, 34)),
           saw(coarse=12, cut=58, fenv=30, lvl=60, tvf=E(1, 56, 30, 34), tva=E(1, 62, 0, 34))),
      detune=0, chorus=50, reverb=50)

family("SFX")
patch("Gale", tone(6, smp("Air", lvl=100, alfo=70, tva=E(64, 0, 100, 70)), smp("Steam", lvl=50,
                                                                             tva=E(66, 0, 100, 70)), lfo2=20),
      mode=0, chorus=60, reverb=70)
patch("Laser", tone(1, sqr(cut=80, res=40, fenv=-30, tvf=E(1, 54, 0, 30, l0=100, l1=100), tva=E(1, 56, 0, 30)),
                    off(), pe=(120, 1, -120, 54, -120, 0, 0)), mode=0, chorus=20, reverb=50)
patch("Bubbles", tone(2, sqr(cut=60, tva=E(1, 0, 100, 30)), sqr(coarse=19, cut=70, tva=E(1, 0, 100, 30)),
                      lfo1=(92, 1, 100), lfo2=80), mode=0, chorus=40, reverb=60)
patch("Sci-Fi Beep", tone(2, sqr(coarse=12, cut=80, tva=E(1, 0, 100, 30)), sqr(coarse=31, cut=80, lvl=60,
                                                                               tva=E(1, 0, 100, 30)),
                          lfo1=(96, 1, 60)), mode=0, chorus=30, reverb=50)
patch("Riser", tone(1, saw(cut=30, fenv=60, res=60, tvf=E(80, 0, 100, 50), tva=E(70, 0, 100, 50)),
                    saw(fine=15, cut=30, fenv=60, res=60, lvl=80, tvf=E(80, 0, 100, 50), tva=E(70, 0, 100, 50)),
                    pe=(-120, 84, 0, 0, 0, 0, 0)), mode=0, chorus=70, reverb=70)
patch("Siren", tone(1, sqr(cut=70, tva=E(1, 0, 100, 40)), off(), lfo1=(56, 1, 100)), mode=0, ushift=12,
      chorus=20, reverb=50)
patch("Machine", tone(6, smp("Metal", lvl=60, tva=E(1, 0, 100, 40)), smp("Click", lvl=100, tva=E(1, 0, 100, 40))),
      tone(5, sqr(pw=20, cut=50, res=50, tva=E(1, 0, 100, 40)), wav("Digital", coarse=-5, tva=E(1, 0, 100, 40))),
      lshift=-12, chorus=30, reverb=50)
patch("Space Drop", tone(5, sqr(cut=60, res=30, fenv=30, tvf=E(1, 70, 0, 50), tva=E(1, 74, 0, 50)),
                         wav("Glassy", coarse=12, tva=E(1, 74, 0, 50)), pe=(60, 1, 0, 70, -120, 0, 0)),
      mode=0, chorus=50, reverb=75)

# the levels evened out by tools/la_level.py (which measures with this file left out: every patch at 80)
_LV = Path(__file__).resolve().parent / "la_levels.txt"
if _LV.exists() and not __import__("os").environ.get("LA_NO_LEVELS"):
    for _line in _LV.read_text().splitlines():
        if _line and not _line.startswith("#"):
            _i, _l = _line.split()[:2]
            PATCHES[int(_i)]["level"] = int(_l)
else:
    for _p in PATCHES:
        _p["level"] = 80

assert len(FAMILIES) == 16, len(FAMILIES)
assert len(PATCHES) == 128, len(PATCHES)


# ------------------------------------------------------------------ output ---

def c_env(e):
    return "{{%s}, {%s}}" % (", ".join(str(x) for x in e["t"]), ", ".join(str(x) for x in e["l"]))


def c_part(p):
    for k in ("cut", "res", "lvl", "avel", "alfo", "pw", "pwm", "fkey", "fvel", "flfo", "keyf"):
        assert 0 <= p[k] <= 100, (k, p[k])
    for e in (p["tvf"], p["tva"]):
        assert all(0 <= x <= 100 for x in e["t"] + e["l"]), e
    return ("{%d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %s, %s}" %
            (p["src"], p["idx"], p["coarse"], p["fine"], p["keyf"], p["pw"], p["pwm"], p["cut"], p["res"],
             p["fenv"], p["fkey"], p["fvel"], p["flfo"], p["lvl"], p["avel"], p["alfo"], p["penv"], p["vib"],
             c_env(p["tvf"]), c_env(p["tva"])))


def c_tone(t):
    pe = t["pe"]
    return ("{%d, {%d, %d, %d}, {%d, %d, %d, %d}, %d, %d, %d, %d,\n      {%s,\n       %s}}" %
            (t["st"], pe[1], pe[3], pe[5], pe[0], pe[2], pe[4], pe[6], *t["lfo1"], t["lfo2"],
             c_part(t["p"][0]), c_part(t["p"][1])))


# FM1-XA: programs 97..128 are the analog parts (firmware/src/dsp/xa_patches.h), so only the first 96 LA
# patches go in the firmware (about 5 KB of flash less); all 128 stay defined here.
LA_EMIT = 96


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    out = Path(sys.argv[1])
    n = LA_EMIT
    w = ["/* Generated by tools/gen_la_patches.py: do not edit. FM1-LA's patches (the first %d), all original. */" % n,
         "#pragma once", "", f"#define LA_NPATCH {n}", ""]
    w.append(f"static const char *const LA_FAMILY[{n // 8}] = {{" + ", ".join(f'"{f}"' for f in FAMILIES[:n // 8]) + "};")
    w.append(f"static const char *const LA_NAME[{n}] = {{")
    for i in range(0, n, 8):
        w.append("    " + ", ".join(f'"{p["name"]}"' for p in PATCHES[i:i + 8]) + ",")
    w.append("};")
    w.append(f"static const la_patch_t LA_PATCH[{n}] = {{")
    for i, p in enumerate(PATCHES[:n]):
        w.append(f"  /* {i} {p['name']} */")
        w.append("  {%d, %d, %d, %d, %d, %d, %d, %d, %d, %d,\n     %s,\n     %s}," %
                 (p["mode"], p["split"], p["ushift"], p["lshift"], p["detune"], p["bal"], p["chorus"], p["reverb"],
                  p["level"], p["spread"], c_tone(p["up"]), c_tone(p["lo"])))
    w.append("};")
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text("\n".join(w) + "\n")
    print(f"gen_la_patches: {n} of {len(PATCHES)} patches -> {out}")


if __name__ == "__main__":
    main()
