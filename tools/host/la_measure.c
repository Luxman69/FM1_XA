/* SPDX-License-Identifier: GPL-3.0-only */
/* FM1-LA: each patch's loudness, for tools/la_level.py: a C major chord (C4 E4 G4, velocity 100)
 * held 2.5 s (and for the splits, C2 G2 under it): the loudest 50 ms (RMS, dB) and the peak, one line a patch. Built for the host with the engine. */
#include <math.h>
#include <stdio.h>
#include "gm.h"

int main(void)
{
    int p;
    gm_init();
    for (p = 0; p < 128; p++) {
        static float l[GM_CHUNK], r[GM_CHUNK];
        double s = 0, pk = 0, best = 0;
        long n = 0, f;
        gm_reset();
        gm_midi(0xC0, (uint32_t)p, 0);
        gm_midi(0x90, 60, 100);
        gm_midi(0x90, 64, 100);
        gm_midi(0x90, 67, 100);
        if (p >= 104 && p < 112) {               /* the Splits family: a bass note and its fifth under the chord */
            gm_midi(0x90, 36, 100);
            gm_midi(0x90, 43, 100);
        }
        for (f = 0; f < 44100L * 5 / 2; f += GM_CHUNK) {
            int j;
            for (j = 0; j < GM_CHUNK; j++)
                l[j] = r[j] = 0.0f;
            gm_render(l, r, GM_CHUNK);
            for (j = 0; j < GM_CHUNK; j++) {
                double a = fabs(l[j]) > fabs(r[j]) ? fabs(l[j]) : fabs(r[j]);
                if (a > pk)
                    pk = a;
                s += (double)l[j] * l[j] + (double)r[j] * r[j];
                n += 2;
            }
            if (n >= 4410) {                     /* 50 ms windows */
                if (s / n > best)
                    best = s / n;
                s = 0;
                n = 0;
            }
        }
        printf("%d %.2f %.3f %s\n", p, 10 * log10(best + 1e-12), pk, gm_prog_name(p));
    }
    return 0;
}
