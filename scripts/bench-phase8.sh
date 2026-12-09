#!/usr/bin/env bash
# Phase 8: step-by-step measurement of the optimisations (timedemo demo1, shareware, RV32, quantum 100 us).
#   m8      : state of M8 (original engine loops, -O2, no Zb*), palette blitter
#   o3zb    : + -O3 and Zba/Zbb/Zbs                      (original engine loops)
#   fast    : + faster inner loops (apps/quake/engine/d_scan.c, r_surf.c)
#   span    : + span unit draws textured/turbulent and z spans (-qgspan)
#   surf    : + span unit builds the surface cache (-qgsurf)
# then CPU-only (fast) and all accelerations at 400x240, 640x480 and 800x480.
# All variants use the double-buffered (asynchronous) blitter and -ffp-contract=off.
# Runs sequentially (wall-clock values must not influence each other).
#
#   scripts/bench-phase8.sh [OUT.jsonl] [REPS=1]
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT="${1:-$ROOT/docs/results/m9-phase8.jsonl}"
REPS="${2:-1}"
Q=100000
PORT=5964
make -C "$ROOT" --no-print-directory -s quake
make -C "$ROOT" --no-print-directory -s quake FASTRENDER=0 OPT=-O2 ISA_EXT= VARIANT=m8
make -C "$ROOT" --no-print-directory -s quake FASTRENDER=0 VARIANT=o3zb
td() { "$ROOT/scripts/timedemo.py" --quantum $Q --vnc-port $PORT --json "$OUT" "$@"; }
for r in $(seq 1 "$REPS"); do
	td --elf "$ROOT/build/rv32-ref-m8/quake.elf" --extra-args=-qgblit --label "m8-$r"
	td --elf "$ROOT/build/rv32-ref-o3zb/quake.elf" --extra-args=-qgblit --label "o3zb-$r"
	td --extra-args=-qgblit --label "fast-$r"
	td --extra-args="-qgblit -qgspan" --label "span-$r"
	td --extra-args="-qgblit -qgsurf" --label "surf-$r"
	for res in 400x240 640x480 800x480; do
		td --extra-args="-qgblit -qgres $res" --label "fast-$res-$r"
		td --extra-args="-qgblit -qgsurf -qgres $res" --label "surf-$res-$r"
	done
done
