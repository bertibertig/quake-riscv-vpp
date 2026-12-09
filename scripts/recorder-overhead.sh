#!/usr/bin/env bash
# Measure whether recording the VNC framebuffer (scripts/vnc-record.py) slows the simulation down.
# Runs "timedemo demo1" alternately without and with a recording, N times each, sequentially.
#
#   scripts/recorder-overhead.sh [N=2] [QUANTUM=100000] [OUT.jsonl]
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
N="${1:-2}"
Q="${2:-100000}"
OUT="${3:-$ROOT/docs/results/recorder-overhead.jsonl}"
PORT=5950
for i in $(seq 1 "$N"); do
	"$ROOT/scripts/timedemo.py" --quantum "$Q" --vnc-port $PORT --label "norec-$i" --json "$OUT" >/dev/null
	"$ROOT/scripts/vnc-record.py" "$ROOT/build/rec-overhead-$i.webm" --port $PORT --until-close --timeout 120 \
		>/dev/null 2>&1 &
	"$ROOT/scripts/timedemo.py" --quantum "$Q" --vnc-port $PORT --label "rec-$i" --json "$OUT" >/dev/null
	wait
done
python3 - "$OUT" <<'EOF'
import json, sys
rows = [json.loads(l) for l in open(sys.argv[1])]
for tag in ("norec", "rec"):
    r = [x for x in rows if x["label"].startswith(tag + "-")]
    print(f"{tag:>6}: wall FPS {[x['wall_fps'] for x in r]}  sim FPS {[x['sim_fps'] for x in r]}")
EOF
