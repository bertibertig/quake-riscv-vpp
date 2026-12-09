#!/usr/bin/env bash
# Hotspot profile of "timedemo <demo>" with the VP++ region profiler (patches/riscv-vp-plusplus).
#
#   scripts/profile-run.sh [--game shareware|full] [--demo demo1] [--quantum NS] [--tag NAME] [--frames N]
#
# Makes two VP runs in parallel, like scripts/timedemo.py:
#   A) timedemo, then power-off        B) power-off when the timed interval starts
# and prints the profile A - B (= the timed part of the demo) with scripts/profile.py.
# Results: build/prof/<tag>-{A,B}.prof, docs/results/<tag>-profile.{md,json} with --save.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
GAME=shareware DEMO=demo1 QUANTUM="" TAG="" SAVE=0 XLEN=32 EXTRA=""
while [[ $# -gt 0 ]]; do
	case "$1" in
	--game) GAME="$2"; shift 2 ;;
	--demo) DEMO="$2"; shift 2 ;;
	--quantum) QUANTUM="$2"; shift 2 ;;
	--tag) TAG="$2"; shift 2 ;;
	--extra-args) EXTRA="$2"; shift 2 ;;
	--save) SAVE=1; shift ;;
	*) echo "unknown option $1" >&2; exit 1 ;;
	esac
done
TAG="${TAG:-$GAME-$DEMO}"
FULL="${QUAKE_FULL:-$HOME/Games/Heroic/Quake/Id1}"
SW="${QUAKE_SHAREWARE:-$HOME/Games/Quake-Shareware/ID1}"
[[ -f "$SW/PAK0.PAK" ]] || SW="$FULL"   # the shareware PAK0.PAK is identical to the full version's
if [[ "$GAME" == full ]]; then
	FILES=("id1/pak0.pak=$FULL/PAK0.PAK" "id1/pak1.pak=$FULL/PAK1.PAK")
else
	FILES=("id1/pak0.pak=$SW/PAK0.PAK")
fi

mkdir -p "$ROOT/build/prof" "$ROOT/build/logs" "$ROOT/build/data"
ELF="$ROOT/build/rv$XLEN/quake.elf"
QOPT=()
[[ -n "$QUANTUM" ]] && QOPT=(--tlm-global-quantum "$QUANTUM")

run() {  # run <A|B> <quake args> <vnc port>
	local img="$ROOT/build/data/prof-$TAG-$1.img"
	"$ROOT/scripts/mkimage.py" "$img" "${FILES[@]}" "quake.args=@$2" >/dev/null
	local t0=$SECONDS
	VP_PROFILE="$ROOT/build/prof/$TAG-$1.prof" "$ROOT/scripts/run-vp.sh" --xlen $XLEN --fast --mram "$img" -- "$ELF" \
		"${QOPT[@]}" --vnc-port "$3" </dev/null >"$ROOT/build/logs/prof-$TAG-$1.log" 2>&1 || true
	echo "run $1: $((SECONDS - t0)) s wall-clock"
	rm -f -- "$img"
}

run A "$EXTRA -qgexit +timedemo $DEMO" 5931 &
run B "$EXTRA -qgexitstart +timedemo $DEMO" 5932 &
wait

FRAMES=$(grep -aoE '[0-9]+ frames' "$ROOT/build/logs/prof-$TAG-A.log" | tail -n1 | cut -d' ' -f1)
grep -a 'frames' "$ROOT/build/logs/prof-$TAG-A.log" | tail -n1
OUT=()
if [[ $SAVE == 1 ]]; then
	OUT=(--md "$ROOT/docs/results/$TAG-profile.md" --json "$ROOT/docs/results/$TAG-profile.json")
fi
"$ROOT/scripts/profile.py" "$ELF" "$ROOT/build/prof/$TAG-A.prof" --minus "$ROOT/build/prof/$TAG-B.prof" \
	--frames "${FRAMES:-0}" --top 40 "${OUT[@]}"
