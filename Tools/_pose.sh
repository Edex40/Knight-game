#!/bin/bash
# Pose screenshot: Tools/_pose.sh <pose> [hold] [start] [extra args...] -> Saved/Shots/pose_<pose>.png
# <pose>: idle walk run guard swim climb crawl light0 light1 light2 heavy kick dodge parry hit stagger block
ROOT="$(pwd -W)"
EXE=/e/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe
pose="$1"; hold="${2:-0.30}"; start="${3:-0}"
if [ $# -ge 3 ]; then shift 3; else shift $#; fi
shot="$ROOT/Saved/Shots/pose_${pose}.png"
log="$ROOT/Saved/pose_${pose}.log"
rm -f "$shot" "$log"
MSYS2_ARG_CONV_EXCL='*' taskkill /IM UnrealEditor.exe /F > /dev/null 2>&1
MSYS2_ARG_CONV_EXCL='*' "$EXE" "$ROOT/Kronenfall.uproject" /Game/Maps/KronenfallTal -game -windowed -ResX=1280 -ResY=720 -nosplash -KFStart="$start" -KFStill -KFPose="$pose" -KFHold="$hold" -abslog="$log" "$@" > /dev/null 2>&1 &
for i in $(seq 1 55); do
  sleep 1
  if [ -s "$shot" ]; then break; fi
done
sleep 1
MSYS2_ARG_CONV_EXCL='*' taskkill /IM UnrealEditor.exe /F > /dev/null 2>&1
if [ -s "$shot" ]; then echo "SHOT_OK $pose $(stat -c %s "$shot")"; else echo "SHOT_MISSING $pose"; grep -a "Error:\|Fatal\|Assertion\|A_KF" "$log" | tail -6 | cut -c1-240; fi
