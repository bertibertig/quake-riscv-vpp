#!/usr/bin/env bash
# Measurement matrix (Phase 4): timedemo demo1 over VP++ simulation options and TLM quanta.
#
#   scripts/bench-matrix.sh [results.jsonl] [parallel jobs]
#
# Each configuration runs scripts/timedemo.py (two VP runs each). Jobs run in parallel
# on different VNC ports; keep the number of jobs well below the number of host cores,
# otherwise the wall-clock results are disturbed.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT="${1:-$ROOT/docs/results/matrix.jsonl}"
JOBS="${2:-3}"
GAME="${GAME:-shareware}"

ALL="--use-dmi --use-dbbcache --use-lscache"

# label | VP options | quantum (ns)
CONFIGS=(
	"none-q10||10"
	"dmi-q10|--use-dmi|10"
	"dmi-dbb-q10|--use-dmi --use-dbbcache|10"
	"all-q10|$ALL|10"
	"all-q1us|$ALL|1000"
	"all-q10us|$ALL|10000"
	"all-q100us|$ALL|100000"
	"all-q1ms|$ALL|1000000"
	"none-q100us||100000"
)

i=0
for c in "${CONFIGS[@]}"; do
	i=$((i + 1))
	IFS='|' read -r label opts q <<<"$c"
	printf '%s\0%s\0%s\0%s\0' "$label" "$opts" "$q" "$((5930 + i))"
done | xargs -0 -n 4 -P "$JOBS" sh -c '
	echo "start $0"
	"'"$ROOT"'/scripts/timedemo.py" --game "'"$GAME"'" --label "$0" --vp-opts="$1" --quantum "$2" \
		--vnc-port "$3" --json "'"$OUT"'" > "'"$ROOT"'/build/logs/matrix-$0.out" 2>&1 \
		&& echo "done  $0" || echo "FAIL  $0"
'
echo "results: $OUT"
