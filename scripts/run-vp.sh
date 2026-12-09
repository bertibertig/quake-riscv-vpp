#!/usr/bin/env bash
# Run a bare-metal ELF on RISC-V VP++ linux{32,64}-sc-vp.
#
#   scripts/run-vp.sh [--xlen 32|64] [--fast] [--mram FILE] [--] program.elf [extra VP options]
#
#   --fast     enable all ISS optimisations (DMI, DBBCache, LSCache)
#   --mram F   map file F at 0x40000000 (game data)
#
# Connect a VNC viewer to localhost:5900 to see the framebuffer.
# Exit the VP manually with Ctrl-a, then Ctrl-x.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
VP_BIN="$ROOT/third_party/riscv-vp-plusplus/vp/build/bin"

XLEN=32
OPTS=()
while [[ $# -gt 0 ]]; do
	case "$1" in
	--xlen) XLEN="$2"; shift 2 ;;
	--fast) OPTS+=(--use-dmi --use-dbbcache --use-lscache); shift ;;
	--mram) OPTS+=(--mram-root-image "$2"); shift 2 ;;
	--) shift; break ;;
	*) break ;;
	esac
done

ELF="${1:?usage: run-vp.sh [--xlen 32|64] [--fast] [--mram FILE] program.elf [VP options]}"
shift

VP="$VP_BIN/linux${XLEN}-sc-vp"
[[ -x "$VP" ]] || { echo "VP not found: $VP (run 'make vp' first)" >&2; exit 1; }

echo "+ $VP ${OPTS[*]} $* $ELF"
exec "$VP" "${OPTS[@]}" "$@" "$ELF"
