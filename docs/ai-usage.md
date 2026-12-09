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
