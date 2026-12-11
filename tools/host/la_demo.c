/* SPDX-License-Identifier: GPL-3.0-only */
/* FM1-LA: a demo of the patches as a WAV (44.1 kHz stereo 16-bit): each listed patch plays a short phrase
 * (a chord, then a little melody over it).   la_demo OUT.wav [patch ...]   (no patches: a tour of all 16 families) */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include "gm.h"

static FILE *f;
static long frames;
static void render(long n)
{
    static float l[GM_CHUNK], r[GM_CHUNK];
    while (n > 0) {
        int k = n > GM_CHUNK ? GM_CHUNK : (int)n, j;
        for (j = 0; j < k; j++)
            l[j] = r[j] = 0.0f;
        gm_render(l, r, (uint32_t)k);
        for (j = 0; j < k; j++) {
            float a = l[j] > 1 ? 1 : l[j] < -1 ? -1 : l[j], b = r[j] > 1 ? 1 : r[j] < -1 ? -1 : r[j];
            int16_t s[2] = {(int16_t)(a * 32767), (int16_t)(b * 32767)};
            fwrite(s, 2, 2, f);
        }
        frames += k;
        n -= k;
    }
}
static void hdr(void)
{
    uint32_t d = (uint32_t)frames * 4, v;
    fseek(f, 0, SEEK_SET);
    fwrite("RIFF", 1, 4, f); v = 36 + d; fwrite(&v, 4, 1, f);
    fwrite("WAVEfmt ", 1, 8, f); v = 16; fwrite(&v, 4, 1, f);
    { uint16_t a[2] = {1, 2}; fwrite(a, 2, 2, f); }
    v = 44100; fwrite(&v, 4, 1, f); v = 44100 * 4; fwrite(&v, 4, 1, f);
    { uint16_t a[2] = {4, 16}; fwrite(a, 2, 2, f); }
    fwrite("data", 1, 4, f); fwrite(&d, 4, 1, f);
}
#define BEAT 13230L  /* 100 bpm */
static void phrase(int p, int low)
{
    static const int MEL[] = {72, 74, 76, 79, 77, 76, 74, 72};
    int i, t = low ? -12 : 0;
    gm_midi(0xC0, (uint32_t)p, 0);
    gm_midi(0x90, (uint32_t)(48 + t), 100); gm_midi(0x90, (uint32_t)(55 + t), 90);
    gm_midi(0x90, (uint32_t)(60 + t), 90); gm_midi(0x90, (uint32_t)(64 + t), 90);
    render(BEAT * 2);
    gm_midi(0x80, (uint32_t)(48 + t), 0); gm_midi(0x80, (uint32_t)(55 + t), 0);
    gm_midi(0x80, (uint32_t)(60 + t), 0); gm_midi(0x80, (uint32_t)(64 + t), 0);
    for (i = 0; i < 8; i++) {
        gm_midi(0x90, (uint32_t)(MEL[i] + t - (low ? 12 : 0)), 100 - (i & 1) * 15);
        render(BEAT / 2);
        gm_midi(0x80, (uint32_t)(MEL[i] + t - (low ? 12 : 0)), 0);
    }
    render(BEAT * 2);
}
int main(int argc, char **argv)
{
    int i;
    if (argc < 2)
        return 1;
    f = fopen(argv[1], "wb");
    hdr();
    gm_init();
    if (argc > 2)
        for (i = 2; i < argc; i++)
            phrase(atoi(argv[i]), atoi(argv[i]) >= 48 && atoi(argv[i]) < 56);
    else
        for (i = 0; i < 16; i++)
            phrase(i * 8, i == 6);
    hdr();
    fclose(f);
    fprintf(stderr, "la_demo: %.1f s\n", frames / 44100.0);
    return 0;
}
