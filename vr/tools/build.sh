#!/usr/bin/env bash
# Builds the game with LongshotVR from this repository's sources.
#
#   vr/tools/build.sh <game folder> [<work folder>]
#
# Uses the toolchain of an installed Longshot builder (LONGSHOT_BUILDER: the unpacked builder's root, with usr/python,
# usr/lib/longshot) and this repository as Longshot's tools. <game folder> is where the built game goes (and where it was
# built before); <work folder> keeps the translation between builds (default: <game folder>/../work).
set -euo pipefail
REPO="$(cd "$(dirname "$0")/../.." && pwd)"
GAME="${1:?usage: vr/tools/build.sh <game folder> [<work folder>]}"
WORK="${2:-$(dirname "$GAME")/work}"
: "${LONGSHOT_BUILDER:?set LONGSHOT_BUILDER to an unpacked Longshot builder (the folder holding usr/python and usr/lib/longshot)}"
LIB="$LONGSHOT_BUILDER/usr/lib/longshot"
[[ -d "$LIB" ]] || LIB="$LONGSHOT_BUILDER/usr/lib/hookshot"   # (Hookshot's unpacked builder holds the same tools)
export RX_CPM="${RX_CPM:-$LONGSHOT_BUILDER/usr/share/$(basename "$LIB")/cpm}"
export LONGSHOT_TOOLS="$REPO"
export EMSDK="$LIB/emsdk" LONGSHOT_SYSROOT="$LIB/sysroot" LONGSHOT_FFMPEG="$LIB/ffmpeg" LONGSHOT_SDL2="$LIB/libSDL2-2.0.so.0"
export LONGSHOT_KEEP_BUILD_FILES=1
# (a developer's build: the probes, test modes and diagnostics switches compiled in, nx2/build.py VR_RESEARCH; a player's build
# leaves it unset. HOOKSHOT_VR_RESEARCH=0 vr/tools/build.sh ... builds as a player's)
export HOOKSHOT_VR_RESEARCH="${HOOKSHOT_VR_RESEARCH:-1}"
export XDG_CACHE_HOME="${XDG_CACHE_HOME:-$(dirname "$GAME")/cache}"
exec "$LONGSHOT_BUILDER/usr/python/bin/python3" -I "$REPO/nx2/make_game.py" \
  --update "$GAME" --work "$WORK" --jobs "${LONGSHOT_JOBS:-4}" --no-prepare-shaders --log "$(dirname "$GAME")/build.log"
