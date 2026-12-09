#!/usr/bin/env bash
# One-command playtest: starts Quake on the VP and opens a VNC viewer as soon as the VP listens.
#
#   scripts/playtest.sh [options] [-- extra Quake arguments]
#
#   --preset fast|accel|plain   fast  (default): -qgblit -qgsurf -qgres 400x240, full window, smoothest
#                               accel: -qgblit -qgsurf at 320x240 (picture 2x scaled, black bars)
#                               plain: no accelerators (original renderer, CPU blit)
#   --res WxH                   resolution, e.g. 320x240, 400x240, 640x480, 800x480 (overrides the preset's)
#   --full                      full version (PAK0 + PAK1) instead of the shareware
#   --map NAME                  start directly in a map, e.g. e1m1 (full version needed for e2m1 and later)
#   --quantum NS                TLM global quantum in ns (default 100000, about 5x faster than the VP default)
#   --port N                    VNC port (default 5900; use another one to run a second VP)
#   --viewer CMD                VNC viewer (default: vncviewer, else gvncviewer, else remmina)
#   --no-viewer                 only start the VP; connect yourself to localhost:<port>
#
# Examples:
#   scripts/playtest.sh                                 # shareware, fastest settings
#   scripts/playtest.sh --full --map e2m1 --res 640x480
#   scripts/playtest.sh --preset plain                  # compare against the unaccelerated renderer
#   scripts/playtest.sh -- +skill 2 +god                # extra Quake console commands
#
# The UART output (engine messages) stays in this terminal. Exit the VP with Ctrl-a, then Ctrl-x;
# the viewer is closed automatically. Checklist: docs/playtest.md
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

PRESET=fast
RES=""
GAME=shareware
MAP=""
QUANTUM=100000
VIEWER=""
NO_VIEWER=0
EXTRA=()
PORT=5900

usage() { sed -n '2,/^set -euo/p' "$0" | sed '$d; s/^# \{0,1\}//'; exit "${1:-0}"; }

while [[ $# -gt 0 ]]; do
	case "$1" in
	--preset) PRESET="$2"; shift 2 ;;
	--res) RES="$2"; shift 2 ;;
	--full) GAME=full; shift ;;
	--map) MAP="$2"; shift 2 ;;
	--quantum) QUANTUM="$2"; shift 2 ;;
	--port) PORT="$2"; shift 2 ;;
	--viewer) VIEWER="$2"; shift 2 ;;
	--no-viewer) NO_VIEWER=1; shift ;;
	-h|--help) usage 0 ;;
	--) shift; EXTRA=("$@"); break ;;
	*) echo "unknown option: $1" >&2; usage 1 ;;
	esac
done

case "$PRESET" in
fast)  ARGS=(-qgblit -qgsurf); : "${RES:=400x240}" ;;
accel) ARGS=(-qgblit -qgsurf) ;;
plain) ARGS=() ;;
*) echo "unknown preset: $PRESET (fast, accel, plain)" >&2; exit 1 ;;
esac
[[ -n "$RES" && "$RES" != 320x240 ]] && ARGS+=(-qgres "$RES")
[[ -n "$MAP" ]] && ARGS+=(+map "$MAP")
ARGS+=("${EXTRA[@]}")

# The accelerators exist only in the patched VP (make vp applies patches/riscv-vp-plusplus/).
VP="third_party/riscv-vp-plusplus/vp/build/bin/linux32-sc-vp"
if [[ ! -x "$VP" ]]; then
	echo "VP not built yet: running 'make vp' (takes several minutes)" >&2
	make vp
fi

if (exec 3<>"/dev/tcp/127.0.0.1/$PORT") 2>/dev/null; then
	echo "port $PORT is already in use: is another VP still running?" >&2
	exit 1
fi

if [[ $NO_VIEWER -eq 0 && -z "$VIEWER" ]]; then
	for v in vncviewer gvncviewer remmina; do
		command -v "$v" >/dev/null && { VIEWER="$v"; break; }
	done
	[[ -n "$VIEWER" ]] || { echo "no VNC viewer found; connect yourself to localhost:$PORT" >&2; NO_VIEWER=1; }
fi

VIEWER_PID=""
cleanup() { [[ -n "$VIEWER_PID" ]] && kill "$VIEWER_PID" 2>/dev/null; true; }
trap cleanup EXIT

if [[ $NO_VIEWER -eq 0 ]]; then
	# Wait in the background until the VP's VNC server accepts connections, then open the viewer.
	(
		for _ in $(seq 600); do
			(exec 3<>"/dev/tcp/127.0.0.1/$PORT") 2>/dev/null && break
			sleep 0.5
		done
		case "$VIEWER" in
		remmina) target="vnc://localhost:$PORT" ;;
		gvncviewer) target="localhost:$((PORT - 5900))" ;;
		*) target="localhost:$PORT" ;;
		esac
		exec $VIEWER "$target" >/dev/null 2>&1
	) &
	VIEWER_PID=$!
fi

echo "playtest: $GAME, preset $PRESET${RES:+, $RES}, quantum $QUANTUM, VNC port $PORT, Quake args: ${ARGS[*]:-(none)}"
echo "playtest: exit with Ctrl-a, then Ctrl-x; checklist in docs/playtest.md"
MAKE_ARGS=(GAME="$GAME" QUANTUM="$QUANTUM" QUAKE_ARGS="${ARGS[*]}")
[[ $PORT != 5900 ]] && MAKE_ARGS+=(VP_ARGS="--vnc-port $PORT")
make --no-print-directory run-quake "${MAKE_ARGS[@]}"
