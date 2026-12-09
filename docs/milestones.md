# Milestones

Progress log for the final presentation. Each milestone has a date, what was achieved,
how it was verified, measurements (if any) and screenshots (`docs/screenshots/`).

Screenshots of the VP framebuffer are taken with `scripts/vnc-screenshot.py` while the VP runs.

| # | Milestone | Phase | Status | Date |
|---|---|---|---|---|
| M0 | Project setup, plan, proposal | 1 | done | 2026-12-09 |
| M1 | Bare-metal hello world on `linux32-sc-vp` (UART, framebuffer test pattern, input echo) | 1 | done | 2026-12-09 |
| M2 | quakegeneric builds for RV32 bare-metal | 2 | open | |
| M3 | Quake console / main menu visible on the VNC framebuffer | 2–3 | open | |
| M4 | `demo1` plays; playable via VNC keyboard/mouse | 3 | open | |
| M5 | First `timedemo demo1` results (simulated FPS, wall-clock FPS, MIPS) | 4 | open | |
| M6 | Measurement matrix over VP++ simulation options | 4 | open | |
| M7 | Hotspot profile and analysis | 5 | open | |
| M8 | (optional) Acceleration implemented and measured | 6 | open | |

---

## M0 – Project setup (2026-12-09)

- Evaluated candidate games: Unreal (SurrealEngine), Quake 3 (ioquake3), Quake 1 (quakegeneric).
  Quake 1 was chosen: it has a software renderer, is written in C, and has free game data.
- Read the VP++ `linux*-vp` platform code to get the memory map and devices (see [plan.md](../plan.md)).
- Finding: quakegeneric is 32-bit only → primary target `linux32-sc-vp`.
- Finding: the Arch newlib is built with `medlow` → RV64 needs the course toolchain (built with `medany`).
- Private GitHub repository, CI build of the bare-metal software.

## M1 – Bare-metal bring-up (2026-12-09)

**Achieved:** `apps/hello` runs bare-metal on `linux32-sc-vp` (RV32IMAFDC, VP++ `89f0c8e2`,
options `--use-dmi --use-dbbcache --use-lscache`):

- newlib `printf` on UART0
- RGB565 test pattern on the 800×480 VNC framebuffer (pixel-exact, including the 1-pixel border)
- keyboard and pointer events from VNC are received (Linux key codes)
- clean exit through the SiFive test finisher (poweroff)

**Verification:** automated with `scripts/vnc-screenshot.py`. It captures the framebuffer over VNC and
then sends `key:a click:400,240 key:esc`. The UART log shows the expected events
(`KEY_A` = 30, pointer at 400/240 with button mask 1/0, `KEY_ESC` = 1) and the poweroff.
Full log: [results/m1-hello-uart.txt](results/m1-hello-uart.txt).

![M1 test pattern](screenshots/m1-test-pattern.png)

**First measurements** (simulated time from CLINT `mtime`, core clock 100 MHz):

| Operation | Stores to FB | instret | cycles | simulated time |
|---|---|---|---|---|
| `fb_fill`, 32-bit stores (2 px each) | 192,000 | 576,027 | 1,152,042 | 169.3 ms |
| test pattern, 16-bit stores | 384,000 | 7,496,525 | 11,915,936 | 493.3 ms |

**Finding (important for Phase 5):** a full-frame write needs only ~11.5 ms of core cycles,
but costs **~169 ms of simulated time**. That is about 0.8 µs per framebuffer store, caused by the
TLM access latency of the (non-DMI) framebuffer path. A full-screen update alone would limit
the *simulated* frame rate to about 6 FPS. This makes the framebuffer transfer a primary
acceleration target (fewer/wider stores, DMA or blitter, or a DMI-capable framebuffer). The exact
source of the latency (bus vs. device annotation) still has to be checked in the VP++ sources.

**Issues solved on the way**

- The linux VPs require `--dtb-file`; bare-metal programs ignore it → `run-vp.sh` passes a placeholder.
- The Arch toolchain has no `rv32imafdc/ilp32d` newlib → `ilp32f` is used automatically
  (the course toolchain provides `ilp32d`).
