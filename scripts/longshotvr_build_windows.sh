#!/usr/bin/env bash
# Cross-builds the Windows game with LongshotVR on Linux (RX_TARGET=windows, docs/vr-knowledge's windows-port notes): the
# same make_game.py run the Windows launcher starts on a player's PC, with llvm-mingw's Linux release in place of its Windows
# one. Proves the Windows longshot.exe and longshot_vk.dll compile, link and export what the host looks up; run it under Wine
# or Proton, or copy it to a Windows PC. Shaders are not prepared (the game can't run here: it prepares them at first start).
#
#   LONGSHOT_BUILDER=<unpacked Linux builder> LONGSHOT_MINGW=<llvm-mingw, ucrt-ubuntu-22.04-x86_64> \
#   RX_CPM=<Hookshot's Windows CPM part: tools/cpm, with ffmpeg and dav1d> \
#     scripts/longshotvr_build_windows.sh <game folder> <work folder> --game <file> | --romfs <romfs> --exefs <exefs> | --update
#
# LONGSHOT_TOOLS (default: this repository) is the source built: a release's LongshotVR folder (scripts/longshotvr_release.py
# --keep-staging) builds what a player's build builds, with the third_party part's prebuilt files beside it. The Linux builder
# gives the Python and the host's compiler (the build's own tools, a64emit and zbic, run on this PC). Never a RAM folder: the
# work folder holds gigabytes. On the shared PC, inside flock on the game lock and the job queue (AGENTS.md).
set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
GAME="${1:?usage: scripts/longshotvr_build_windows.sh <game folder> <work folder> <make_game.py input options>}"
WORK="${2:?usage: scripts/longshotvr_build_windows.sh <game folder> <work folder> <make_game.py input options>}"
shift 2
: "${LONGSHOT_BUILDER:?set LONGSHOT_BUILDER to an unpacked Linux builder (usr/python, usr/lib/longshot)}"
: "${LONGSHOT_MINGW:?set LONGSHOT_MINGW to the Linux release of llvm-mingw}"
: "${RX_CPM:?set RX_CPM to the Windows CPM packages (Hookshot Windows builder part cpm: tools/cpm)}"
LIB="$LONGSHOT_BUILDER/usr/lib/longshot"
[[ -d "$LIB" ]] || LIB="$LONGSHOT_BUILDER/usr/lib/hookshot"   # (Hookshot's unpacked builder holds the same tools)
export LONGSHOT_TOOLS="${LONGSHOT_TOOLS:-$REPO}"
export RX_TARGET=windows EMSDK="$LIB/emsdk" LONGSHOT_SYSROOT="$LIB/sysroot"
export LONGSHOT_KEEP_BUILD_FILES=1
export XDG_CACHE_HOME="${XDG_CACHE_HOME:-$(dirname "$GAME")/cache}"
unset LONGSHOT_FFMPEG LONGSHOT_SDL2   # (the Linux builder's: a Windows build takes FFmpeg from RX_CPM)
in=("$@")
[[ "${1:-}" == "--update" ]] && in=(--update "$GAME")
[[ "${1:-}" == "--update" ]] || in+=(--out "$GAME")
exec "$LONGSHOT_BUILDER/usr/python/bin/python3" -I "$LONGSHOT_TOOLS/nx2/make_game.py" "${in[@]}" \
  --work "$WORK" --jobs "${LONGSHOT_JOBS:-8}" --no-prepare-shaders --log "$(dirname "$GAME")/$(basename "$GAME")-build.log"
