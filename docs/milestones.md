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
| M7 | Hotspot profile and analysis | 5 | done | 2026-12-09 |
| M8 | Acceleration implemented and measured (hardware-double libm, palette blitter) | 6 | done | 2026-12-09 |
| V | Videos: showcases and milestone recordings ([videos/](videos/)) | – | done | 2026-12-09 |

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


## M7 – Hotspot profile (2026-12-09)

### Method: region profiler in the ISS

VP++ has no profiler, so I added a small one to the RV32 ISS
([patches/riscv-vp-plusplus/0001-iss-region-profiler.patch](../patches/riscv-vp-plusplus/0001-iss-region-profiler.patch),
applied by `scripts/build-vp.sh`; it is only active with the environment variable `VP_PROFILE=<file>`).

- The ISS (DBBCache "fast path") leaves its inner loop at the *global fetch/decode/dispatch* point. With the
  default TLM quantum of 10 ns this happens after **every** jump, call and return. The profiler records the
  PC there and gives the following **region** (jump target up to the next jump/call/return, i.e. straight-line
  code plus conditional branches) its retired instructions, its core cycles (from the instruction timing
  model) and the simulated time that passed (core cycles + memory/bus latencies + time spent in TLM transactions).
- The hook is a single predictable branch in the dispatcher; the work is done in an out-of-line function.
  (Inlining it made GCC 16 duplicate code in the computed-goto dispatcher, which broke the VP's op table:
  "Multiple implementations for operation …".)
- Every hart writes its own file. `scripts/profile.py` maps the region start addresses to functions (`nm`).
- `scripts/profile-run.sh` makes the two runs A/B of `scripts/timedemo.py` (A: timedemo, B: stop when the timed
  interval starts) in parallel and prints the difference A − B, i.e. exactly the timed part of `timedemo demo1`.

**Check:** the profile is exact, not sampled: its total simulated time is 95.756 s and 4.862 M instructions per
frame, the same as the unprofiled M6 run (95.724 s, 4.861 M), so the profiler does not change the simulated time.
At the 10 ns quantum its wall-clock overhead is small compared to the quantum synchronisation
(run A took 220 s; the unprofiled M6 run took 326 s, but with three runs in parallel).

Command: `scripts/profile-run.sh` (shareware, `timedemo demo1`, 969 frames, `--use-dmi --use-dbbcache --use-lscache`,
quantum 10 ns). Raw output: [results/m7-profile-demo1.txt](results/m7-profile-demo1.txt), all functions: [results/m7-profile-demo1.json](results/m7-profile-demo1.json).

### Result by function (top 20, values per frame, 100 MHz model)

| Function | sim time % | sim ms / frame | instr % | Minstr / frame | core cycles % | memory/bus share of its time | CPI (incl. memory) |
|---|---|---|---|---|---|---|---|
| `D_DrawSpans8` | 24.2 | 23.92 | 25.2 | 1.224 | 24.2 | 0 % | 1.95 |
| `QG_DrawFrame` | 16.3 | 16.14 | 14.2 | 0.693 | 16.4 | 0 % | 2.33 |
| `R_DrawSurfaceBlock8_mip0` | 9.4 | 9.32 | 9.0 | 0.439 | 9.4 | 0 % | 2.12 |
| `R_DrawSurfaceBlock8_mip1` | 6.6 | 6.56 | 6.3 | 0.307 | 6.6 | 0 % | 2.14 |
| `D_DrawZSpans` | 4.8 | 4.78 | 6.6 | 0.321 | 4.8 | 0 % | 1.49 |
| `D_PolysetDrawSpans8` | 4.2 | 4.14 | 3.9 | 0.191 | 4.2 | 0 % | 2.17 |
| `R_LeadingEdge` | 2.9 | 2.86 | 2.5 | 0.120 | 2.9 | 0 % | 2.38 |
| `D_PolysetScanLeftEdge` | 2.7 | 2.65 | 2.0 | 0.100 | 2.7 | 0 % | 2.66 |
| `__muldf3` | 2.6 | 2.55 | 2.8 | 0.138 | 2.6 | 0 % | 1.85 |
| `D_DrawTurbulent8Span` | 2.3 | 2.26 | 2.0 | 0.097 | 2.3 | 0 % | 2.33 |
| `R_RenderFace` | 2.0 | 1.98 | 1.8 | 0.090 | 2.0 | 1 % | 2.21 |
| `R_TrailingEdge.part.0` | 1.9 | 1.84 | 1.3 | 0.062 | 1.9 | 0 % | 2.96 |
| `R_EmitEdge` | 1.6 | 1.57 | 1.9 | 0.090 | 1.6 | 0 % | 1.74 |
| `__adddf3` | 1.4 | 1.43 | 2.1 | 0.103 | 1.5 | 0 % | 1.39 |
| `R_GenerateSpans` | 1.4 | 1.34 | 1.3 | 0.063 | 1.4 | 0 % | 2.12 |
| `R_RecursiveWorldNode` | 1.3 | 1.32 | 1.5 | 0.075 | 1.3 | 0 % | 1.76 |
| `R_StepActiveU` | 1.3 | 1.28 | 0.8 | 0.041 | 1.3 | 0 % | 3.11 |
| `D_RasterizeAliasPolySmooth` | 0.8 | 0.82 | 0.7 | 0.032 | 0.8 | 0 % | 2.59 |
| `R_DrawSurfaceBlock8_mip2` | 0.8 | 0.76 | 0.7 | 0.035 | 0.8 | 0 % | 2.16 |
| `ceil` | 0.7 | 0.74 | 0.8 | 0.038 | 0.8 | 0 % | 1.93 |
| **total** | 100 | 98.82 | 100 | 4.862 | 100 | 0 % | 2.03 |

### Result by area

| Area | share of simulated time | ms / frame |
|---|---|---|
| span/texture rasterisation (`D_DrawSpans8`, `D_DrawZSpans`, turbulent water/sky) | 31.6 % | 31.2 |
| surface cache build (`R_DrawSurfaceBlock8_*`, lightmaps) | 17.6 % | 17.4 |
| framebuffer blit (`QG_DrawFrame`, our platform layer) | 16.3 % | 16.1 |
| edge/span setup (`R_*Edge*`, `R_GenerateSpans`, `R_RenderFace`, BSP walk) | 13.8 % | 13.7 |
| alias models (`D_Polyset*`, `R_Alias*`) | 11.0 % | 10.9 |
| soft-float double + libm (`__muldf3`, `__adddf3`, `ceil`, `sin`, `cos`, …) | 6.2 % | 6.1 |
| other (game logic, QuakeC, particles, sprites, console, …) | 3.5 % | 3.4 |

### Analysis

1. **The rasteriser dominates, as expected.** The inner loops of the software renderer (`D_DrawSpans8`: perspective-correct
   texture mapping in 16-pixel spans; `R_DrawSurfaceBlock8_*`: lighting of the surface cache) take half of the time.
2. **The framebuffer blit costs 16 % of the frame (16 ms)**, more than any single engine function except
   `D_DrawSpans8`. Per frame it does 153,600 32-bit stores to the framebuffer (each pixel pair twice, 2× scaling).
3. **Soft-float doubles cost 6 %.** The Arch newlib for RV32 exists only as `rv32imafc/ilp32f`, i.e. without the
   D extension. `libm`'s `ceil`/`floor`/`sin`/`cos`/`sqrt` therefore compute in software double precision
   (`__muldf3`, `__adddf3`, …), although the core has a double-precision FPU. Main callers: `ceil` in `R_EmitEdge`,
   `D_PolysetCalcGradients`, `CalcSurfaceExtents`, `FloorDivMod` and `sin`/`cos` in `AngleVectors`.
4. **Memory latency does not appear separately.** Simulated time ≈ core-cycle time (memory/bus share 0.2 %).
   The reason is VP++'s timing model, see [vp-findings.md §4](vp-findings.md#4-instruction-timing-model-and-the-load-store-cache):
   the legacy instruction timing model charges **4 cycles for every integer load/store** and 8 for mul/div
   (1 for everything else, also FP loads/stores), and with `--use-lscache` the additional DMI access delay of
   4 cycles is not charged. The resulting CPI of 2.03 is therefore a property of this model, not of caches.
   Consequences: the framebuffer (a TLM device without DMI and without an annotated delay) costs exactly as much
   as RAM; RVV loads/stores would cost 1 cycle each (not in the legacy table), which would make vector code look
   unrealistically good.

### Discussion: acceleration options

| Hotspot | Option | Expected effect | Effort / remarks |
|---|---|---|---|
| soft-float `libm` | hardware-double `floor`/`ceil`/`sqrt` (`fcvt` with rounding mode, `fsqrt.d`) in the platform layer; or the course toolchain with an `ilp32d` newlib | up to −6 % | small; software only |
| blit (16 %) | **blitter/DMA accelerator** (SystemC/TLM): reads the 8-bit frame from RAM, converts it via a palette RAM and writes the scaled RGB565 picture to the framebuffer; timing model with bus-width bursts | −14 % (16 → ~2 ms) | medium; needs a new device in the VP and a driver |
| blit | 8-bit indexed framebuffer mode (palette in the display device) | −16 %, only 1/8 of the data | changes the display device |
| blit | RVV (`vluxei` gather from the palette, `vse32`) | large in this timing model, but see note 4 | timing model gives vector memory ops 1 cycle → needs a calibrated model first |
| `D_DrawSpans8` (24 %) | span-rasteriser accelerator or custom instruction (texel address from s/t fixed point: `((t>>16)*width + (s>>16))`) | up to −20 % | large; the engine's per-span state (s, t, sstep, tstep, z) would have to go to the device |
| `R_DrawSurfaceBlock8` (17 %) | Zb* (shift-add `sh1add`/`sh2add`), surface-cache builder accelerator | small (Zb*) to large (accelerator) | Zb* is cheap to try once the toolchain supports it |
| everything | a cache/latency model calibrated on real hardware (instead of 4 cycles per load/store) | — | changes the absolute numbers, not the ranking of the hotspots |

Phase 6 implements the first two rows.

## M8 – Acceleration: hardware-double math and a palette blitter (2026-12-09)

Two of the options from the M7 discussion are implemented: one in software and one as a SystemC/TLM device.

### 1. Hardware-double `floor`/`ceil`/`sqrt`/`sin`/`cos` (software)

[`apps/quake/fastmath.c`](../apps/quake/fastmath.c) replaces the soft-float libm routines of the Arch newlib
(`rv32imafc` without D):

- `floor`/`ceil` with `fcvt.w.d` in the rounding modes `rdn`/`rup` (and the 2^52 trick for |x| ≥ 2^31 − 1),
  `sqrt` with `fsqrt.d`. They override libm at link time.
- `sin`/`cos`: the same fdlibm algorithm as newlib (argument reduction for |x| < 2^19·π/2, identical kernel
  polynomials), but computed with the FPU and without fused multiply-add. The engine calls them via
  `-Dsin=qg_sin -Dcos=qg_cos`; larger arguments still go to libm.
- **Correctness:** [`apps/mathtest`](../apps/mathtest/main.c) (`make run-mathtest`) compares all functions bit by bit
  with newlib on the VP: 100,041 values (special cases, random bit patterns, values around integers and
  around multiples of π/2, Quake angles): **0 mismatches**. The test found one bug on the way:
  `ceil(2147483647.5)` saturated in `fcvt.w.d`.
- `make quake FASTMATH=0` builds the old variant (`build/rv32-libm/`) for comparisons.

### 2. Palette blitter (SystemC/TLM accelerator)

[`patches/riscv-vp-plusplus/0002-palette-blitter.patch`](../patches/riscv-vp-plusplus/0002-palette-blitter.patch) adds
a DMA device `PaletteBlitter` at `0x13000000` to the linux VPs (header-only module
`platform/common/palette_blitter.h`, second bus initiator next to the cores):

- registers: source address/stride/size, destination address/stride, scale (1 or 2), start, busy flag,
  256-entry palette RAM (RGB565);
- it reads every source line from RAM over the system bus, converts it through the palette and writes the line
  (2× scaled: two lines of 640 pixels) to the framebuffer with real TLM transactions;
- **timing model:** 32-bit bus at 100 MHz, 4 setup cycles per burst, one read burst per source line and one write
  burst per destination line; the palette lookup is pipelined (1 pixel/cycle) and overlaps the writes. Per frame:
  240 × (84 + 2 × 324) = **175,680 cycles = 1.76 ms**, plus the delays the targets annotate. The device waits for
  this time in SystemC before it clears the busy flag.
- guest driver in [`apps/quake/qg_vp.c`](../apps/quake/qg_vp.c) (`-qgblit`): writes the palette when it changed,
  programs the registers, starts the blit and polls the busy flag (synchronous, because Quake renders the next
  frame into the same buffer).

The profile confirms the model: `QG_DrawFrame` takes 1.77 ms per frame instead of 16.1 ms (175,680 cycles + register accesses).

### Results

`timedemo demo1`, shareware, RV32, `--use-dmi --use-dbbcache --use-lscache`, quantum 100 µs, two runs per variant
one after the other (identical results within 0.01 sim FPS). Host: 32 threads. Command: `scripts/bench-accel.sh`;
raw data: [results/m8-accel.jsonl](results/m8-accel.jsonl).

| Variant | sim FPS | vs. baseline | Minstr / frame | sim ms / frame | wall FPS | vs. baseline |
|---|---|---|---|---|---|---|
| baseline (newlib libm, CPU blit) | 10.08 | – | 4.88 | 99.2 | 31.6 | – |
| hardware-double math | 10.68 | +6.0 % | 4.53 | 93.6 | 33.4 | +5.7 % |
| palette blitter | 11.73 | +16.3 % | 4.28 | 85.3 | 44.4 | +41 % |
| **both** | **12.54** | **+24.4 %** | **3.94** | **79.7** | **47.7** | **+51 %** |

Observations:

1. The two measures add up almost exactly (6.0 % + 16.3 % of the frame time), as expected from the profile.
2. The blitter helps the wall-clock speed even more than the simulated speed: the ISS no longer has to
   interpret 153,600 framebuffer stores per frame (each one a TLM transaction without DMI); the device copies
   whole lines with one transaction each.
3. The baseline values differ slightly from M6 (10.08 vs. 10.11 sim FPS) because this is a new build with a
   different host compiler for VP++ (GCC 16); all M8 variants were measured with the same VP binary.
4. With the polling loop the instruction count during the blit depends on the quantum: at 10 ns the profile run
   gives 3.90 Minstr/frame and 78.9 ms/frame for "both", at 100 µs the timedemo gives 3.94 Minstr and 79.7 ms
   (1 % apart: with a large quantum the CPU notices the end of the blit up to one quantum late).
   An interrupt instead of polling would remove this.

### Profile after the acceleration

Command: `scripts/profile-run.sh --tag m8-both --extra-args "-qgblit"` (quantum 10 ns); raw output:
[results/m8-profile-demo1.txt](results/m8-profile-demo1.txt). Top 15 functions, values per frame:

| Function | sim time % | sim ms / frame | instr % | Minstr / frame | core cycles % | memory/bus share of its time | CPI (incl. memory) |
|---|---|---|---|---|---|---|---|
| `D_DrawSpans8` | 30.3 | 23.92 | 31.4 | 1.224 | 30.4 | 0 % | 1.95 |
| `R_DrawSurfaceBlock8_mip0` | 11.8 | 9.33 | 11.3 | 0.439 | 11.8 | 1 % | 2.12 |
| `R_DrawSurfaceBlock8_mip1` | 8.3 | 6.56 | 7.9 | 0.307 | 8.4 | 0 % | 2.14 |
| `D_DrawZSpans` | 6.1 | 4.78 | 8.2 | 0.321 | 6.1 | 0 % | 1.49 |
| `D_PolysetDrawSpans8` | 5.3 | 4.14 | 4.9 | 0.191 | 5.3 | 0 % | 2.17 |
| `R_LeadingEdge` | 3.6 | 2.86 | 3.1 | 0.120 | 3.6 | 0 % | 2.38 |
| `D_PolysetScanLeftEdge` | 3.4 | 2.65 | 2.6 | 0.100 | 3.4 | 0 % | 2.66 |
| `D_DrawTurbulent8Span` | 2.9 | 2.26 | 2.5 | 0.097 | 2.9 | 0 % | 2.33 |
| `R_RenderFace` | 2.5 | 1.98 | 2.3 | 0.090 | 2.5 | 1 % | 2.21 |
| `R_TrailingEdge.part.0` | 2.3 | 1.84 | 1.6 | 0.062 | 2.4 | 0 % | 2.96 |
| `QG_DrawFrame` | 2.2 | 1.76 | 1.9 | 0.076 | 1.9 | 14 % | 2.33 |
| `R_EmitEdge` | 2.0 | 1.57 | 2.3 | 0.090 | 2.0 | 0 % | 1.74 |
| `R_GenerateSpans` | 1.7 | 1.34 | 1.6 | 0.063 | 1.7 | 0 % | 2.12 |
| `R_RecursiveWorldNode` | 1.7 | 1.32 | 1.9 | 0.075 | 1.7 | 0 % | 1.76 |
| `R_StepActiveU` | 1.6 | 1.28 | 1.1 | 0.041 | 1.6 | 0 % | 3.11 |
| **total** | 100 | 78.87 | 100 | 3.900 | 100 | 1 % | 2.02 |

The soft-float routines (`__muldf3`, `__adddf3`, `__subdf3`, `ceil`, `__kernel_sin`/`cos`) are gone from the profile.
`QG_DrawFrame` now consists of programming the blitter and polling its busy flag; its "memory/bus share" of 14 %
is the time the CPU waits for the device.

The rasteriser (`D_DrawSpans8`, `R_DrawSurfaceBlock8_*`) is now clearly the dominant cost; the next steps would be
the span-rasteriser options from M7.

### Videos

| Video | Content |
|---|---|
| [m8-cpu-vs-blitter-timedemo.webm](videos/m8-cpu-vs-blitter-timedemo.webm) | `timedemo demo1` side by side: CPU blit (left) vs. palette blitter (right), both real-time recordings at quantum 100 µs |
| [showcase-attract-demo1.webm](videos/showcase-attract-demo1.webm) | start-up and attract mode (`demo1`), CPU blit |
| [showcase-new-game-start.webm](videos/showcase-new-game-start.webm) | menu → new game, walking and shooting on the start map (scripted VNC input) |
| [showcase-full-e2m1-blitter.webm](videos/showcase-full-e2m1-blitter.webm) | full version, E2M1, with the palette blitter |

The videos are recorded from the VNC framebuffer with [`scripts/record-showcase.sh`](../scripts/record-showcase.sh) /
[`scripts/vnc-record.py`](../scripts/vnc-record.py) (VP9/WebM via ffmpeg, scripted keyboard input). The recorder does
not influence the measurements: simulated time does not depend on VNC at all, and the wall-clock FPS of
`timedemo demo1` was 31.85 without and 31.8 with a running recording
([results/recorder-overhead.jsonl](results/recorder-overhead.jsonl)). Benchmark and profile runs are never recorded.

## M9 – Phase 8: 30 simulated FPS, span unit, higher resolutions (2026-12-09)

Goal: at least 30 simulated FPS at 320×240 and playable higher resolutions. Plain-language summary for the
presentation: [optimization.md](optimization.md).

### Measures

| # | Measure | Where |
|---|---|---|
| 1 | `-O3` and Zba/Zbb/Zbs (implemented by the VP++ ISS) as default; `OPT`/`ISA_EXT`/`VARIANT` Makefile variables; a flag stamp rebuilds everything when the flags change | `Makefile` |
| 2 | `D_DrawSpans8`: globals in locals (char stores alias everything, `cachewidth` was reloaded per pixel), texel address stepped with the carries of the 16-bit fractions instead of `(t>>16)*cachewidth` per pixel | `apps/quake/engine/d_scan.c` |
| 3 | `R_DrawSurfaceBlock8_mip*`: locals, 32-bit texel loads and lit-pixel stores when aligned, same (partly unsigned) light arithmetic as the original | `apps/quake/engine/r_surf.c` |
| 4 | Palette blitter: the targets of VP++ never set the TLM response status (the ISS sets `TLM_OK_RESPONSE` before `b_transport`); the blitter left it `INCOMPLETE` and printed a SystemC warning for every line (2.8 M lines per timedemo, ~20 % of the host time; the picture was correct). Fixed; the blitter now runs asynchronously on a second frame buffer (`vid.numpages = 2`) | `patches/riscv-vp-plusplus/0002-*`, `apps/quake/engine/vid_null.c`, `apps/quake/qg_vp.c` |
| 5 | **Span unit**: SystemC/TLM accelerator at `0x13001000`, command ring (128 × 32 words) in guest RAM. Commands: textured spans + z (`D_DrawSpans8`, `D_DrawZSpans`), turbulent spans + z (`Turbulent8`), surface building (`R_DrawSurface` with the block drawers; the lightmap is built by the CPU directly into a slot of the ring). The guest continues after queueing; it waits at the end of `D_DrawSurfaces` (span buffer reuse, z buffer for the models), in `D_SCAlloc` (fragment header inside data the unit may still read; with `-qgspan` only also on every eviction and redraw of a cache block) and in `D_FlushCaches`. Options `-qgspan` (spans) and `-qgsurf` (spans + surfaces) | `patches/riscv-vp-plusplus/0003-*`, `apps/quake/spanunit.c`, `apps/quake/engine/d_edge.c`, `d_surf.c`, `r_surf.c` |
| 6 | Bit-exact device: GCC fuses `a*b+c` into `fmadd.s` on RISC-V; the engine is now compiled with `-ffp-contract=off` and the device code with contraction off, float→int conversions use the RISC-V saturation semantics | `Makefile`, `span_unit.h` |
| 7 | Run-time resolution `-qgres WxH` (320…800 × 200…480, W multiple of 8): buffers allocated in `VID_Init`, 2× scaling if it fits, else 1×; `maxwarpwidth/height` limited to 320×200 like WinQuake (the original allowed 240 lines, but the warp buffer in `r_main.c` has 200) | `apps/quake/engine/vid_null.c`, `apps/quake/qg_vp.c` |

Span unit timing model (100 MHz, 32-bit bus, 4 setup cycles per burst like the blitter): descriptor fetch, per span
espan fetch + 12 setup cycles + 1 cycle per pixel + colour and z write bursts; surfaces: per block row a texel read
burst, 1 texel/cycle (on-chip colormap), a write burst. Stages are not overlapped (conservative). Memory is accessed
directly (like the ISS with DMI); the traffic is accounted for in the timing model.

### Correctness: frame hash

`scripts/timedemo.py --hash` runs `timedemo demo1` with `-qgcrc`: the platform layer then uses a fixed clock
(20 ms per main-loop iteration, otherwise the demo interpolation follows the host speed) and prints an FNV hash over
all frames, skipping the first 30 (they still show the console with the build time). Results:

| Build / mode | 320×240 | 640×480 |
|---|---|---|
| original engine loops (`FASTRENDER=0`), CPU | `34cd7cc1` | |
| optimised loops, CPU | `34cd7cc1` | `d90aecdb` |
| `-qgspan` | `34cd7cc1` | |
| `-qgsurf` (+ double-buffered blitter) | `34cd7cc1` | `d90aecdb` |

(Before `-ffp-contract=off` the CPU builds gave `fb1ae1f6`, identical for O2/O3 and original/optimised loops.)

### Results

`timedemo demo1`, shareware, RV32, `--use-dmi --use-dbbcache --use-lscache`, quantum 100 µs, sequential runs on the
16-core host (another VP was running on the host at the same time, wall-clock values ±3 %).
Command: `scripts/bench-phase8.sh`; raw data: [results/m9-phase8.jsonl](results/m9-phase8.jsonl).

| Variant (320×240) | sim FPS | sim ms / frame | Minstr / frame | wall FPS |
|---|---|---|---|---|
| M8 state (original loops, `-O2`), blitter | 12.69 | 78.8 | 3.93 | 57.3 |
| + `-O3`, Zba/Zbb/Zbs | 13.95 | 71.7 | 3.40 | 61.0 |
| + optimised loops | 15.65 | 63.9 | 3.67 | 60.5 |
| + span unit (`-qgspan`) | 24.40 | 41.0 | 2.03 | 84.5 |
| **+ surface building (`-qgsurf`)** | **30.58** | **32.7** | **1.49** | **98.6** |

The M8 state measures 57.3 instead of 47.7 wall FPS because of the blitter warning fix and the asynchronous blit.

| Resolution | CPU (optimised loops): sim / wall FPS | `-qgsurf`: sim / wall FPS |
|---|---|---|
| 320×240 (2×) | 15.65 / 60.5 | 30.58 / 98.6 |
| 400×240 (2×, fills 800×480) | 14.17 / 55.3 | 30.04 / 95.7 |
| 640×480 (1×) | 5.37 / 21.3 | 14.15 / 47.8 |
| 800×480 (1×, fills the screen) | 4.70 / 19.8 | 14.03 / 45.0 |

Tried without effect on the wall-clock speed (same timedemo): TLM quantum 1 ms (58.5 vs. 57.7 FPS), VP built with
`-march=native` (58.6), PGO build of the VP trained on three timedemo runs (58.0). A host profile (gperftools) shows
the ISS dispatcher `exec_steps` as the main cost; it is limited by indirect jumps, which these options do not change.

### Profile with all accelerations

Command: `scripts/profile-run.sh --tag m9-surf --extra-args "-qgblit -qgsurf" --save` (quantum 10 ns);
[results/m9-surf-profile.md](results/m9-surf-profile.md). Total 30.76 ms and 1.41 Minstr per frame (32.5 FPS at this quantum).

| Function | sim % | sim ms / frame |
|---|---|---|
| `D_PolysetDrawSpans8` (alias models) | 13.2 | 4.06 |
| `R_GenerateSpans` | 10.1 | 3.11 |
| `R_LeadingEdge` | 8.8 | 2.71 |
| `D_PolysetScanLeftEdge` | 8.4 | 2.57 |
| `R_RenderFace` | 6.3 | 1.93 |
| `D_SpanUnitWait` (waiting for the unit at the end of `D_DrawSurfaces`) | 6.0 | 1.84 |
| `R_EmitEdge` | 5.1 | 1.57 |
| `R_RecursiveWorldNode` | 4.2 | 1.30 |
| `R_StepActiveU` | 4.1 | 1.27 |

The pixel work of the world is gone from the CPU; what remains are the alias models (~10 ms with setup) and the
edge/span setup (~13 ms). `QG_DrawFrame` no longer appears (asynchronous blit).

### Screenshots

| 400×240 (full screen) | 640×480 | 800×480 |
|---|---|---|
| ![](screenshots/m9-res-400x240.png) | ![](screenshots/m9-res-640x480.png) | ![](screenshots/m9-res-800x480.png) |

### Videos

| Video | Content |
|---|---|
| [m9-cpu-vs-spanunit-timedemo.webm](videos/m9-cpu-vs-spanunit-timedemo.webm) | `timedemo demo1` side by side, real time at quantum 100 µs: blitter only (left) vs. span unit `-qgsurf` (right, finishes the demo in about half the time) |
| [m9-showcase-400x240-fullscreen.webm](videos/m9-showcase-400x240-fullscreen.webm) | attract mode at 400×240, 2× scaled to the full 800×480 screen, `-qgblit -qgsurf` |
| [m9-showcase-640x480.webm](videos/m9-showcase-640x480.webm) | attract mode at 640×480, `-qgblit -qgsurf` |
