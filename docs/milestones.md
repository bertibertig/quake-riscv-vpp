# Milestones

Progress log for the final presentation. Each milestone has a date, what was achieved,
how it was verified, measurements (if any) and screenshots (`docs/screenshots/`).

Screenshots of the VP framebuffer are taken with `scripts/vnc-screenshot.py` while the VP runs.

| # | Milestone | Phase | Status | Date |
|---|---|---|---|---|
| M0 | Project setup, plan, proposal | 1 | done | 2026-12-09 |
| M1 | Bare-metal hello world on `linux32-sc-vp` (UART, framebuffer test pattern, input echo) | 1 | done | 2026-12-09 |
| M2 | quakegeneric builds for RV32 bare-metal | 2 | done | 2026-12-09 |
| M3 | Quake console / main menu visible on the VNC framebuffer | 2–3 | done | 2026-12-09 |
| M4 | `demo1` plays; playable via VNC keyboard/mouse | 3 | done | 2026-12-09 |
| M5 | First `timedemo demo1` results (simulated FPS, wall-clock FPS, MIPS) | 4 | done | 2026-12-09 |
| M6 | Measurement matrix over VP++ simulation options | 4 | done | 2026-12-09 |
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

**First measurements** (time from CLINT `mtime`, core clock 100 MHz):

| Operation | Stores to FB | instret | cycles | `mtime` difference |
|---|---|---|---|---|
| `fb_fill`, 32-bit stores (2 px each) | 192,000 | 576,027 | 1,152,042 | 169.3 ms |
| test pattern, 16-bit stores | 384,000 | 7,496,525 | 11,915,936 | 493.3 ms |

> **Correction (M6):** these `mtime` values are **not simulated time**. The linux VPs use a
> real-time CLINT, so `mtime` is host wall-clock time, and the bus read of `mtime` additionally has
> a unit bug that adds large jumps (see [vp-findings.md](vp-findings.md)). The original conclusion
> ("a full-screen update limits the simulated frame rate to ~6 FPS") was wrong and is withdrawn.
> The cost of the framebuffer transfer is re-measured in Phase 5 with SystemC time.

**Issues solved on the way**

- The linux VPs require `--dtb-file`; bare-metal programs ignore it → `run-vp.sh` passes a placeholder.
- The Arch toolchain has no `rv32imafdc/ilp32d` newlib → `ilp32f` is used automatically
  (the course toolchain provides `ilp32d`).

## M2 – quakegeneric builds bare-metal (2026-12-09)

- Engine: all quakegeneric sources except `sys_null.c`, built with `-O2 -fno-strict-aliasing -fcommon`
  for RV32IMAFDC (`ilp32f` with the Arch toolchain). Size: ~355 KB code, ~11 KB data.
- Platform layer [`apps/quake/qg_vp.c`](../apps/quake/qg_vp.c):
  - video: the 8-bit 320×240 frame is converted with a 256-entry RGB565 table. Each table entry holds the
    colour twice, so **one 32-bit store writes two horizontally scaled pixels**. Every row is written twice,
    giving 2× scaling to 640×480, centred on the 800×480 framebuffer.
  - input: Linux key codes → Quake keys; absolute VNC pointer → relative mouse motion; buttons and wheel.
  - `main`: 32 MiB hunk (override with `-mem`), command line from `quake.args` in the image.
- [`apps/quake/sys_vp.c`](../apps/quake/sys_vp.c): based on `sys_null.c`, with `Sys_FloatTime` from CLINT `mtime`.
- Game data: [`scripts/mkimage.py`](../scripts/mkimage.py) packs files into a simple image ("QVFS":
  header + file table + 64-byte aligned data), which is mapped into the MRAM at `0x40000000`.
  [`bsp/mramfs.c`](../bsp/mramfs.c) serves it through the newlib syscalls (`fopen`/`fread`/...),
  with case-insensitive names. Files opened for writing (e.g. `config.cfg`) live in RAM.
  Note: VP++ resizes the MRAM file and writes into it, so only generated images are used, never the original PAKs.

## M3 – First frames: console, main menu, demo (2026-12-09)

**Problem:** the first run crashed with `mcause=6` (store address misaligned) in newlib's `strcpy`.
The Arch newlib copies word-wise even if the destination is not aligned. RISC-V allows the execution
environment to trap misaligned accesses, and VP++ does.

**Solution:** [`bsp/trap.c`](../bsp/trap.c) now emulates misaligned integer and FP loads/stores, including all
compressed forms, byte by byte, like OpenSBI does on real hardware. The new trap entry in `crt0.S` saves
and restores all registers. The handler counts the emulated accesses: in `demo1` there were
**138 misaligned loads and 1 store**, all during start-up, so they do not matter for the frame rate.

Verified via VNC: `demo1` renders correctly, ESC opens the main menu.

![demo1 (shareware)](screenshots/m3-demo1-shareware.png)
![main menu](screenshots/m3-main-menu.png)

## M4 – Playable via VNC; shareware and full version (2026-12-09)

- Keyboard input via VNC: Enter/Enter starts a new game on `start`, arrow keys move the player.
- Full version (GOG, `PAK0.PAK` + `PAK1.PAK`, 53 MB image): "Playing registered version", `+map e2m1` loads
  a map that exists only in `pak1.pak`.
- The shareware `PAK0.PAK` is byte-identical to the GOG `PAK0.PAK` (both v1.06, MD5 `5906e599…`).

| Start map (shareware), after moving forward | E2M1 (full version only) |
|---|---|
| ![start map](screenshots/m4-start-map-moved.png) | ![e2m1](screenshots/m4-full-e2m1.png) |

## M5 – First benchmark: `timedemo demo1` (2026-12-09)

Command: `scripts/timedemo.py --game shareware` (VP options `--use-dmi --use-dbbcache --use-lscache`,
RV32, quantum default). Host: 8 threads, Garuda Linux. Raw data: [results/legacy/m5-timedemo-wallclock.jsonl](results/legacy/m5-timedemo-wallclock.jsonl).

| Metric | Value |
|---|---|
| Frames | 969 |
| Quake's own timedemo result (`mtime`, i.e. wall-clock, see M6) | 320.8 s / **3.0 FPS** |
| Wall-clock measured on the host | 328.2 s / **2.95 FPS** |
| Instructions per frame | 4.9 M |
| Cycles per frame (`mcycle`) | 9.95 M (CPI ≈ 2.0) |
| Share of (wall-clock) time in the framebuffer blit | 11.8 % |
| Simulation speed | 13.4 MIPS |

> **Correction (M6):** the "simulated" FPS in this table is in fact wall-clock time: the linux VPs use a
> real-time CLINT. Simulated (SystemC) time is measured from M6 on. The observations below were
> resolved in M6.

**Observations, to be analysed in Phase 4/5:**

1. Core cycles explain only ~100 ms per frame at 100 MHz, but one frame takes ~331 ms of simulated time.
   The rest must come from memory/peripheral access latency annotated by the TLM models
   (RAM, MRAM, CLINT, framebuffer). This has to be broken down.
2. The blit is only ~12 % of the frame time here (~42 ms per frame for 153,600 32-bit stores),
   which is less than the M1 micro-benchmark suggested. The M1 measurement must be re-checked.
3. The simulation runs at only 13.4 MIPS, far below the up to 443 MIPS reported for FastISS.
   Possible causes: frequent TLM accesses outside the DMI path (framebuffer, `mtime` reads, MRAM),
   or the TLM quantum. The option matrix in Phase 4 should show this.

## M6 – Measurement matrix over VP++ options (2026-12-09)

### How time is measured

While building the matrix I found that the linux VPs use `LWRT_CLINT`, a CLINT whose `mtime` is
**host wall-clock time** (details: [vp-findings.md](vp-findings.md)). Everything measured inside the
guest with `mtime`/`rdtime` (including Quake's own timedemo result) is therefore wall-clock time.
The simulated (SystemC) time is only printed by the VP when it stops. `scripts/timedemo.py` now
makes two VP runs per configuration:

- **A:** `timedemo demo1`, then power-off (`-qgexit`);
- **B:** power-off when the timed interval of the timedemo starts (`-qgexitstart`).

Simulated demo time = SystemC time(A) − SystemC time(B); the same for retired instructions.
Wall-clock FPS is Quake's own timedemo result. I also switched `time_us()` from the bus read of
`mtime` to the `time` CSR, because the bus read has a unit bug in `LWRT_CLINT` that made the
values jump backwards with larger quanta.

### Results

`timedemo demo1` (969 frames), shareware, RV32 (`linux32-sc-vp`). Host: 8 threads; three
configurations ran in parallel, so the wall-clock values are slightly pessimistic.
Command: `scripts/bench-matrix.sh`; raw data: [results/matrix.jsonl](results/matrix.jsonl).

| ISS options | quantum | wall s | **wall FPS** | MIPS (wall) | sim s | **sim FPS** | sim MIPS | Minstr/frame | slowdown |
|---|---|---|---|---|---|---|---|---|---|
| dmi + dbbcache | 10 ns | 359.5 | **2.7** | 13.1 | 151.962 | **6.377** | 31.0 | 4.861 | 2.37 |
| dmi + dbbcache + lscache | 10 ns | 325.6 | **3.0** | 14.5 | 95.724 | **10.123** | 49.2 | 4.861 | 3.4 |
| dmi + dbbcache + lscache | 1 µs | 135.6 | **7.1** | 34.8 | 95.811 | **10.114** | 49.2 | 4.865 | 1.42 |
| dmi + dbbcache + lscache | 10 µs | 71.1 | **13.6** | 66.3 | 95.791 | **10.116** | 49.2 | 4.863 | 0.74 |
| dmi + dbbcache + lscache | 100 µs | 55.3 | **17.5** | 85.3 | 95.853 | **10.109** | 49.2 | 4.867 | 0.58 |
| dmi + dbbcache + lscache | 1 ms | 53.2 | **18.2** | 88.6 | 95.846 | **10.11** | 49.2 | 4.866 | 0.56 |

Not yet measured (to be run on a second host with `scripts/bench-matrix.sh`): no ISS options at 10 ns and 100 µs, `--use-dmi` alone at 10 ns.

- *slowdown* = wall-clock time / simulated time (below 1: the simulation runs faster than the modelled 100 MHz system).
- *sim MIPS* = instructions per simulated second (= the modelled system's performance).

### Observations

1. **The TLM quantum dominates the simulation speed.** With the default of 10 ns (one clock cycle) the ISS
   synchronises with the SystemC kernel after almost every instruction block. 100 µs gives ~6× more MIPS
   (85 vs. 14.5); above 100 µs there is hardly any further gain. For a single-core bare-metal program
   without interrupts the larger quantum does not change the simulated result (sim FPS 10.11–10.12 in
   all quanta), so it is the most important switch for interactive play.
2. **Simulated performance:** about 10.1 FPS for the modelled 100 MHz system, 4.86 M instructions per frame,
   49 MIPS simulated (CPI ≈ 2 including memory latency).
3. **The ISS options change the timing model, not only the speed.** Without `--use-lscache` the simulated
   time per frame is 1.6× higher (6.4 vs. 10.1 FPS). The load/store cache apparently does not annotate the
   same memory latency as the DMI path. A fair comparison of simulated FPS therefore needs fixed ISS options.
4. The instruction count per frame is the same in all configurations (4.86 M), as expected.
5. Earlier M1/M5 conclusions based on `mtime` were wrong and are marked as corrected above.

Open for Phase 5: where the simulated time goes (CPU vs. framebuffer TLM accesses), and the hotspots.

