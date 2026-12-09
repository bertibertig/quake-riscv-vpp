#!/usr/bin/env bash
# Start Quake on the VP, record the VNC framebuffer to a WebM and stop the VP afterwards.
#
#   scripts/record-showcase.sh OUT.webm [--game shareware|full] [--args "QUAKE ARGS"] [--quantum NS]
#                              [--duration SEC] [--script "T:EVENT ..."] [--speedup N] [--port 5940]
#
# The input script and options are passed to scripts/vnc-record.py (see there). The recording starts
# when the VNC server is up, i.e. it includes the engine start-up.
# Never use this during benchmark runs (the recorder is low-impact, but benchmarks stay unrecorded).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT="${1:?usage: record-showcase.sh OUT.webm [options]}"
shift
GAME=shareware ARGS="" QUANTUM=100000 DURATION=60 SCRIPT="" SPEEDUP=1 PORT=5940 UNTIL_CLOSE=0
while [[ $# -gt 0 ]]; do
	case "$1" in
	--game) GAME="$2"; shift 2 ;;
	--args) ARGS="$2"; shift 2 ;;
	--quantum) QUANTUM="$2"; shift 2 ;;
	--duration) DURATION="$2"; shift 2 ;;
	--script) SCRIPT="$2"; shift 2 ;;
	--speedup) SPEEDUP="$2"; shift 2 ;;
	--port) PORT="$2"; shift 2 ;;
	--until-close) UNTIL_CLOSE=1; shift ;;
	*) echo "unknown option $1" >&2; exit 1 ;;
	esac
done

FULL="${QUAKE_FULL:-$HOME/Games/Heroic/Quake/Id1}"
SW="${QUAKE_SHAREWARE:-$HOME/Games/Quake-Shareware/ID1}"
[[ -f "$SW/PAK0.PAK" ]] || SW="$FULL"
if [[ "$GAME" == full ]]; then
	FILES=("id1/pak0.pak=$FULL/PAK0.PAK" "id1/pak1.pak=$FULL/PAK1.PAK")
else
	FILES=("id1/pak0.pak=$SW/PAK0.PAK")
fi

mkdir -p "$ROOT/build/data" "$ROOT/build/logs" "$(dirname "$OUT")"
NAME="$(basename "$OUT" .webm)"
IMG="$ROOT/build/data/rec-$NAME.img"
LOG="$ROOT/build/logs/rec-$NAME.log"
"$ROOT/scripts/mkimage.py" "$IMG" "${FILES[@]}" "quake.args=@$ARGS" >/dev/null

"$ROOT/scripts/run-vp.sh" --mram "$IMG" --fast -- "$ROOT/build/rv32/quake.elf" --tlm-global-quantum "$QUANTUM" \
	--vnc-port "$PORT" </dev/null >"$LOG" 2>&1 &
VP_PID=$!
trap 'kill $VP_PID 2>/dev/null; pkill -P $VP_PID 2>/dev/null; rm -f -- "$IMG"' EXIT

REC=("$ROOT/scripts/vnc-record.py" "$OUT" --port "$PORT" --speedup "$SPEEDUP" --script "$SCRIPT")
if [[ $UNTIL_CLOSE == 1 ]]; then
	REC+=(--until-close)
else
	REC+=(--duration "$DURATION")
fi
"${REC[@]}"
echo "VP log: $LOG"
