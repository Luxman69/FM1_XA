#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Build the firmware package (build/fm1xa.fwsc). Needs JIELI_TOOLCHAIN and AC79_SDK: see BUILDING.md.
#   ./build.sh [--release X.Y[.Z]]
# FM1-XA: an update in one file. If xa_update.zip is in the top folder (uploaded on GitHub), its files are
# unpacked over the project before the build, so a whole update is one upload, with no folders to enter.
cd "$(dirname "$0")" || exit 1
if [ -f xa_update.zip ]; then
    python3 - <<'PY' || exit 1
import zipfile
with zipfile.ZipFile("xa_update.zip") as z:
    names = [n for n in z.namelist() if n != "build.sh" and not n.startswith(("/", "..")) and ".." not in n]
    z.extractall(".", names)
    print(f"xa_update.zip: {len(names)} files unpacked over the project")
PY
fi
exec python3 tools/build.py "$@"
