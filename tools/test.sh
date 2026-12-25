#!/bin/bash
# Builds, runs a scripted capture and prints the interesting log lines.
# usage: tools/test.sh <name> <seconds,seconds,...> [input script] ; NOBUILD=1 skips the build,
# INTRO=1 plays the start-up movies, WINDOW=1 pictures the window with the settings panel, SLOT=n runs in out/sweep/n beside others, RENDERER=d3d11|vulkan (with SLOT) picks the renderer, SETTINGS=a=1,b=2 adds settings
cd "$(dirname "$0")/.." || exit 1
SLOT=${SLOT:-0}   # never the copy the player uses
if [ -z "$NOBUILD" ]; then
  MSYS_NO_PATHCONV=1 cmd /c "tools\\build.bat -j 14" > analysis/build.log 2>&1
  tail -1 analysis/build.log | grep -q "BUILD OK" || { grep -n -A4 "error:" analysis/build.log | head -40; exit 1; }
fi
args=(-At "$2" -Name "$1" -Verbose2); [ -n "$INTRO" ] && args+=(-Intro); [ -n "$WINDOW" ] && args+=(-Window); [ -n "$3" ] && args+=(-Script "$3"); O=out/build/release; [ -n "$SLOT" ] && args+=(-Slot "$SLOT") && O=out/sweep/$SLOT; [ -n "$SIZE" ] && args+=(-Size "$SIZE"); [ -n "$SETTINGS" ] && args+=(-Set "$SETTINGS"); [ -n "$RENDERER" ] && args+=(-Renderer "$RENDERER")
powershell -NoProfile -ExecutionPolicy Bypass -File tools/capture.ps1 "${args[@]}" | grep -v saved
f=(); for t in ${2//,/ }; do [ -f "analysis/$1-$t.png" ] && f+=("analysis/$1-$t.png"); done
[ ${#f[@]} -gt 0 ] && python -P tools/sheet.py "analysis/$1.png" "${f[@]}"
L=$(ls -t $O/logs/*.log | head -1); cp "$L" "analysis/$1.log"
grep -v "vertex shader\|esp+\|  eax\|pixel shader\|vertex: conv\|thread [0-9A-F]*$\|capture\|wbinvd" "$L" | tail -"${LINES_OUT:-40}" | cut -c1-200
ls $O/CrashDumps 2>/dev/null; true
