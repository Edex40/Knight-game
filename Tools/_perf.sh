#!/bin/bash
# One -KFPerf measurement: Tools/_perf.sh <tag> <start> [extra args...]
# The game measures ~19 s after the map is ready and quits by itself; the result line is printed.
ROOT="$(pwd -W)"
EXE=/e/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe
tag="$1"; start="$2"; shift 2
log="$ROOT/Saved/perf_${tag}.log"
rm -f "$log"
MSYS2_ARG_CONV_EXCL='*' "$EXE" "$ROOT/Kronenfall.uproject" /Game/Maps/KronenfallTal -game -windowed -ResX=1280 -ResY=720 -nosplash -KFStart="$start" -KFStill -KFPerf -abslog="$log" "$@" > /dev/null 2>&1
grep "KF_PERF_RESULT" "$log" | sed 's/.*KF_PERF_RESULT/PERF '"$tag"'/' | tail -1
