#!/bin/bash
# Loads missions by name, three at a time, and pictures each. usage: tools/levels.sh <seconds,..> <level> [level ...]
# Uses SPY_LEVEL (src/game/hooks.cpp) and tools/scripts/level.txt; writes analysis/<level>.png and .log.
cd "$(dirname "$0")/.." || exit 1
at=$1; shift; N=${N:-3}
for ((i=0;i<$#;i+=N)); do
  s=0
  for l in "${@:i+1:N}"; do SPY_LEVEL=$l NOBUILD=1 SLOT=$s LINES_OUT=6 bash tools/test.sh "$l" "$at" tools/scripts/level.txt > "analysis/$l.out" 2>&1 & s=$((s+1)); done
  wait
done
