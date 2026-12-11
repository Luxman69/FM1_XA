/* SPDX-License-Identifier: GPL-3.0-only */
/* FM1-LA sound engine: Linear Arithmetic synthesis (la_types.h), behind FM1-GM's engine interface
 * (gm.h), so the sequencer, the UI, the song store and the MIDI all work unchanged: a program change
 * picks one of 128 LA patches (la_patches.h, 16 families of 8) instead of a General MIDI sound.
 * One compilation unit, -O2 (tools/build.py O2_UNITS).
 *
 * A melodic voice is one TONE: two partials, each a band-limited synth oscillator through a resonant
 * low-pass (TVF), or a PCM sample / cyclic wave (la_pcm.h, made from scratch by tools/gen_la_pcm.py),
 * each through its five-stage TVA; the structure may ring-modulate the second by the first. A DUAL
 * patch takes two voices a key (upper and lower tone, detuned apart). One stereo chorus and one reverb
 * on the mix, sent to per patch. Channel 10 is a synthesized drum kit (GM note map).
 *
 * The render works in chunks of up to GM_CHUNK frames: per chunk each voice works out its pitch,
 * envelopes, LFOs and filter coefficients once, then runs tight per-sample loops, the amplitudes
 * ramped linearly across the chunk. Floats only, no libm (fastmath.h). */
#include "gm.h"
#include "fastmath.h"
#include "la_types.h"
#include "la_pcm.h"
#include "la_patches.h"
#include "xa_patches.h"

volatile float gm_ch_level[GM_NCH];
volatile uint8_t gm_voices_used, gm_drums_used;
volatile uint8_t gm_ch_prog[GM_NCH];
volatile uint8_t gm_voice_max = GM_NVOICE_DEF;
volatile uint32_t gm_resets;

#define INV_SR (1.0f / GM_SR)
#define MASTER 0.75f                            /* the mix level (the patches evened out by tools/la_level.py) */
#define DRUM_MASTER 0.55f

/* 0..100 -> seconds: 0 is at once, 1 a millisecond, 50 0.14 s, 70 1 s, 100 ~20 s */
static inline float la_time(uint32_t x) { return x ? 0.001f * fm_exp2f((float)x * 0.143f) : 0.0f; }
/* 0..100 -> Hz: 0.1 .. ~12 */
static inline float la_rate(uint32_t x) { return 0.1f * fm_exp2f((float)x * 0.069f); }
static inline float midi_hz(float semi) { return 440.0f * fm_exp2f((semi - 69.0f) * (1.0f / 12.0f)); }

/* ------------------------------------------------------------ channels --- */
typedef struct {
    uint8_t prog, vol, expr, pan, mod, sus, rev, bend_range;
    uint8_t rpn_msb, rpn_lsb, cho, at;
    int16_t bend;                               /* -8192 .. 8191 */
    float lvl;                                  /* metering */
} chan_t;
static chan_t ch[GM_NCH];

/* FM1-XA: programs 97..128 are the analog patches, one monophonic part per channel (xa_analog.h) */
static xa_part_t xa[GM_NCH] GM_POOL;
static uint8_t xa_held[GM_NCH][XA_STACK], xa_nheld[GM_NCH];    /* keys let go while the sustain pedal holds */
static float xa_buf[GM_CHUNK];
static inline int prog_xa(int p) { return (p & 127) >= XA_BASE; }
/* an LA patch: programs 1..96 (la_patches.h holds only those); anything else falls back to the first */
static inline const la_patch_t *la_patch(int p) { p &= 127; return &LA_PATCH[p < LA_NPATCH ? p : 0]; }
static inline int is_xa(int c) { return c != GM_DRUM_CH && prog_xa(ch[c].prog); }

static void chan_reset_ctl(chan_t *c)
{
    c->expr = 127;
    c->mod = 0;
    c->sus = 0;
    c->bend = 0;
    c->at = 0;
    c->rpn_msb = c->rpn_lsb = 127;
}

static void chan_defaults(chan_t *c)
{
    c->prog = 0;
    c->vol = 100;
    c->pan = 64;
    c->rev = 40;                                /* CC91 40 (the sequencer's default): the patch's own reverb */
    c->cho = 64;                                /* CC93 64: the patch's own chorus level */
    c->bend_range = 2;
    chan_reset_ctl(c);
}

static inline float chan_gain(const chan_t *c)
{
    float v = (float)c->vol * (1.0f / 127.0f), e = (float)c->expr * (1.0f / 127.0f);
    return v * v * e * e;
}

static void pan_gains(int32_t pan, float *l, float *r)  /* 0 .. 127, equal power */
{
    float p = (float)(pan < 0 ? 0 : pan > 127 ? 127 : pan) * (1.0f / 127.0f);
    *l = fm_sin_turns((1.0f - p) * 0.25f);
    *r = fm_sin_turns(p * 0.25f);
}

/* ---------------------------------------------------------- envelopes --- */
/* five stages: L0 -T1-> L1 -T2-> L2 -T3-> L3 -T4-> SUS (held while the key is), then -T5-> END */
enum { EG_REL = 5, EG_DONE = 6 };
typedef struct {
    float lvl, step;                            /* now (0..1); per frame */
    float from;                                 /* the level the segment started at (the envelope view) */
    uint8_t seg;
} eg_t;

static void eg_seg(eg_t *e, const la_env_t *d, float ts)  /* start segment e->seg from where it is */
{
    float t, target;
    while (e->seg < 4 || e->seg == EG_REL) {
        e->from = e->lvl;
        target = (float)d->l[e->seg == EG_REL ? 5 : e->seg + 1] * 0.01f;
        t = la_time(d->t[e->seg == EG_REL ? 4 : e->seg]) * ts * GM_SR;
        if (t >= 1.0f) {
            e->step = (target - e->lvl) / t;
            return;
        }
        e->lvl = target;                        /* no time: there at once, on to the next */
        e->seg = e->seg == EG_REL ? EG_DONE : (uint8_t)(e->seg + 1);
    }
    e->step = 0.0f;
}

static void eg_start(eg_t *e, const la_env_t *d, float ts)
{
    e->lvl = (float)d->l[0] * 0.01f;
    e->seg = 0;
    eg_seg(e, d, ts);
}

static void eg_release(eg_t *e, const la_env_t *d, float ts)
{
    if (e->seg >= EG_REL)
        return;
    e->seg = EG_REL;
    eg_seg(e, d, ts);
}

/* n frames on: the level at the end of them */
static float eg_run(eg_t *e, const la_env_t *d, float ts, uint32_t n)
{
    if (e->seg < 4 || e->seg == EG_REL) {
        float target = (float)d->l[e->seg == EG_REL ? 5 : e->seg + 1] * 0.01f;
        e->lvl += e->step * (float)n;
        if ((e->step >= 0.0f && e->lvl >= target) || (e->step <= 0.0f && e->lvl <= target)) {
            e->lvl = target;
            e->seg = e->seg == EG_REL ? EG_DONE : (uint8_t)(e->seg + 1);
            eg_seg(e, d, ts);
        }
    }
    return e->lvl;
}

/* --------------------------------------------------------------- voices --- */
typedef struct {
    float ph, inc;                              /* synth / wave: phase (turns), per frame */
    uint32_t pos;                               /* PCM: the point, and where between it and the next */
    float frac, ratio;
    float ic1, ic2;                             /* TVF state */
    float amp;                                  /* the TVA's output now */
    float vg;                                   /* level x velocity */
    eg_t f, a;
    uint8_t mip, ended;                         /* the wave's copy; a one-shot has played out */
} part_t;

enum { ST_FREE, ST_ON, ST_REL };
typedef struct {
    uint8_t st, ch, note, vel;
    uint8_t held, sus, layer;
    const la_tone_t *tn;
    float semi;                                 /* the key with its shift and the dual detune */
    float gl, gr, cho, rev;                     /* patch level x balance x pan; chorus and reverb sends */
    float ts;                                   /* envelope time scale (key follow) */
    float pe, pe_step;                          /* pitch envelope (10-cent units) */
    uint8_t pe_seg;
    float l1, l2, sec;                          /* LFO phases (turns); seconds since the note */
    uint32_t age;
    part_t p[2];
} voice_t;
static voice_t vo[GM_NVOICE] GM_POOL;
static uint32_t age_ctr;

/* load: over LOAD_HI % of the render's time, ECO (the chorus off, the oscillators without their
 * band-limiting corrections, the waves read without interpolation), until the renders have stayed under
 * LOAD_LO % for CALM renders (3 s). gm_shed stays for a render that is late even so. */
#define LOAD_HI 70u
#define LOAD_LO 45u
#define CALM 517u
static uint8_t eco;
static uint32_t calm;

int gm_load(uint32_t pct)
{
    if (pct > LOAD_HI) {
        calm = 0;
        if (!eco) {
            eco = 1;
            return 1;
        }
    } else if (eco && pct < LOAD_LO && ++calm >= CALM)
        eco = 0;
    else if (pct >= LOAD_LO)
        calm = 0;
    return 0;
}

/* ---------------------------------------------------------------- drums --- */
/* a synthesized kit: a tone (a sine whose pitch falls from f0 to f1) and a noise (white through a
 * band- or high-pass, or six detuned square waves for the cymbals), each with its own decay */
enum { DN_NONE, DN_HP, DN_BP, DN_METAL };
typedef struct {
    uint16_t f0, f1;                            /* tone: Hz at the hit, and where it settles */
    uint8_t sweep;                              /* ms for the fall */
    uint8_t tdec;                               /* tone decay, 10 ms units (to -60 dB) */
    uint8_t nmode, nfreq, ndec;                 /* noise: kind, filter (100 Hz units), decay (10 ms) */
    uint8_t tl, nl;                             /* levels */
    uint8_t clap, excl;                         /* three quick bursts; a choke group */
} drum_t;
static const drum_t DRUM[GM_DRUM_HI - GM_DRUM_LO + 1] = {
    /*35 Kick 2*/        {140, 45, 40, 40, DN_BP, 30, 2, 100, 20, 0, 0},
    /*36 Kick 1*/        {170, 50, 30, 32, DN_BP, 35, 2, 100, 25, 0, 0},
    /*37 Side Stick*/    {820, 760, 5, 4, DN_BP, 30, 3, 60, 80, 0, 0},
    /*38 Snare 1*/       {220, 180, 15, 12, DN_BP, 50, 20, 60, 90, 0, 0},
    /*39 Hand Clap*/     {0, 0, 0, 0, DN_BP, 12, 22, 0, 100, 1, 0},
    /*40 Snare 2*/       {250, 200, 10, 9, DN_HP, 30, 16, 50, 100, 0, 0},
    /*41 Low Floor Tom*/ {120, 80, 60, 50, DN_BP, 8, 4, 100, 20, 0, 0},
    /*42 Closed Hat*/    {0, 0, 0, 0, DN_METAL, 70, 6, 0, 80, 0, 1},
    /*43 High Floor Tom*/{140, 95, 60, 45, DN_BP, 9, 4, 100, 20, 0, 0},
    /*44 Pedal Hat*/     {0, 0, 0, 0, DN_METAL, 70, 5, 0, 60, 0, 1},
    /*45 Low Tom*/       {165, 110, 55, 40, DN_BP, 10, 4, 100, 20, 0, 0},
    /*46 Open Hat*/      {0, 0, 0, 0, DN_METAL, 70, 45, 0, 75, 0, 1},
    /*47 Low-Mid Tom*/   {190, 130, 50, 38, DN_BP, 11, 4, 100, 20, 0, 0},
    /*48 Hi-Mid Tom*/    {220, 150, 45, 35, DN_BP, 12, 4, 100, 20, 0, 0},
    /*49 Crash 1*/       {0, 0, 0, 0, DN_METAL, 50, 160, 0, 80, 0, 0},
    /*50 High Tom*/      {255, 175, 40, 32, DN_BP, 13, 4, 100, 20, 0, 0},
    /*51 Ride 1*/        {3000, 3000, 1, 40, DN_METAL, 60, 120, 12, 55, 0, 0},
    /*52 Chinese Cym.*/  {0, 0, 0, 0, DN_METAL, 35, 130, 0, 85, 0, 0},
    /*53 Ride Bell*/     {2400, 2400, 1, 80, DN_METAL, 60, 60, 45, 40, 0, 0},
    /*54 Tambourine*/    {0, 0, 0, 0, DN_HP, 80, 18, 0, 70, 1, 0},
    /*55 Splash*/        {0, 0, 0, 0, DN_METAL, 60, 80, 0, 80, 0, 0},
    /*56 Cowbell*/       {800, 800, 1, 25, DN_BP, 54, 20, 70, 40, 0, 0},
    /*57 Crash 2*/       {0, 0, 0, 0, DN_METAL, 45, 180, 0, 80, 0, 0},
    /*58 Vibraslap*/     {0, 0, 0, 0, DN_BP, 30, 90, 0, 70, 1, 0},
    /*59 Ride 2*/        {3300, 3300, 1, 30, DN_METAL, 65, 110, 10, 55, 0, 0},
    /*60 Hi Bongo*/      {420, 380, 10, 12, DN_BP, 40, 2, 100, 20, 0, 0},
    /*61 Low Bongo*/     {300, 270, 10, 15, DN_BP, 35, 2, 100, 20, 0, 0},
    /*62 Mute Hi Conga*/ {330, 310, 6, 6, DN_BP, 40, 3, 100, 40, 0, 0},
    /*63 Open Hi Conga*/ {330, 300, 10, 22, DN_BP, 40, 2, 100, 20, 0, 0},
    /*64 Low Conga*/     {230, 205, 12, 25, DN_BP, 30, 2, 100, 20, 0, 0},
    /*65 High Timbale*/  {520, 460, 8, 18, DN_BP, 60, 6, 80, 50, 0, 0},
    /*66 Low Timbale*/   {380, 330, 8, 22, DN_BP, 50, 6, 80, 50, 0, 0},
    /*67 High Agogo*/    {950, 950, 1, 20, DN_NONE, 0, 0, 90, 0, 0, 0},
    /*68 Low Agogo*/     {700, 700, 1, 22, DN_NONE, 0, 0, 90, 0, 0, 0},
    /*69 Cabasa*/        {0, 0, 0, 0, DN_HP, 90, 7, 0, 70, 0, 0},
    /*70 Maracas*/       {0, 0, 0, 0, DN_HP, 100, 5, 0, 70, 0, 0},
    /*71 Short Whistle*/ {2500, 2400, 20, 10, DN_NONE, 0, 0, 70, 0, 0, 0},
    /*72 Long Whistle*/  {2300, 2200, 40, 40, DN_NONE, 0, 0, 70, 0, 0, 0},
    /*73 Short Guiro*/   {0, 0, 0, 0, DN_BP, 35, 10, 0, 80, 1, 0},
    /*74 Long Guiro*/    {0, 0, 0, 0, DN_BP, 35, 30, 0, 80, 1, 0},
    /*75 Claves*/        {2500, 2500, 1, 6, DN_NONE, 0, 0, 90, 0, 0, 0},
    /*76 Hi Wood Block*/ {1800, 1700, 3, 6, DN_BP, 50, 1, 90, 30, 0, 0},
    /*77 Low Wood Block*/{1200, 1150, 3, 7, DN_BP, 40, 1, 90, 30, 0, 0},
    /*78 Mute Cuica*/    {600, 900, 30, 10, DN_NONE, 0, 0, 80, 0, 0, 0},
    /*79 Open Cuica*/    {500, 300, 60, 25, DN_NONE, 0, 0, 80, 0, 0, 0},
    /*80 Mute Triangle*/ {4200, 4200, 1, 8, DN_NONE, 0, 0, 50, 0, 0, 2},
    /*81 Open Triangle*/ {4200, 4200, 1, 90, DN_NONE, 0, 0, 50, 0, 0, 2},
};
static const char *const DRUM_NAME[GM_DRUM_HI - GM_DRUM_LO + 1] = {
    "Kick 2", "Kick 1", "Side Stick", "Snare 1", "Hand Clap", "Snare 2", "Low Floor Tom", "Closed Hat",
    "High Floor Tom", "Pedal Hat", "Low Tom", "Open Hat", "Low-Mid Tom", "Hi-Mid Tom", "Crash 1", "High Tom",
    "Ride 1", "China Cymbal", "Ride Bell", "Tambourine", "Splash", "Cowbell", "Crash 2", "Vibraslap", "Ride 2",
    "Hi Bongo", "Low Bongo", "Mute Hi Conga", "Open Hi Conga", "Low Conga", "High Timbale", "Low Timbale",
    "High Agogo", "Low Agogo", "Cabasa", "Maracas", "Short Whistle", "Long Whistle", "Short Guiro",
    "Long Guiro", "Claves", "Hi Wood Block", "Low Wood Block", "Mute Cuica", "Open Cuica", "Mute Triangle",
    "Open Triangle",
};

typedef struct {
    uint8_t on, note;
    const drum_t *d;
    float t, ph, ta, na, tk, nk, gain;          /* time; tone phase; tone / noise amplitude and decay a chunk */
    float mph[6];                               /* the metal's six squares */
    float ic1, ic2, a1, a2, a3, k;              /* the noise filter */
} drum_v;
static drum_v dr[GM_NDRUM] GM_POOL;
static uint32_t rnd = 0x1234567u;
static inline float rndf(void)                  /* white noise, -1 .. 1 */
{
    rnd ^= rnd << 13;
    rnd ^= rnd >> 17;
    rnd ^= rnd << 5;
    return (float)(int32_t)rnd * (1.0f / 2147483648.0f);
}

/* -------------------------------------------------------- the effects --- */
/* reverb (Freeverb-style: four combs, two all-passes per side) */
#define NCOMB 4
static const uint16_t COMB_LEN[NCOMB] = {1116, 1188, 1277, 1356};
static const uint16_t AP_LEN[4] = {556, 441, 579, 421};
static float comb_buf[1116 + 1188 + 1277 + 1356] GM_POOL;
static float ap_buf[556 + 441 + 579 + 421] GM_POOL;
static float comb_z[NCOMB];
static uint16_t comb_i[NCOMB], ap_i[4];
static float *comb_p[NCOMB], *ap_p[4];
/* chorus: one delay line, two taps swept in quadrature (left / right) */
#define CHO_LEN 1024
static float cho_buf[CHO_LEN] GM_POOL;
static uint32_t cho_w;
static float cho_ph;

/* ---------------------------------------------------------------- init --- */
void gm_init(void)
{
    int i;
    float *q;
    for (i = 0, q = comb_buf; i < NCOMB; i++) {
        comb_p[i] = q;
        q += COMB_LEN[i];
    }
    for (i = 0, q = ap_buf; i < 4; i++) {
        ap_p[i] = q;
        q += AP_LEN[i];
    }
    gm_reset();
}

void gm_panic(void)
{
    int i;
    for (i = 0; i < GM_NVOICE; i++)
        vo[i].st = ST_FREE;
    for (i = 0; i < GM_NDRUM; i++)
        dr[i].on = 0;
    for (i = 0; i < GM_NCH; i++) {
        xa_init(&xa[i], &XA_PATCH[prog_xa(ch[i].prog) ? (ch[i].prog & 127) - XA_BASE : 0]);
        xa_nheld[i] = 0;
    }
    for (i = 0; i < (int)(sizeof comb_buf / sizeof comb_buf[0]); i++)
        comb_buf[i] = 0.0f;
    for (i = 0; i < (int)(sizeof ap_buf / sizeof ap_buf[0]); i++)
        ap_buf[i] = 0.0f;
    for (i = 0; i < CHO_LEN; i++)
        cho_buf[i] = 0.0f;
    for (i = 0; i < NCOMB; i++)
        comb_z[i] = 0.0f;
}

void gm_reset(void)
{
    int i;
    for (i = 0; i < GM_NCH; i++) {
        chan_defaults(&ch[i]);
        gm_ch_prog[i] = 0;
    }
    gm_panic();
}

const char *gm_prog_name(int p) { p &= 127; return prog_xa(p) ? XA_NAME[p - XA_BASE] : LA_NAME[p < LA_NPATCH ? p : 0]; }
const char *gm_family_name(int p)
{
    p &= 127;
    return prog_xa(p) ? XA_FAMILY[(p - XA_BASE) >> 3] : LA_FAMILY[p < LA_NPATCH ? p >> 3 : 0];
}
int gm_prog_struct(int p, int *upper, int *lower)
{
    const la_patch_t *pa = la_patch(p);
    if (prog_xa(p)) {                           /* an analog patch: no LA structure to draw */
        *upper = *lower = 0;
        return LA_WHOLE;
    }
    *upper = pa->up.structure;
    *lower = pa->mode == LA_WHOLE ? 0 : pa->lo.structure;
    return pa->mode;
}

static int louder(const la_tone_t *t) { return t->p[1].lvl > t->p[0].lvl ? 1 : 0; }

int gm_env_now(int c, int *seg, float *frac, float *lvl, int *tone, int *part)
{
    int i, best = -1;
    uint32_t newest = 0;
    if (c >= 0 && c < GM_NCH && is_xa(c)) {     /* an analog part: its amp ADSR */
        const xa_part_t *x = &xa[c];
        const xa_adsr_t *d = &x->p->ae;
        float target;
        if (!xa_sounding(x))
            return 0;
        *tone = 0;
        *part = 0;
        *lvl = x->ae.lvl;
        switch (x->ae.st) {
        case XA_ATK: *seg = 0; *frac = x->ae.lvl; break;
        case XA_DEC:
            *seg = 1;
            target = d->s;
            *frac = 1.0f - target < 0.001f ? 1.0f : fm_clampf((1.0f - x->ae.lvl) / (1.0f - target), 0.0f, 1.0f);
            break;
        case XA_SUS: *seg = 4; *frac = 0.0f; break;
        default:
            *seg = 5;
            *frac = x->ae.from < 0.001f ? 1.0f : fm_clampf(1.0f - x->ae.lvl / x->ae.from, 0.0f, 1.0f);
            break;
        }
        return 1;
    }
    for (i = 0; i < GM_NVOICE; i++)             /* the newest voice sounding on the channel */
        if (vo[i].st != ST_FREE && vo[i].ch == c && (best < 0 || (int32_t)(vo[i].age - newest) > 0)) {
            best = i;
            newest = vo[i].age;
        }
    if (best < 0)
        return 0;
    {
        const voice_t *v = &vo[best];
        int p = louder(v->tn);
        const eg_t *e = &v->p[p].a;
        const la_env_t *d = &v->tn->p[p].tva;
        float target, span;
        *tone = v->layer;
        *part = p;
        *seg = e->seg > EG_REL ? EG_REL : e->seg;
        *lvl = e->lvl;
        if (e->seg == 4) {
            *frac = 0.0f;
            return 1;
        }
        target = (float)d->l[e->seg >= EG_REL ? 5 : e->seg + 1] * 0.01f;
        span = target - e->from;
        *frac = e->seg > EG_REL ? 1.0f : span > 0.001f || span < -0.001f ? fm_clampf((e->lvl - e->from) / span, 0.0f, 1.0f) : 1.0f;
        return 1;
    }
}

void gm_env_shape(int prog, int tone, int part, uint8_t t[5], uint8_t l[6])
{
    const la_patch_t *pa = la_patch(prog);
    const la_env_t *d = &(tone ? &pa->lo : &pa->up)->p[part & 1].tva;
    int i;
    if (prog_xa(prog)) {                        /* an analog patch: A, D, then sustain, R; on the LA time scale */
        const xa_adsr_t *e = &XA_PATCH[(prog & 127) - XA_BASE].ae;
        float tt[3] = {e->a, e->d, e->r};
        uint8_t ts[3];
        for (i = 0; i < 3; i++)                 /* the inverse of la_time: 0.001 * 2^(x * 0.143) s */
            ts[i] = tt[i] < 0.001f ? 0 : (uint8_t)fm_clampf(fm_log2f(tt[i] * 1000.0f) * (1.0f / 0.143f), 1.0f, 100.0f);
        t[0] = ts[0];
        t[1] = ts[1];
        t[2] = t[3] = 0;
        t[4] = ts[2];
        l[0] = 0;
        l[1] = 100;
        l[2] = l[3] = l[4] = (uint8_t)(e->s * 100.0f);
        l[5] = 0;
        return;
    }
    for (i = 0; i < 5; i++)
        t[i] = d->t[i];
    for (i = 0; i < 6; i++)
        l[i] = d->l[i];
}
const char *gm_drum_name(int n) { return n >= GM_DRUM_LO && n <= GM_DRUM_HI ? DRUM_NAME[n - GM_DRUM_LO] : ""; }

/* -------------------------------------------------------------- notes --- */
static voice_t *voice_alloc(int c, int note, int layer)
{
    int i, best = -1, nv = gm_voice_max;
    float bl = 1e9f;
    if (nv < 8 || nv > GM_NVOICE)
        nv = GM_NVOICE_DEF;
    for (i = 0; i < GM_NVOICE; i++)             /* the same key again: restrike its voice */
        if (vo[i].st != ST_FREE && vo[i].ch == c && vo[i].note == note && vo[i].layer == layer)
            return &vo[i];
    for (i = 0; i < nv; i++)
        if (vo[i].st == ST_FREE)
            return &vo[i];
    for (i = 0; i < nv; i++) {                  /* the quietest released voice */
        float a = vo[i].p[0].amp + vo[i].p[1].amp;
        if ((vo[i].st == ST_REL || (!vo[i].held && !vo[i].sus)) && a < bl) {
            bl = a;
            best = i;
        }
    }
    if (best < 0) {                             /* else the oldest */
        uint32_t old = 0;
        for (i = 0; i < nv; i++)
            if (age_ctr - vo[i].age >= old) {
                old = age_ctr - vo[i].age;
                best = i;
            }
    }
    return &vo[best];
}

static int part_is_pcm(const la_partial_t *p) { return p->src >= LA_SMPL; }

static void part_start(voice_t *v, part_t *s, const la_partial_t *p, int fresh)
{
    float vn = (float)v->vel * (1.0f / 127.0f), av = (float)p->avel * 0.01f;
    if (fresh) {
        s->ic1 = s->ic2 = 0.0f;
        s->amp = 0.0f;
        s->ph = 0.0f;
    }
    s->pos = 0;
    s->frac = 0.0f;
    s->ended = 0;
    /* level x velocity: sensitivity 0 = always full, 100 = a square law on the velocity */
    s->vg = (float)p->lvl * 0.01f * (1.0f - av + av * vn * vn);
    eg_start(&s->f, &p->tvf, v->ts);
    eg_start(&s->a, &p->tva, v->ts);
}

static void pe_seg(voice_t *v)                  /* the pitch envelope's next segment */
{
    const la_tone_t *t = v->tn;
    for (;;) {
        float target, tm;
        if (v->pe_seg >= 3 && v->pe_seg != 4) {
            v->pe_step = 0.0f;
            return;
        }
        target = (float)t->pe_l[v->pe_seg == 4 ? 3 : v->pe_seg + 1];
        tm = la_time(t->pe_t[v->pe_seg == 4 ? 2 : v->pe_seg]) * GM_SR;
        if (v->pe_seg == 2) {                   /* L2 is held while the key is */
            v->pe_step = 0.0f;
            return;
        }
        if (tm >= 1.0f) {
            v->pe_step = (target - v->pe) / tm;
            return;
        }
        v->pe = target;
        v->pe_seg = v->pe_seg == 4 ? 5 : (uint8_t)(v->pe_seg + 1);
    }
}

static void voice_start(voice_t *v, const la_patch_t *pa, const la_tone_t *t, int c, int note, int vel,
                        int layer, float semi, float g, float pan)
{
    int fresh = v->st == ST_FREE || v->tn != t, i;
    float pl, pr;
    v->tn = t;
    v->ch = (uint8_t)c;
    v->note = (uint8_t)note;
    v->vel = (uint8_t)vel;
    v->layer = (uint8_t)layer;
    v->held = 1;
    v->sus = 0;
    v->age = ++age_ctr;
    v->semi = semi;
    v->ts = fm_exp2f((float)(60 - note) * (1.0f / 48.0f));   /* a quarter octave faster an octave up */
    pan_gains((int32_t)(64.0f + pan * 63.0f), &pl, &pr);
    v->gl = g * pl * 1.41421f;
    v->gr = g * pr * 1.41421f;
    v->cho = (float)pa->chorus * 0.01f;
    v->rev = (float)pa->reverb * 0.01f;
    v->pe = (float)t->pe_l[0];
    v->pe_seg = 0;
    pe_seg(v);
    if (fresh)
        v->l2 = 0.0f;
    v->l1 = 0.0f;                               /* the vibrato starts again after its delay */
    v->sec = 0.0f;
    for (i = 0; i < 2; i++)
        part_start(v, &v->p[i], &t->p[i], fresh);
    v->st = ST_ON;
}

static void voice_release(voice_t *v)
{
    int i;
    v->st = ST_REL;
    v->held = v->sus = 0;
    for (i = 0; i < 2; i++) {
        eg_release(&v->p[i].a, &v->tn->p[i].tva, v->ts);
        eg_release(&v->p[i].f, &v->tn->p[i].tvf, v->ts);
    }
    if (v->pe_seg < 4) {
        v->pe_seg = 4;
        pe_seg(v);
    }
}

static void note_on(int c, int note, int vel)
{
    const chan_t *cp = &ch[c];
    const la_patch_t *pa = la_patch(cp->prog);
    float lvl = (float)pa->level * 0.01f, spread = (float)pa->spread * 0.01f, cents = (float)pa->detune * 0.01f;
    if (note > GM_NOTE_MAX)                     /* above C9: ignored */
        return;
    if (is_xa(c)) {
        int i, k;
        for (i = k = 0; i < xa_nheld[c]; i++)   /* played again: no longer only held by the pedal */
            if (xa_held[c][i] != note)
                xa_held[c][k++] = xa_held[c][i];
        xa_nheld[c] = (uint8_t)k;
        xa_note_on(&xa[c], note, vel);
        return;
    }
    switch (pa->mode) {
    case LA_DUAL: {
        float b = (float)pa->bal * 0.01f;
        if (b > 0.0f)
            voice_start(voice_alloc(c, note, 0), pa, &pa->up, c, note, vel, 0, (float)(note + pa->ushift) + cents,
                        lvl * fm_sqrtf(b) * 1.2f, -spread);
        if (b < 1.0f)
            voice_start(voice_alloc(c, note, 1), pa, &pa->lo, c, note, vel, 1, (float)(note + pa->lshift) - cents,
                        lvl * fm_sqrtf(1.0f - b) * 1.2f, spread);
        break;
    }
    case LA_SPLIT:
        if (note < pa->split)
            voice_start(voice_alloc(c, note, 1), pa, &pa->lo, c, note, vel, 1, (float)(note + pa->lshift), lvl,
                        spread);
        else
            voice_start(voice_alloc(c, note, 0), pa, &pa->up, c, note, vel, 0, (float)(note + pa->ushift), lvl,
                        -spread);
        break;
    default:
        voice_start(voice_alloc(c, note, 0), pa, &pa->up, c, note, vel, 0, (float)(note + pa->ushift), lvl, 0.0f);
        break;
    }
}

static void note_off(int c, int note)
{
    int i;
    if (is_xa(c)) {
        if (ch[c].sus) {                        /* the pedal holds it */
            if (xa_nheld[c] < XA_STACK)
                xa_held[c][xa_nheld[c]++] = (uint8_t)note;
        } else
            xa_note_off(&xa[c], note);
        return;
    }
    for (i = 0; i < GM_NVOICE; i++) {
        voice_t *v = &vo[i];
        if (v->st != ST_ON || v->ch != c || v->note != note || !v->held)
            continue;
        if (ch[c].sus) {
            v->held = 0;
            v->sus = 1;
        } else
            voice_release(v);
    }
}

void gm_shed(void)
{
    int i, q = -1;
    float ql = 1e9f;
    for (i = 0; i < GM_NVOICE; i++)
        if (vo[i].st != ST_FREE) {
            float a = (vo[i].p[0].amp + vo[i].p[1].amp) * (vo[i].gl + vo[i].gr);
            if (a < ql) {
                ql = a;
                q = i;
            }
        }
    if (q >= 0)
        vo[q].st = ST_FREE;                     /* the quietest: gone (it was the quietest: a tick at most) */
}

static void sustain_off(int c)
{
    int i;
    for (i = 0; i < xa_nheld[c]; i++)
        xa_note_off(&xa[c], xa_held[c][i]);
    xa_nheld[c] = 0;
    for (i = 0; i < GM_NVOICE; i++)
        if (vo[i].st == ST_ON && vo[i].ch == c && vo[i].sus)
            voice_release(&vo[i]);
}

static void chan_off(int c, int now)            /* all notes off (release), or all sound off (now) */
{
    int i;
    xa_nheld[c] = 0;
    if (now)
        xa_silence(&xa[c]);
    else
        xa_release(&xa[c]);
    for (i = 0; i < GM_NVOICE; i++)
        if (vo[i].st != ST_FREE && vo[i].ch == c) {
            if (now)
                vo[i].st = ST_FREE;
            else if (vo[i].st == ST_ON)
                voice_release(&vo[i]);
        }
    if (c == GM_DRUM_CH && now)
        for (i = 0; i < GM_NDRUM; i++)
            dr[i].on = 0;
}

/* ---------------------------------------------------------------- drums --- */
static void drum_hit(int note, int vel)
{
    const drum_t *d;
    drum_v *x = 0;
    float vn = (float)vel * (1.0f / 127.0f), fc, g;
    int i;
    if (note < GM_DRUM_LO || note > GM_DRUM_HI)
        return;
    d = &DRUM[note - GM_DRUM_LO];
    for (i = 0; i < GM_NDRUM; i++) {
        if (!dr[i].on)
            continue;
        if (dr[i].note == note)
            x = &dr[i];                         /* the same drum again: that voice */
        else if (d->excl && dr[i].d->excl == d->excl)
            dr[i].nk = dr[i].tk = 0.3f;         /* the open hat stops when the closed one hits */
    }
    if (!x)
        for (i = 0; i < GM_NDRUM; i++)
            if (!dr[i].on) {
                x = &dr[i];
                break;
            }
    if (!x) {                                   /* the quietest */
        float q = 1e9f;
        for (i = 0; i < GM_NDRUM; i++)
            if (dr[i].ta + dr[i].na < q) {
                q = dr[i].ta + dr[i].na;
                x = &dr[i];
            }
    }
    x->on = 1;
    x->note = (uint8_t)note;
    x->d = d;
    x->t = 0.0f;
    x->ph = 0.0f;
    x->gain = vn * vn * DRUM_MASTER;
    x->ta = (float)d->tl * 0.01f;
    x->na = (float)d->nl * 0.01f;
    /* per-chunk decays: -60 dB in the given time */
    x->tk = d->tdec ? fm_exp2f(-9.96578f * (float)GM_CHUNK * INV_SR / ((float)d->tdec * 0.01f)) : 0.0f;
    x->nk = d->ndec ? fm_exp2f(-9.96578f * (float)GM_CHUNK * INV_SR / ((float)d->ndec * 0.01f)) : 0.0f;
    for (i = 0; i < 6; i++)
        x->mph[i] = (float)i * 0.17f;
    x->ic1 = x->ic2 = 0.0f;
    fc = (float)d->nfreq * 100.0f;
    if (fc > 0.42f * GM_SR)
        fc = 0.42f * GM_SR;
    if (fc < 40.0f)
        fc = 40.0f;
    g = fm_tanf(FM_PI * fc * INV_SR);
    x->k = d->nmode == DN_BP ? 0.7f : 1.2f;
    x->a1 = 1.0f / (1.0f + g * (g + x->k));
    x->a2 = g * x->a1;
    x->a3 = g * x->a2;
}

static float dsrc[GM_CHUNK];
static const float METAL_HZ[6] = {205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f};

static int drum_render(drum_v *x, float *ml, float *mr, float *mrev, uint32_t n)
{
    const drum_t *d = x->d;
    uint32_t j, i;
    float ta0 = x->ta, na0 = x->na, ta1, na1, dta, dna, f, inc, gain = x->gain;
    float k = (float)n * (1.0f / (float)GM_CHUNK);
    /* the decays were worked out for a whole chunk: a shorter one, in proportion (near enough) */
    ta1 = ta0 * (k >= 1.0f ? x->tk : 1.0f - (1.0f - x->tk) * k);
    na1 = na0 * (k >= 1.0f ? x->nk : 1.0f - (1.0f - x->nk) * k);
    if (d->clap && x->t < 0.03f) {              /* three bursts, 10 ms apart */
        float ph = x->t * 100.0f;
        ph -= fm_floorf(ph);
        na0 = na1 = (float)d->nl * 0.01f * (1.0f - ph * 0.8f);
    }
    dta = (ta1 - ta0) / (float)n;
    dna = (na1 - na0) / (float)n;
    f = (float)d->f1 + (float)(d->f0 - d->f1) * (d->sweep ? fm_exp2f(-x->t * 1442.7f / (float)d->sweep) : 0.0f);
    inc = f * INV_SR;
    for (j = 0; j < n; j++) {
        float s;
        if (d->nmode == DN_METAL) {
            s = 0.0f;
            for (i = 0; i < 6; i++) {
                x->mph[i] += METAL_HZ[i] * 1.7f * INV_SR;
                if (x->mph[i] >= 1.0f)
                    x->mph[i] -= 1.0f;
                s += x->mph[i] < 0.5f ? 0.3f : -0.3f;
            }
            s += 0.25f * rndf();
        } else
            s = d->nmode != DN_NONE ? rndf() : 0.0f;
        dsrc[j] = s;
    }
    if (d->nmode != DN_NONE) {                  /* band- or high-pass (TPT state-variable) */
        float ic1 = x->ic1, ic2 = x->ic2, a1 = x->a1, a2 = x->a2, a3 = x->a3, kk = x->k;
        int hp = d->nmode != DN_BP;
        for (j = 0; j < n; j++) {
            float v3 = dsrc[j] - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;
            dsrc[j] = hp ? dsrc[j] - kk * v1 - v2 : v1 * 1.5f;
        }
        x->ic1 = fm_flush(ic1);
        x->ic2 = fm_flush(ic2);
    }
    {
        float ph = x->ph, ta = ta0, na = na0;
        for (j = 0; j < n; j++) {
            float o;
            ph += inc;
            if (ph >= 1.0f)
                ph -= 1.0f;
            ta += dta;
            na += dna;
            o = (fm_sin_turns(ph) * ta + dsrc[j] * na) * gain;
            ml[j] += o;
            mr[j] += o;
            mrev[j] += o * 0.15f;
        }
        x->ph = ph;
    }
    x->ta = ta1;
    x->na = na1;
    x->t += (float)n * INV_SR;
    ch[GM_DRUM_CH].lvl += (ta1 + na1) * gain;
    if (ta1 < 1e-4f && na1 < 1e-4f && !(d->clap && x->t < 0.03f))
        x->on = 0;
    return x->on;
}

/* ---------------------------------------------------------------- MIDI --- */
void gm_midi(uint32_t st, uint32_t d1, uint32_t d2)
{
    int c = (int)(st & 15u);
    chan_t *cp = &ch[c];
    d1 &= 127u;
    d2 &= 127u;
    switch (st & 0xF0u) {
    case 0x90:
        if (d2 && c == GM_DRUM_CH)
            drum_hit((int)d1, (int)d2);
        else if (d2)
            note_on(c, (int)d1, (int)d2);
        else if (c != GM_DRUM_CH)              /* velocity 0 is a note off */
            note_off(c, (int)d1);
        break;
    case 0x80:
        if (c != GM_DRUM_CH)                   /* the drums ring out by themselves */
            note_off(c, (int)d1);
        break;
    case 0xB0:
        switch (d1) {
        case 1: cp->mod = (uint8_t)d2; break;
        case 6:                                /* data entry: RPN 0, the bend range */
            if (cp->rpn_msb == 0 && cp->rpn_lsb == 0)
                cp->bend_range = (uint8_t)(d2 > 24u ? 24u : d2);
            break;
        case 7: cp->vol = (uint8_t)d2; break;
        case 10: cp->pan = (uint8_t)d2; break;
        case 11: cp->expr = (uint8_t)d2; break;
        case 64:
            cp->sus = d2 >= 64u;
            if (!cp->sus)
                sustain_off(c);
            break;
        case 91: cp->rev = (uint8_t)d2; break;
        case 93: cp->cho = (uint8_t)d2; break;
        case 100: cp->rpn_lsb = (uint8_t)d2; break;
        case 101: cp->rpn_msb = (uint8_t)d2; break;
        case 120: chan_off(c, 1); break;
        case 121:
            chan_reset_ctl(cp);
            sustain_off(c);
            break;
        case 123: case 124: case 125: case 126: case 127:
            chan_off(c, 0);
            break;
        default: break;
        }
        break;
    case 0xC0:
        if (prog_xa((int)d1) != prog_xa(cp->prog))   /* analog <-> LA: what sounded stops */
            chan_off(c, 1);
        if (prog_xa((int)d1) && c != GM_DRUM_CH)
            xa[c].p = &XA_PATCH[d1 - XA_BASE];
        cp->prog = (uint8_t)d1;
        gm_ch_prog[c] = (uint8_t)d1;
        break;
    case 0xD0:                                 /* channel pressure: more vibrato, as the mod wheel */
        cp->at = (uint8_t)d1;
        break;
    case 0xE0:
        cp->bend = (int16_t)((int32_t)(d1 | d2 << 7) - 8192);
        break;
    default:
        break;
    }
}

/* -------------------------------------------------------------- render --- */
static float mix_l[GM_CHUNK], mix_r[GM_CHUNK], mix_rev[GM_CHUNK], mix_cho[GM_CHUNK];
static float ps[2][GM_CHUNK];                   /* the two partials' signals, before their TVAs */

static inline float blep(float t, float dt)     /* polyBLEP: the step's correction near a jump */
{
    if (t < dt) {
        t /= dt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt) {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}

/* one partial's source for n frames into out[]: the oscillator (and TVF) or the sample. lfo2 is LFO 2
 * now (-1..1); semi the pitch; fenv the TVF envelope (0..1). A one-shot that has played out gives
 * silence, and s->ended. */
static void part_source(voice_t *v, part_t *s, const la_partial_t *p, float semi, float lfo2, float fenv,
                        float *out, uint32_t n)
{
    uint32_t j;
    if (p->src == LA_SMPL) {
        const la_smp_t *sm = &LA_SMP[p->idx < LA_NSMP ? p->idx : 0];
        const int8_t *d = LA_PCM + sm->off;
        uint32_t pos = s->pos, len = sm->len, le = sm->le, ls = sm->ls;
        float frac = s->frac, inc = (LA_PCM_SR * INV_SR) * fm_exp2f((semi - (float)sm->root) * (1.0f / 12.0f));
        if (inc > 8.0f)
            inc = 8.0f;
        if (s->ended) {
            for (j = 0; j < n; j++)
                out[j] = 0.0f;
            return;
        }
        for (j = 0; j < n; j++) {
            uint32_t q;
            float a, b;
            if (pos + 1u >= len) {
                if (le) {
                    pos = ls + (pos - ls) % (le - ls);
                } else {
                    for (; j < n; j++)
                        out[j] = 0.0f;
                    s->ended = 1;
                    break;
                }
            }
            a = (float)LA_ULAW[(uint8_t)d[pos]];
            q = pos + 1u < len ? pos + 1u : le ? ls : pos;
            b = (float)LA_ULAW[(uint8_t)d[q]];
            out[j] = (a + (b - a) * frac) * (1.0f / 32768.0f);
            frac += inc;
            q = (uint32_t)frac;
            pos += q;
            frac -= (float)q;
        }
        s->pos = pos;
        s->frac = frac;
        return;
    }
    {
        float f = midi_hz(semi), inc, ph = s->ph;
        if (f > 0.45f * GM_SR)
            f = 0.45f * GM_SR;
        inc = f * INV_SR;
        if (p->src == LA_WAVE) {
            int m = 0;
            const int8_t *w;
            float fm = f * (1.0f / LA_WT_F0), len;
            while (m < LA_WT_NMIP - 1 && fm > 1.0f) {   /* the copy band-limited for this pitch */
                fm *= 0.5f;
                m++;
            }
            w = LA_WT_DATA + LA_WT_OFF[p->idx < LA_NWT ? p->idx : 0][m];
            len = (float)LA_WT_MLEN[m];                 /* its points (fewer for the higher copies) */
            if (eco)
                for (j = 0; j < n; j++) {
                    out[j] = (float)LA_ULAW[(uint8_t)w[(uint32_t)(ph * len)]] * (1.0f / 32768.0f);
                    ph += inc;
                    if (ph >= 1.0f)
                        ph -= 1.0f;
                }
            else
                for (j = 0; j < n; j++) {
                    float x = ph * len, a, b;
                    uint32_t i = (uint32_t)x;
                    x -= (float)i;
                    a = (float)LA_ULAW[(uint8_t)w[i]];
                    b = (float)LA_ULAW[(uint8_t)w[i + 1]];
                    out[j] = (a + (b - a) * x) * (1.0f / 32768.0f);
                    ph += inc;
                    if (ph >= 1.0f)
                        ph -= 1.0f;
                }
            s->ph = ph;
            return;
        }
        if (p->src == LA_SAW) {
            for (j = 0; j < n; j++) {
                float o = 2.0f * ph - 1.0f;
                if (!eco)
                    o -= blep(ph, inc);
                out[j] = o * 0.8f;
                ph += inc;
                if (ph >= 1.0f)
                    ph -= 1.0f;
            }
        } else {
            float pw = (float)p->pw * 0.01f + (float)p->pwm * 0.0045f * lfo2, ph2;
            pw = fm_clampf(pw, 0.04f, 0.96f);
            for (j = 0; j < n; j++) {
                float o = ph < pw ? 1.0f : -1.0f;
                if (!eco) {
                    ph2 = ph - pw;
                    if (ph2 < 0.0f)
                        ph2 += 1.0f;
                    o += blep(ph, inc) - blep(ph2, inc);
                }
                out[j] = o * 0.7f;
                ph += inc;
                if (ph >= 1.0f)
                    ph -= 1.0f;
            }
        }
        s->ph = ph;
        {   /* the TVF: a resonant low-pass (TPT state-variable), its cutoff in octaves above 20 Hz */
            float oct = (float)p->cut * 0.1f + (float)p->fenv * 0.1f * fenv
                        + (float)p->fkey * 0.01f * ((float)v->note - 60.0f) * (1.0f / 12.0f)
                        + (float)p->fvel * 0.04f * ((float)v->vel - 100.0f) * (1.0f / 127.0f)
                        + (float)p->flfo * 0.02f * lfo2;
            float fc, g, k, a1, a2, a3, ic1 = s->ic1, ic2 = s->ic2, comp;
            if (oct > 10.0f)
                oct = 10.0f;
            if (oct < 0.0f)
                oct = 0.0f;
            fc = 20.0f * fm_exp2f(oct);
            if (fc > 0.42f * GM_SR)
                fc = 0.42f * GM_SR;
            g = fm_tanf(FM_PI * fc * INV_SR);
            k = 2.0f - 1.96f * (float)p->res * 0.01f;      /* 1 / Q: 2 (none) .. 0.04 */
            comp = 0.5f + 0.5f * k;                        /* resonance up, the level held back */
            a1 = 1.0f / (1.0f + g * (g + k));
            a2 = g * a1;
            a3 = g * a2;
            for (j = 0; j < n; j++) {
                float v3 = out[j] - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
                ic1 = 2.0f * v1 - ic1;
                ic2 = 2.0f * v2 - ic2;
                out[j] = v2 * comp;
            }
            s->ic1 = fm_flush(ic1);
            s->ic2 = fm_flush(ic2);
        }
    }
}

/* the pitch envelope, n frames on (10-cent units) */
static void pe_run(voice_t *v, uint32_t n)
{
    float target;
    if (v->pe_seg == 2 || v->pe_seg == 3 || v->pe_seg >= 5)
        return;
    target = (float)v->tn->pe_l[v->pe_seg == 4 ? 3 : v->pe_seg + 1];
    v->pe += v->pe_step * (float)n;
    if ((v->pe_step >= 0.0f && v->pe >= target) || (v->pe_step <= 0.0f && v->pe <= target)) {
        v->pe = target;
        v->pe_seg = v->pe_seg == 4 ? 5 : (uint8_t)(v->pe_seg + 1);
        pe_seg(v);
    }
}

/* one voice (a tone) for n frames, added to the mix; 0 when it has finished */
static int voice_render(voice_t *v, uint32_t n)
{
    const la_tone_t *t = v->tn;
    const chan_t *c = &ch[v->ch];
    float dt = (float)n * INV_SR, lfo1, lfo2, vib, base, a0[2], a1[2], da[2], gain, gl, gr, cpan_l, cpan_r;
    int i, alive, on[2], ring = t->structure == 2 || t->structure == 4 || t->structure == 5 || t->structure == 7;
    uint32_t j;
    /* LFOs: 1 the vibrato (after its delay, faded in over as long again), 2 the PWM / TVF / tremolo */
    v->sec += dt;
    v->l1 += la_rate(t->lfo1_rate) * dt;
    v->l1 -= fm_floorf(v->l1);
    v->l2 += la_rate(t->lfo2_rate) * dt;
    v->l2 -= fm_floorf(v->l2);
    lfo2 = fm_sin_turns(v->l2);
    {
        float dl = la_time(t->lfo1_delay), fade = dl > 0.0f ? fm_clampf((v->sec - dl) / dl, 0.0f, 1.0f) : 1.0f;
        float depth = (float)t->lfo1_depth * (float)t->lfo1_depth * 0.0001f * fade      /* semitones */
                      + (float)(c->mod > c->at ? c->mod : c->at) * (0.5f / 127.0f);
        lfo1 = fm_sin_turns(v->l1);
        vib = depth * lfo1;
    }
    pe_run(v, n);
    base = v->semi + (float)c->bend * (float)c->bend_range * (1.0f / 8192.0f);
    for (i = 0; i < 2; i++) {
        const la_partial_t *p = &t->p[i];
        part_t *s = &v->p[i];
        float semi, fe, av;
        semi = 60.0f + (base - 60.0f) * (float)p->keyf * 0.01f + (float)p->coarse + (float)p->fine * 0.01f;
        if (p->penv)
            semi += v->pe * 0.1f;
        if (p->vib)
            semi += vib;
        if (!p->lvl && !(ring && i == 0)) {     /* a partial left out: nothing to make */
            for (j = 0; j < n; j++)
                ps[i][j] = 0.0f;
            a0[i] = a1[i] = da[i] = 0.0f;
            on[i] = 0;
            continue;
        }
        fe = part_is_pcm(p) ? 0.0f : eg_run(&s->f, &p->tvf, v->ts, n);
        part_source(v, s, p, semi, lfo2, fe, ps[i], n);
        av = eg_run(&s->a, &p->tva, v->ts, n);
        a0[i] = s->amp;
        a1[i] = av * av * s->vg * (1.0f - (float)p->alfo * 0.005f * (1.0f - lfo2));
        s->amp = a1[i];
        da[i] = (a1[i] - a0[i]) / (float)n;
        /* sounding: its TVA not finished (nor faded out for good), and its sample not played out */
        on[i] = !(s->a.seg >= 4 && av < 0.003f && (s->a.seg != 4 || p->tva.l[4] < 1)) && !s->ended;
    }
    /* a ring needs partial 1's signal as well as partial 2's TVA */
    alive = on[0] || (on[1] && !(ring && v->p[0].ended));
    gain = chan_gain(c) * MASTER;
    pan_gains(c->pan, &cpan_l, &cpan_r);
    gl = v->gl * gain * cpan_l * 1.41421f;
    gr = v->gr * gain * cpan_r * 1.41421f;
    {
        float x0 = a0[0], x1 = a0[1], cs = v->cho * (float)c->cho * (1.0f / 64.0f),
              rs = v->rev * (float)c->rev * (1.0f / 40.0f), sum = 0.0f;
        const float *s0 = ps[0], *s1 = ps[1];
        if (eco)
            cs = 0.0f;
        for (j = 0; j < n; j++) {
            float o;
            x0 += da[0];
            x1 += da[1];
            o = s0[j] * x0 + (ring ? s0[j] * s1[j] * 1.6f : s1[j]) * x1;
            mix_l[j] += o * gl;
            mix_r[j] += o * gr;
            mix_cho[j] += o * (gl + gr) * cs;
            mix_rev[j] += o * (gl + gr) * rs;
            sum += o < 0.0f ? -o : o;
        }
        ch[v->ch].lvl += sum * (gl + gr) * (1.0f / (float)GM_CHUNK);
    }
    if (!alive)
        v->st = ST_FREE;
    return v->st != ST_FREE;
}

/* the safety net: a NaN, an infinity or an absurd level anywhere in the voices or the effects reaches
 * the chunk's sum of magnitudes, and would stay in the reverb, at full scale after the clipper. Then
 * the chunk is dropped and the engine goes quiet: a click, not the noise. */
#define GUARD_MAX 1000.0f

#ifdef OM_HOST
void gm_test_poison(int what)                   /* tests only: a NaN in a voice's filter (0) or the reverb (1);
                                                 * 3e32 in a voice (2) */
{
    int i;
    float bad;
    fm_bits_t b;
    b.u = 0x7FC00000u;
    bad = what == 2 ? 3e32f : b.f;
    if (what == 1)
        comb_buf[0] = bad;
    else
        for (i = 0; i < GM_NVOICE; i++)
            if (vo[i].st != ST_FREE)
                vo[i].p[0].amp = vo[i].p[1].amp = bad;
}
#endif

/* an analog part into the mix: the channel's volume, pan, bend, mod wheel and sends */
static int xa_render_ch(int c, uint32_t n)
{
    const chan_t *cp = &ch[c];
    float bend = (float)cp->bend * (1.0f / 8192.0f) * (float)cp->bend_range,
          vib = (float)(cp->mod > cp->at ? cp->mod : cp->at) * (1.0f / 127.0f) * 0.5f,
          gain = chan_gain(cp) * MASTER, pl, pr, gl, gr, cs, rs, sum = 0.0f;
    uint32_t j;
    if (!xa_render(&xa[c], xa_buf, n, GM_SR, bend, vib))
        return 0;
    pan_gains(cp->pan, &pl, &pr);
    gl = gain * pl * 1.41421f;
    gr = gain * pr * 1.41421f;
    cs = eco ? 0.0f : 0.15f * (float)cp->cho * (1.0f / 64.0f);
    rs = 0.25f * (float)cp->rev * (1.0f / 40.0f);
    for (j = 0; j < n; j++) {
        float o = xa_buf[j];
        mix_l[j] += o * gl;
        mix_r[j] += o * gr;
        mix_cho[j] += o * (gl + gr) * cs;
        mix_rev[j] += o * (gl + gr) * rs;
        sum += o < 0.0f ? -o : o;
    }
    ch[c].lvl += sum * (gl + gr) * (1.0f / (float)GM_CHUNK);
    return 1;
}

void gm_render(float *l, float *r, uint32_t n)
{
    uint32_t i, j, nv = 0, nd = 0;
    float sum = 0.0f;
    if (n > GM_CHUNK)
        n = GM_CHUNK;
    for (j = 0; j < n; j++)
        mix_l[j] = mix_r[j] = mix_rev[j] = mix_cho[j] = 0.0f;
    for (i = 0; i < GM_NCH; i++)
        ch[i].lvl = 0.0f;
    for (i = 0; i < GM_NVOICE; i++)
        if (vo[i].st != ST_FREE)
            nv += (uint32_t)voice_render(&vo[i], n);
    for (i = 0; i < GM_NCH; i++)
        if (xa_sounding(&xa[i]))
            nv += (uint32_t)xa_render_ch((int)i, n);
    for (i = 0; i < GM_NDRUM; i++)
        if (dr[i].on)
            nd += (uint32_t)drum_render(&dr[i], mix_l, mix_r, mix_rev, n);
    for (i = 0; i < GM_NCH; i++) {              /* meters: fast up, slow down */
        float lv = ch[i].lvl * 3.0f, m = gm_ch_level[i];
        gm_ch_level[i] = lv > m ? lv : m * 0.995f;
    }
    gm_voices_used = (uint8_t)nv;
    gm_drums_used = (uint8_t)nd;
    /* chorus: 7 ms +- 3 ms at 0.45 Hz, left and right a quarter turn apart; it feeds the reverb a little */
    {
        float ph = cho_ph, inc = 0.45f * INV_SR;
        uint32_t w = cho_w;
        for (j = 0; j < n; j++) {
            float dl, dr2, x, a, b;
            uint32_t k;
            cho_buf[w] = mix_cho[j];
            dl = (0.007f + 0.003f * fm_sin_turns(ph)) * GM_SR;
            dr2 = (0.007f + 0.003f * fm_sin_turns(ph + 0.25f)) * GM_SR;
            x = (float)w + (float)CHO_LEN - dl;
            k = (uint32_t)x;
            x -= (float)k;
            a = cho_buf[k & (CHO_LEN - 1)];
            b = cho_buf[(k + 1) & (CHO_LEN - 1)];
            mix_l[j] += a + (b - a) * x;
            x = (float)w + (float)CHO_LEN - dr2;
            k = (uint32_t)x;
            x -= (float)k;
            a = cho_buf[k & (CHO_LEN - 1)];
            b = cho_buf[(k + 1) & (CHO_LEN - 1)];
            mix_r[j] += a + (b - a) * x;
            mix_rev[j] += mix_cho[j] * 0.2f;
            w = (w + 1) & (CHO_LEN - 1);
            ph += inc;
            if (ph >= 1.0f)
                ph -= 1.0f;
        }
        cho_w = w;
        cho_ph = ph;
    }
    /* reverb */
    for (j = 0; j < n; j++) {
        float in = mix_rev[j] * 0.12f, acc = 0.0f, ol, orr;
        for (i = 0; i < NCOMB; i++) {
            float *b = comb_p[i], y = b[comb_i[i]];
            comb_z[i] = y * 0.7f + comb_z[i] * 0.3f;        /* damping */
            b[comb_i[i]] = in + comb_z[i] * 0.86f;
            if (++comb_i[i] >= COMB_LEN[i])
                comb_i[i] = 0;
            acc += y;
        }
        ol = acc;
        orr = acc;
        for (i = 0; i < 4; i++) {
            float *b = ap_p[i], y = b[ap_i[i]], *o = i < 2 ? &ol : &orr;
            b[ap_i[i]] = *o + y * 0.5f;
            *o = y - *o;
            if (++ap_i[i] >= AP_LEN[i])
                ap_i[i] = 0;
        }
        mix_l[j] += ol * 0.3f;
        mix_r[j] += orr * 0.3f;
        sum += fm_fabsf(mix_l[j]) + fm_fabsf(mix_r[j]);
    }
    for (i = 0; i < NCOMB; i++) {
        sum += fm_fabsf(comb_z[i]);
        comb_z[i] = fm_flush(comb_z[i]);
    }
    if (!(sum < GUARD_MAX * 2.0f * (float)n)) {   /* false for a NaN too */
        gm_panic();
        gm_resets++;
        return;
    }
    for (j = 0; j < n; j++) {
        l[j] += mix_l[j];
        r[j] += mix_r[j];
    }
}
