#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""FM1-LA: even out the patches' levels. Builds the engine for the host with every patch at level 80
(no tools/la_levels.txt), measures each patch's loudest 50 ms (tools/host/la_measure.c), and writes
tools/la_levels.txt: the level each patch needs for them all to sound as loud. gen_la_patches.py reads
it. Run after changing a patch:   python3 tools/la_level.py"""
import math
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LEVELS = ROOT / "tools" / "la_levels.txt"
TOP = 100          # the quietest patch gets this level


def main():
    with tempfile.TemporaryDirectory() as t:
        t = Path(t)
        env = dict(os.environ, LA_NO_LEVELS="1")
        subprocess.run([sys.executable, str(ROOT / "tools/gen_la_pcm.py"), str(t / "la_pcm.h")], check=True,
                       capture_output=True)
        subprocess.run([sys.executable, str(ROOT / "tools/gen_la_patches.py"), str(t / "la_patches.h")],
                       check=True, capture_output=True, env=env)
        subprocess.run([os.environ.get("CC", "cc"), "-O2", "-std=c99", "-DOM_HOST", f"-I{ROOT}/firmware/src/dsp",
                        f"-I{t}", "-o", str(t / "m"), str(ROOT / "tools/host/la_measure.c"),
                        str(ROOT / "firmware/src/dsp/gm.c"), "-lm"], check=True)
        out = subprocess.run([str(t / "m")], check=True, capture_output=True, text=True).stdout
    rows = [l.split(None, 3) for l in out.splitlines()]
    db = {int(r[0]): float(r[1]) for r in rows}
    target = min(db.values()) + 20 * math.log10(TOP / 80)
    lines = ["# FM1-LA patch levels, written by tools/la_level.py: patch level (measured dB at level 80)"]
    for p in range(128):
        lv = max(1, min(100, round(80 * 10 ** ((target - db[p]) / 20))))
        lines.append(f"{p} {lv} {db[p]:.1f}")
    LEVELS.write_text("\n".join(lines) + "\n")
    print(f"la_level: {LEVELS} (target {target:.1f} dB at level 80 terms)")


if __name__ == "__main__":
    main()
