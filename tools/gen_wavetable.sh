#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# FM1-LA: build/gen/la_pcm.h (the PCM bank) and build/gen/la_patches.h (the 128 patches), when missing or
# older than their sources (host builds; tools/build.py does the same for the device). The name is
# FM1-GM's, kept so that every script that calls it keeps working.
cd "$(dirname "$0")/.."
H=build/gen/la_pcm.h
for f in tools/gen_la_pcm.py; do
    [ -f "$H" ] && [ "$H" -nt "$f" ] || { python3 tools/gen_la_pcm.py "$H" >/dev/null || exit 1; break; }
done
H=build/gen/la_patches.h
for f in tools/gen_la_patches.py tools/gen_la_pcm.py; do
    [ -f "$H" ] && [ "$H" -nt "$f" ] || { python3 tools/gen_la_patches.py "$H" >/dev/null || exit 1; break; }
done
