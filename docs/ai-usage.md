# AI Usage Log

As required by the course rules, this log lists which AI tools were used and for what.
The author reviews every change and is responsible for the whole solution.

| Date | Tool | Purpose | Result / files |
|---|---|---|---|
| 2026-12-09 | Claude Code (Claude Opus 5.5) | Evaluated candidate games (Unreal/SurrealEngine, Quake 3, Quake 1) and studied the VP++ platform sources (memory map, devices) | Decision for Quake 1 / quakegeneric, `plan.md` |
| 2026-12-09 | Claude Code (Claude Opus 5.5) | Repository setup, project plan, proposal draft, Phase 1 BSP and hello-world app | `plan.md`, `docs/proposal.md`, `bsp/`, `apps/hello/`, `scripts/` |
| 2026-12-09 | Claude Code (Claude Opus 5.5) | Built VP++, ran and verified M1; wrote a minimal VNC client for screenshots and automated input; milestone documentation | `scripts/vnc-screenshot.py`, `scripts/run-vp.sh`, `docs/milestones.md`, `docs/results/` |
| 2026-12-09 | Claude Code (Claude Opus 5.5) | Checked whether sound and CD (Red Book) audio from the GOG release are possible on the VP; planned an optional audio phase | `plan.md` (Phase 7) |
| 2026-12-09 | Claude Code (Claude Opus 5.5) | Phase 2–4 start: QVFS image + MRAM file system, misaligned-access trap emulation, quakegeneric platform layer, timedemo benchmark script, tests with shareware and full version | `scripts/mkimage.py`, `bsp/mramfs.c`, `bsp/trap.c`, `apps/quake/`, `scripts/timedemo.py`, `docs/milestones.md` |
| 2026-12-09 | Claude Code (Claude Opus 5.5) | Phase 4: analysed the VP++ time model (real-time CLINT, `mtime` unit bug), two-run measurement of simulated time, option/quantum matrix, README dependencies | `scripts/timedemo.py`, `scripts/bench-matrix.sh`, `docs/vp-findings.md`, `docs/milestones.md` (M6), `README.md` |
| 2026-12-09 | Claude Code (Claude Opus 5.5) | Phase 5: region profiler in the VP++ ISS (patch), profile scripts, hotspot analysis and discussion (M7); VP timing-model analysis | `patches/riscv-vp-plusplus/0001-*`, `scripts/profile*.{py,sh}`, `docs/milestones.md` (M7), `docs/vp-findings.md` §4 |
| 2026-12-09 | Claude Code (Claude Opus 5.5) | Phase 6: hardware-double `floor`/`ceil`/`sqrt` with a bit-exact test, palette blitter (SystemC/TLM DMA device + guest driver), before/after measurements (M8) | `apps/quake/fastmath.c`, `apps/mathtest/`, `patches/riscv-vp-plusplus/0002-*`, `apps/quake/qg_vp.c`, `scripts/bench-accel.sh` |
| 2026-12-09 | Claude Code (Claude Opus 5.5) | Low-impact VNC video recorder (ffmpeg/WebM) with scripted input, overhead measurement, showcase videos; playtest checklist | `scripts/vnc-record.py`, `scripts/record-showcase.sh`, `scripts/recorder-overhead.sh`, `docs/videos/`, `docs/playtest.md` |
| 2026-12-09 | Claude Code (Claude Opus 5.5) | Phase 8: compiler variants, bit-exact faster engine loops, frame-hash regression test, blitter status bug found with a host profile, double buffering, span unit (SystemC/TLM texture-mapping and surface-cache accelerator) with guest driver, run-time resolutions, measurements (M9), plain-language documents for the presentation | `apps/quake/engine/`, `apps/quake/spanunit.*`, `patches/riscv-vp-plusplus/0002-*`, `0003-*`, `scripts/bench-phase8.sh`, `scripts/build-vp.sh`, `docs/optimization.md`, `docs/implementation.md`, `docs/milestones.md` (M9) |
