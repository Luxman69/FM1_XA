/* SPDX-License-Identifier: GPL-3.0-only */
/* FM1-LA: what a patch is. Linear Arithmetic synthesis in the manner of the late-80s digital synths:
 *
 *   a PATCH is one or two TONES (upper and lower): WHOLE (the upper alone), DUAL (both on every key,
 *   detuned apart) or SPLIT (the lower below the split key);
 *   a TONE is two PARTIALS in one of seven STRUCTURES (which kind each partial is, and whether the
 *   second one is ring-modulated by the first), a pitch envelope and two LFOs;
 *   a PARTIAL is either SYNTH (a band-limited saw or pulse through a resonant low-pass TVF with its own
 *   envelope, then the TVA) or PCM (a short sampled attack, a loop, or a cyclic wave, straight to its
 *   TVA: the PCM partials skip the filter, as on the originals).
 *
 * Every parameter is a byte, 0..100 unless said otherwise, so a patch is small (la_patches.h holds 128;
 * tools/gen_la_patches.py writes them from readable Python). Times (envelopes, LFO delay) map
 * 0..100 to 0 .. ~20 s, exponentially (la_time in gm.c). */
#pragma once
#include <stdint.h>

enum { LA_WHOLE, LA_DUAL, LA_SPLIT };
/* a partial's source */
enum { LA_SAW, LA_SQR,              /* synth: band-limited (polyBLEP) saw / pulse, through the TVF */
       LA_SMPL,                     /* PCM: a one-shot (or looped) sample of the bank, idx = LA_SMP[] */
       LA_WAVE };                   /* PCM: a cyclic wave, idx = LA_WT[] (band-limited copies an octave) */

/* the seven structures: partial 1 / partial 2, and R = partial 2's place taken by the ring modulator
 * (partial 1 x partial 2, through partial 2's TVA) */
/* 1 S+S  2 S+S R  3 P+S  4 P+S R  5 S+P R  6 P+P  7 P+P R  (the gen script checks the kinds fit) */

typedef struct {
    uint8_t t[5];                   /* T1..T4 to L1, L2, L3, SUS; T5 the release (to END) */
    uint8_t l[6];                   /* L0 (the start), L1, L2, L3, SUS, END */
} la_env_t;

typedef struct {
    uint8_t src, idx;               /* LA_*; the sample or wave */
    int8_t coarse, fine;            /* semitones; cents */
    uint8_t keyf;                   /* pitch key follow %: 100 normal, 0 the same pitch on every key */
    uint8_t pw, pwm;                /* pulse width (50: square), its modulation by LFO 2 */
    uint8_t cut, res;               /* TVF: cutoff (0: 20 Hz .. 100: 20 kHz), resonance */
    int8_t fenv;                    /* TVF envelope depth, -100..100 (100: ten octaves) */
    uint8_t fkey, fvel, flfo;       /* TVF key follow %, velocity, LFO 2 */
    uint8_t lvl, avel, alfo;        /* TVA: level, velocity sensitivity, LFO 2 (tremolo) */
    uint8_t penv, vib;              /* the tone's pitch envelope / vibrato reach this partial (0 / 1) */
    la_env_t tvf, tva;
} la_partial_t;

typedef struct {
    uint8_t structure;              /* 1..7 */
    uint8_t pe_t[3];                /* pitch envelope: L0 -T1-> L1 -T2-> L2 (held); release -T3-> L3 */
    int8_t pe_l[4];                 /* in 10 cents (-120..120: a semitone is 10) */
    uint8_t lfo1_rate, lfo1_delay, lfo1_depth;      /* vibrato: depth 100 = a semitone */
    uint8_t lfo2_rate;              /* PWM, TVF, tremolo */
    la_partial_t p[2];
} la_tone_t;

typedef struct {
    uint8_t mode, split;            /* LA_WHOLE / DUAL / SPLIT; the split key (the lower plays below it) */
    int8_t ushift, lshift;          /* key shift, semitones */
    uint8_t detune;                 /* DUAL: the upper this many cents up, the lower as many down */
    uint8_t bal;                    /* DUAL: 0 the lower alone .. 50 even .. 100 the upper alone */
    uint8_t chorus, reverb, level;  /* sends; the patch's level */
    uint8_t spread;                 /* DUAL / SPLIT: upper left, lower right, this far (0..100) */
    la_tone_t up, lo;
} la_patch_t;
