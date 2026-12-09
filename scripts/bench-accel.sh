#!/usr/bin/env bash
# Phase 6: before/after measurement of the accelerations (timedemo demo1, shareware, RV32).
#   baseline : newlib libm (soft-float double), CPU blit       (build/rv32-libm/quake.elf)
#   fastmath : hardware-double floor/ceil/sqrt, CPU blit        (build/rv32/quake.elf)
#   blit     : newlib libm, palette blitter (-qgblit)
#   both     : fastmath + palette blitter
# Runs sequentially (wall-clock values must not influence each other).
#
#   scripts/bench-accel.sh [OUT.jsonl] [REPS=1] [QUANTUM=100000]
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT="${1:-$ROOT/docs/results/m8-accel.jsonl}"
REPS="${2:-1}"
Q="${3:-100000}"
make -C "$ROOT" --no-print-directory -s quake
make -C "$ROOT" --no-print-directory -s quake FASTMATH=0
for r in $(seq 1 "$REPS"); do
	"$ROOT/scripts/timedemo.py" --quantum "$Q" --elf "$ROOT/build/rv32-libm/quake.elf" --label "baseline-$r" --json "$OUT"
	"$ROOT/scripts/timedemo.py" --quantum "$Q" --elf "$ROOT/build/rv32/quake.elf" --label "fastmath-$r" --json "$OUT"
	"$ROOT/scripts/timedemo.py" --quantum "$Q" --elf "$ROOT/build/rv32-libm/quake.elf" --extra-args=-qgblit \
		--label "blit-$r" --json "$OUT"
	"$ROOT/scripts/timedemo.py" --quantum "$Q" --elf "$ROOT/build/rv32/quake.elf" --extra-args=-qgblit \
		--label "both-$r" --json "$OUT"
done
