#!/bin/bash
# Footprint check: walks the player forward, turns the view back and captures Saved/Shots/prints.png
# Usage: Tools/_prints.sh [seconds] [start] [extra args...]
ROOT="$(pwd -W)"
EXE=/e/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe
secs="${1:-2.0}"; start="${2:-0}"
if [ $# -ge 2 ]; then shift 2; else shift $#; fi
shot="$ROOT/Saved/Shots/prints.png"
log="$ROOT/Saved/prints_test.log"
rm -f "$shot" "$log"
MSYS2_ARG_CONV_EXCL='*' taskkill /IM UnrealEditor.exe /F > /dev/null 2>&1
MSYS2_ARG_CONV_EXCL='*' "$EXE" "$ROOT/Kronenfall.uproject" /Game/Maps/KronenfallTal -game -windowed -ResX=1280 -ResY=720 -nosplash -KFStart="$start" -KFAutoWalk="$secs" -KFHold=0 -abslog="$log" "$@" > /dev/null 2>&1 &
for i in $(seq 1 55); do
  sleep 1
  if [ -s "$shot" ]; then break; fi
done
sleep 1
MSYS2_ARG_CONV_EXCL='*' taskkill /IM UnrealEditor.exe /F > /dev/null 2>&1
if [ -s "$shot" ]; then echo "PRINTS_OK $(stat -c %s "$shot")"; else echo "PRINTS_MISSING"; grep -a "Error:\|Fatal\|Assertion" "$log" | tail -6 | cut -c1-240; fi
