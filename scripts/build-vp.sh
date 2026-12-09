#!/usr/bin/env bash
# Build RISC-V VP++ (release build, vendored SystemC).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
VP_DIR="$ROOT/third_party/riscv-vp-plusplus"

git -C "$ROOT" submodule update --init third_party/riscv-vp-plusplus
cd "$VP_DIR"
RELEASE_BUILD=ON make vps MAKEFLAGS="-j$(nproc)"

echo
echo "VP binaries: $VP_DIR/vp/build/bin"
ls "$VP_DIR/vp/build/bin" | grep -E 'linux(32|64)-sc-vp' || true
