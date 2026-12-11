/* SPDX-License-Identifier: GPL-3.0-only */
/* FM1-XA: the 32 analog patches (programs 97..128, in place of the last four LA families), four families
 * of eight. All original. */
#pragma once
#include "xa_analog.h"

#define XA_NPROG 32
#define XA_BASE (128 - XA_NPROG)          /* the first analog program, 0-based */

#define S(w0, w1) .wave = {XA_##w0, XA_##w1}
#define ENV(a_, d_, s_, r_) {a_, d_, s_, r_}

static const xa_patch_t XA_PATCH[XA_NPROG] = {
    /* ---- XA Bass ---- */
    {S(SAW, SQR), .pw = {.5f, .5f}, .coarse = {0, -12}, .lvl = {.8f, .6f}, .ftype = XA_LPF24, .cut = 180, .res = .35f,
     .fenv_amt = 4.2f, .fkey = .4f, .fvel = 1.f, .drive = 1.6f, .fe = ENV(.001f, .28f, .0f, .15f),
     .ae = ENV(.002f, .4f, .8f, .08f), .vel = .5f, .level = .9f},                                /* 97 Saw Bass */
    {S(SAW, SAW), .coarse = {0, 0}, .fine = {0, 9}, .lvl = {.7f, .7f}, .ftype = XA_LPF24, .cut = 140, .res = .72f,
     .fenv_amt = 5.0f, .fkey = .5f, .fvel = 1.5f, .drive = 2.2f, .fe = ENV(.001f, .18f, .0f, .1f),
     .ae = ENV(.001f, .3f, .7f, .06f), .porta = .045f, .legato = 1, .vel = .4f, .level = .85f},  /* 98 Acid Line */
    {S(SQR, SIN), .pw = {.5f, .5f}, .coarse = {-12, 0}, .lvl = {.55f, .8f}, .ftype = XA_LPF24, .cut = 400, .res = .1f,
     .fenv_amt = 1.0f, .fkey = .3f, .drive = 1.2f, .fe = ENV(.002f, .3f, .3f, .2f),
     .ae = ENV(.002f, .5f, .9f, .1f), .vel = .3f, .level = 1.0f},                                 /* 99 Sub Square */
    {S(SAW, SQR), .pw = {.5f, .25f}, .coarse = {0, 0}, .fine = {0, -6}, .lvl = {.7f, .5f}, .ftype = XA_LPF24, .cut = 120,
     .res = .25f, .fenv_amt = 5.5f, .fkey = .5f, .fvel = 1.2f, .drive = 2.0f, .fe = ENV(.001f, .12f, .0f, .1f),
     .ae = ENV(.001f, .25f, .0f, .12f), .vel = .6f, .level = 1.0f},                               /* 100 Pluck Bass */
    {S(SQR, SQR), .pw = {.3f, .5f}, .coarse = {0, -12}, .lvl = {.6f, .6f}, .ftype = XA_LPF12, .cut = 300, .res = .2f,
     .fenv_amt = 2.5f, .fkey = .4f, .fvel = .8f, .drive = 1.8f, .fe = ENV(.002f, .35f, .2f, .2f),
     .ae = ENV(.002f, .6f, .85f, .1f), .lfo_hz = .4f, .lfo_pw = .15f, .vel = .4f, .level = .9f},   /* 101 PWM Bass */
    {S(SAW, SAW), .coarse = {0, 7}, .lvl = {.7f, .45f}, .ftype = XA_LPF24, .cut = 220, .res = .45f, .fenv_amt = 3.5f,
     .fkey = .5f, .fvel = 1.f, .drive = 3.0f, .fe = ENV(.001f, .25f, .1f, .15f), .ae = ENV(.001f, .35f, .75f, .08f),
     .vel = .4f, .level = .8f},                                                                   /* 102 Fifth Growl */
    {S(SAW, SQR), .pw = {.5f, .5f}, .coarse = {0, 0}, .lvl = {.8f, .4f}, .sync = 1, .sweep = 14, .ftype = XA_LPF24,
     .cut = 350, .res = .3f, .fenv_amt = 2.0f, .fkey = .4f, .fvel = 1.f, .drive = 2.0f, .fe = ENV(.001f, .22f, .0f, .1f),
     .ae = ENV(.001f, .4f, .8f, .08f), .vel = .4f, .level = .75f},                                 /* 103 Sync Bass */
    {S(TRI, SIN), .coarse = {0, 12}, .lvl = {.8f, .2f}, .ftype = XA_LPF24, .cut = 900, .res = .0f, .fenv_amt = .5f,
     .fkey = .2f, .drive = 1.4f, .fe = ENV(.002f, .3f, .5f, .2f), .ae = ENV(.004f, .8f, .7f, .15f),
     .porta = .06f, .legato = 1, .vel = .3f, .level = 1.0f},                                      /* 104 Round Bass */

    /* ---- XA Lead ---- */
    {S(SAW, SAW), .fine = {-7, 7}, .lvl = {.65f, .65f}, .ftype = XA_LPF24, .cut = 900, .res = .25f, .fenv_amt = 2.5f,
     .fkey = .6f, .fvel = .8f, .drive = 1.8f, .fe = ENV(.005f, .5f, .4f, .3f), .ae = ENV(.004f, .3f, .9f, .2f),
     .lfo_hz = 5.2f, .porta = .03f, .legato = 1, .vel = .3f, .level = .65f},                      /* 105 Twin Saw */
    {S(SQR, SQR), .pw = {.5f, .5f}, .coarse = {0, 12}, .fine = {0, 4}, .lvl = {.7f, .35f}, .ftype = XA_LPF24,
     .cut = 1400, .res = .2f, .fenv_amt = 1.5f, .fkey = .5f, .drive = 1.5f, .fe = ENV(.01f, .6f, .5f, .3f),
     .ae = ENV(.01f, .3f, .9f, .25f), .lfo_hz = 5.5f, .lfo_pitch = .12f, .legato = 1, .porta = .02f, .vel = .3f,
     .level = .7f},                                                                               /* 106 Square Lead */
    {S(SAW, SQR), .pw = {.5f, .5f}, .coarse = {0, 0}, .lvl = {.6f, .5f}, .ftype = XA_LPF24, .cut = 500, .res = .82f,
     .fenv_amt = 3.0f, .fkey = .7f, .fvel = 1.f, .drive = 2.5f, .fe = ENV(.01f, .8f, .3f, .4f),
     .ae = ENV(.005f, .3f, .85f, .25f), .lfo_hz = 5.f, .porta = .04f, .legato = 1, .vel = .4f, .level = .6f}, /* 107 Reso Lead */
    {S(SIN, TRI), .coarse = {0, 12}, .lvl = {.8f, .25f}, .ftype = XA_LPF12, .cut = 3000, .res = .0f, .fenv_amt = .5f,
     .fkey = .3f, .drive = 1.2f, .fe = ENV(.05f, .5f, .7f, .3f), .ae = ENV(.06f, .4f, .9f, .35f), .lfo_hz = 5.6f,
     .lfo_pitch = .15f, .porta = .07f, .legato = 1, .vel = .2f, .level = 1.0f},                   /* 108 Whistle */
    {S(SAW, SAW), .coarse = {0, 7}, .fine = {0, 3}, .lvl = {.6f, .5f}, .ftype = XA_LPF24, .cut = 1100, .res = .3f,
     .fenv_amt = 2.0f, .fkey = .5f, .drive = 2.2f, .fe = ENV(.005f, .6f, .4f, .3f), .ae = ENV(.004f, .3f, .9f, .25f),
     .lfo_hz = 5.f, .porta = .03f, .legato = 1, .vel = .3f, .level = .6f},                        /* 109 Fifth Lead */
    {S(SQR, SQR), .pw = {.15f, .5f}, .coarse = {0, -12}, .lvl = {.7f, .3f}, .ftype = XA_LPF24, .cut = 1600, .res = .15f,
     .fenv_amt = 1.2f, .fkey = .5f, .drive = 1.6f, .fe = ENV(.005f, .4f, .5f, .3f), .ae = ENV(.003f, .2f, .9f, .2f),
     .lfo_hz = 6.f, .lfo_pw = .1f, .legato = 1, .porta = .02f, .vel = .3f, .level = .7f},         /* 110 Thin Pulse */
    {S(SAW, NOISE), .lvl = {.7f, .12f}, .ftype = XA_BPF, .cut = 1200, .res = .55f, .fenv_amt = 2.0f, .fkey = .6f,
     .fvel = 1.f, .drive = 2.0f, .fe = ENV(.08f, .5f, .4f, .3f), .ae = ENV(.03f, .3f, .85f, .25f), .lfo_hz = 4.8f,
     .lfo_pitch = .1f, .legato = 1, .porta = .03f, .vel = .4f, .level = 1.5f},                     /* 111 Breath Lead */
    {S(SAW, SAW), .fine = {-12, 12}, .coarse = {0, -12}, .lvl = {.6f, .6f}, .ftype = XA_LPF24, .cut = 600, .res = .4f,
     .fenv_amt = 3.0f, .fkey = .5f, .fvel = .8f, .drive = 3.5f, .fe = ENV(.005f, .7f, .35f, .3f),
     .ae = ENV(.004f, .3f, .9f, .3f), .lfo_hz = 5.f, .porta = .05f, .legato = 1, .vel = .3f, .level = .55f}, /* 112 Fat Lead */

    /* ---- XA Sync / X-Mod ---- */
    {S(SAW, SAW), .coarse = {0, 7}, .lvl = {.3f, .8f}, .sync = 1, .sweep = 24, .ftype = XA_LPF24, .cut = 2500, .res = .15f,
     .fenv_amt = 1.0f, .fkey = .4f, .drive = 1.8f, .fe = ENV(.002f, .7f, .2f, .4f), .ae = ENV(.003f, .3f, .9f, .25f),
     .lfo_hz = 5.f, .porta = .03f, .legato = 1, .vel = .3f, .level = .6f},                        /* 113 Sync Lead */
    {S(SQR, SAW), .pw = {.5f, .5f}, .coarse = {0, 12}, .lvl = {.2f, .8f}, .sync = 1, .sweep = 19, .ftype = XA_LPF24,
     .cut = 2000, .res = .2f, .fenv_amt = .8f, .fkey = .4f, .drive = 1.8f, .fe = ENV(.9f, 1.5f, .6f, .6f),
     .ae = ENV(.005f, .3f, .9f, .25f), .lfo_hz = .25f, .lfo_pitch = 0, .vel = .3f, .level = .6f},  /* 114 Sync Sweep */
    {S(SAW, SAW), .coarse = {0, 0}, .lvl = {.3f, .8f}, .sync = 1, .sweep = 36, .ftype = XA_LPF24, .cut = 1500, .res = .3f,
     .fenv_amt = 2.0f, .fkey = .4f, .fvel = 1.f, .drive = 2.2f, .fe = ENV(.001f, .25f, .0f, .15f),
     .ae = ENV(.001f, .35f, .3f, .2f), .vel = .5f, .level = .6f},                                 /* 115 Sync Stab */
    {S(SIN, SIN), .coarse = {0, 19}, .fine = {0, 5}, .lvl = {.4f, .1f}, .ring = .9f, .ftype = XA_LPF12, .cut = 5000,
     .res = .0f, .fkey = .2f, .drive = 1.2f, .fe = ENV(.001f, .5f, .3f, .4f), .ae = ENV(.001f, 1.2f, .0f, .8f),
     .vel = .5f, .level = 1.0f},                                                                  /* 116 Ring Bell */
    {S(SQR, TRI), .pw = {.5f, .5f}, .coarse = {0, 5}, .lvl = {.3f, .2f}, .ring = .8f, .ftype = XA_LPF24, .cut = 1800,
     .res = .35f, .fenv_amt = 1.5f, .fkey = .4f, .drive = 1.8f, .fe = ENV(.005f, .6f, .3f, .3f),
     .ae = ENV(.005f, .4f, .8f, .3f), .lfo_hz = 5.f, .legato = 1, .porta = .03f, .vel = .3f, .level = .8f}, /* 117 Ring Lead */
    {S(SAW, SIN), .coarse = {0, 7}, .lvl = {.7f, .0f}, .xmod = .6f, .ftype = XA_LPF24, .cut = 1200, .res = .25f,
     .fenv_amt = 2.0f, .fkey = .5f, .drive = 2.0f, .fe = ENV(.002f, .5f, .3f, .3f), .ae = ENV(.003f, .3f, .85f, .25f),
     .vel = .4f, .level = .65f},                                                                  /* 118 X-Mod Growl */
    {S(TRI, SQR), .pw = {.5f, .5f}, .coarse = {0, -5}, .lvl = {.8f, .0f}, .xmod = .9f, .ftype = XA_HPF, .cut = 250,
     .res = .3f, .fenv_amt = 1.5f, .fkey = .3f, .drive = 1.5f, .fe = ENV(.001f, .4f, .2f, .3f),
     .ae = ENV(.001f, .5f, .6f, .3f), .vel = .5f, .level = .75f},                                 /* 119 X-Mod Metal */
    {S(SAW, SAW), .coarse = {0, 12}, .lvl = {.3f, .7f}, .sync = 1, .xmod = .3f, .sweep = 20, .ftype = XA_LPF24,
     .cut = 1800, .res = .35f, .fenv_amt = 1.0f, .fkey = .4f, .drive = 2.5f, .fe = ENV(.3f, .9f, .4f, .6f),
     .ae = ENV(.01f, .4f, .9f, .4f), .lfo_hz = 4.5f, .lfo_cut = .3f, .legato = 1, .porta = .04f, .vel = .3f,
     .level = .55f},                                                                              /* 120 Sync Scream */

    /* ---- XA Mono ---- */
    {S(SAW, SAW), .fine = {-5, 5}, .lvl = {.65f, .65f}, .ftype = XA_LPF24, .cut = 500, .res = .1f, .fenv_amt = 2.5f,
     .fkey = .6f, .fvel = 1.2f, .drive = 1.8f, .fe = ENV(.06f, .4f, .5f, .2f), .ae = ENV(.03f, .3f, .9f, .2f),
     .lfo_hz = 5.f, .vel = .5f, .level = .65f},                                                   /* 121 Mono Brass */
    {S(SQR, SAW), .pw = {.5f, .5f}, .coarse = {0, 12}, .lvl = {.6f, .3f}, .ftype = XA_LPF24, .cut = 700, .res = .2f,
     .fenv_amt = 4.0f, .fkey = .6f, .fvel = 1.f, .drive = 1.6f, .fe = ENV(.001f, .2f, .0f, .2f),
     .ae = ENV(.001f, .4f, .0f, .3f), .vel = .6f, .level = .9f},                                  /* 122 Mono Pluck */
    {S(TRI, SQR), .pw = {.5f, .5f}, .coarse = {0, 12}, .lvl = {.7f, .2f}, .ftype = XA_LPF24, .cut = 1500, .res = .1f,
     .fenv_amt = 2.0f, .fkey = .5f, .fvel = 1.f, .drive = 1.3f, .fe = ENV(.001f, .15f, .0f, .1f),
     .ae = ENV(.001f, .25f, .0f, .15f), .vel = .6f, .level = 1.0f},                               /* 123 Mono Perc */
    {S(SAW, SQR), .pw = {.5f, .4f}, .fine = {0, 6}, .lvl = {.6f, .5f}, .ftype = XA_LPF24, .cut = 300, .res = .5f,
     .fenv_amt = 3.0f, .fkey = .5f, .drive = 2.0f, .fe = ENV(.8f, 1.5f, .3f, 1.0f), .ae = ENV(.4f, .5f, .9f, .8f),
     .lfo_hz = .3f, .lfo_cut = .5f, .lfo_pw = .1f, .vel = .2f, .level = .7f},                     /* 124 Slow Filter */
    {S(NOISE, SIN), .lvl = {.8f, .0f}, .ftype = XA_BPF, .cut = 800, .res = .85f, .fenv_amt = 3.0f, .fkey = 1.f,
     .drive = 1.5f, .fe = ENV(.001f, .3f, .2f, .3f), .ae = ENV(.001f, .5f, .4f, .3f), .vel = .5f, .level = 1.6f}, /* 125 Noise Tone */
    {S(SIN, NOISE), .coarse = {0, 0}, .lvl = {.9f, .3f}, .ftype = XA_LPF24, .cut = 150, .res = .3f, .fenv_amt = 5.0f,
     .fvel = 1.f, .drive = 2.5f, .sweep = 0, .fe = ENV(.001f, .06f, .0f, .05f), .ae = ENV(.001f, .35f, .0f, .2f),
     .vel = .6f, .level = 1.0f},                                                                  /* 126 Analog Kick */
    {S(SQR, SQR), .pw = {.5f, .5f}, .coarse = {0, 24}, .lvl = {.5f, .3f}, .ring = .4f, .ftype = XA_HPF, .cut = 600,
     .res = .4f, .fenv_amt = 3.0f, .drive = 2.0f, .fe = ENV(.001f, 2.0f, .0f, 1.0f), .ae = ENV(.001f, 2.0f, .0f, 1.0f),
     .lfo_hz = 7.f, .lfo_pitch = 2.f, .vel = .3f, .level = .7f},                                  /* 127 Zap FX */
    {S(SAW, SAW), .coarse = {0, -12}, .fine = {0, 15}, .lvl = {.6f, .6f}, .xmod = .15f, .ftype = XA_LPF24, .cut = 250,
     .res = .6f, .fenv_amt = 2.0f, .drive = 4.0f, .fe = ENV(1.5f, 2.0f, .5f, 1.5f), .ae = ENV(.8f, 1.0f, .9f, 1.5f),
     .lfo_hz = .15f, .lfo_cut = 1.0f, .vel = .2f, .level = .55f},                                 /* 128 Drone */
};

#undef S
#undef ENV

static const char *const XA_NAME[XA_NPROG] = {
    "Saw Bass", "Acid Line", "Sub Square", "Pluck Bass", "PWM Bass", "Fifth Growl", "Sync Bass", "Round Bass",
    "Twin Saw", "Square Lead", "Reso Lead", "Whistle", "Fifth Lead", "Thin Pulse", "Breath Lead", "Fat Lead",
    "Sync Lead", "Sync Sweep", "Sync Stab", "Ring Bell", "Ring Lead", "X-Mod Growl", "X-Mod Metal", "Sync Scream",
    "Mono Brass", "Mono Pluck", "Mono Perc", "Slow Filter", "Noise Tone", "Analog Kick", "Zap FX", "Drone",
};
static const char *const XA_FAMILY[XA_NPROG / 8] = {"XA Bass", "XA Lead", "XA Sync", "XA Mono"};
