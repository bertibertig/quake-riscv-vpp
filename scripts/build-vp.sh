#!/usr/bin/env bash
# Build RISC-V VP++ (release build, vendored SystemC).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
VP_DIR="$ROOT/third_party/riscv-vp-plusplus"

git -C "$ROOT" submodule update --init third_party/riscv-vp-plusplus
cd "$VP_DIR"

# Project patches for VP++ (patches/riscv-vp-plusplus/*.patch), applied in order to the submodule:
#   0001: region profiler in the RV32 ISS (env VP_PROFILE, see scripts/profile-run.sh)
#   0002: palette blitter (DMA device at 0x13000000 on the linux VPs, Quake option -qgblit)
#   0003: span unit (texture mapping / surface cache accelerator at 0x13001000, Quake options -qgspan, -qgsurf)
# A stamp file remembers the applied patch set. When it changes, the files touched by the patches are
# reset to the submodule commit and all patches are applied again.
PATCHES=("$ROOT"/patches/riscv-vp-plusplus/*.patch)
STAMP="$VP_DIR/vp/.quake-riscv-vpp-patches"
SUM="$(cat "${PATCHES[@]}" | sha256sum | cut -d' ' -f1)"
if [[ "$(cat "$STAMP" 2>/dev/null)" != "$SUM" ]]; then
	for p in "${PATCHES[@]}"; do
		# files created by a patch are removed, files modified by it are restored
		awk '/^diff --git/ {f=$4; sub(/^b\//, "", f); files[f]=1} /^new file mode/ {nw[f]=1}
		     END {for (f in files) print ((f in nw) ? "new " : "mod ") f}' "$p"
	done | sort -u | while read -r kind f; do
		if [[ $kind == new ]]; then rm -f -- "$f"; else git checkout -q -- "$f" 2>/dev/null || true; fi
	done
	for p in "${PATCHES[@]}"; do
		git apply "$p"
		echo "applied patch: $(basename "$p")"
	done
	echo "$SUM" > "$STAMP"
else
	echo "patches up to date"
fi

# Keep the submodule's git status clean: the files the patches create, the stamp and the build
# output go into the submodule's local exclude file (.git/modules/.../info/exclude, not versioned).
# Files the patches modify stay visible as "modified" in the submodule (the main repo hides them
# via ignore = dirty in .gitmodules).
EXCLUDE="$(git rev-parse --git-path info/exclude)"
mkdir -p "$(dirname "$EXCLUDE")"
{
	echo "/vp/build/"
	echo "/vp/.quake-riscv-vpp-patches"
	for p in "${PATCHES[@]}"; do
		awk '/^diff --git/ {f=$4; sub(/^b\//, "", f)} /^new file mode/ {print "/" f}' "$p"
	done
} | sort -u | while read -r line; do
	grep -qxF -- "$line" "$EXCLUDE" 2>/dev/null || echo "$line" >> "$EXCLUDE"
done

RELEASE_BUILD=ON make vps MAKEFLAGS="-j$(nproc)"

# CMake copies vendor/systemc (ExternalProject URL) into the build tree, including the submodule's
# .git link file. Its relative path is wrong there, so git tools see a broken nested repository with
# thousands of files. The build does not need it.
rm -f "$VP_DIR/vp/build/src/vendor/systemc_project-prefix/src/systemc_project/.git"

echo
echo "VP binaries: $VP_DIR/vp/build/bin"
ls "$VP_DIR/vp/build/bin" | grep -E 'linux(32|64)-sc-vp' || true
