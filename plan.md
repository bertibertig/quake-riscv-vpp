# Project Plan: Quake on Bare-Metal RISC-V VP++

Course: *KV Practical Introduction to Modern System Design with C++* (JKU ICS, 2026W)
Project: **P03 – Port a Game to Bare-Metal RISC-V VP++** (own game idea: Quake 1, pending approval)

## Goal

Run Quake 1 (WinQuake software renderer via [quakegeneric](https://github.com/erysdren/quakegeneric))
bare-metal (no OS) on the `linux*-vp` platforms of [RISC-V VP++](https://github.com/ics-jku/riscv-vp-plusplus),
using the VNC framebuffer and VNC keyboard/pointer devices. Measure frame rates across simulation
options, analyse where execution time is spent and discuss/prototype acceleration
(ISA extensions, RVV, SystemC/TLM accelerators).

## Key technical facts (verified from VP++ sources, commit `89f0c8e2`)

| Item | Value |
|---|---|
| Platforms | `linux32-sc-vp` (RV32, 1 GiB RAM), `linux64-sc-vp` (RV64, 2 GiB RAM); harts: 1 monitor + 1 worker |
| RAM | `0x80000000` |
| UART0 (FU540) | `0x10010000` (txdata `+0x00`, bit31 = full; txctrl `+0x08`) |
| CLINT | `0x02000000`, `mtime` at `+0xBFF8`, **1 MHz** (simulated time) |
| Test finisher | `0x00100000` (write `0x5555` = pass/poweroff, `(code<<16)\|0x3333` = fail) |
| Framebuffer (VNCSimpleFB) | `0x11000000`, **800×480 RGB565**, TLM (no DMI), refreshed at 30 Hz |
| Pointer (VNCSimpleInputPtr) | `0x12000000`, IRQ 10 |
| Keyboard (VNCSimpleInputKbd) | `0x12001000`, IRQ 11, Linux keycodes |
| MRAM root (mem-mapped file) | `0x40000000` (64 MiB on RV32, 512 MiB on RV64) → game data (`pak0.pak`) |
| Simulation options | `--use-data-dmi`, `--use-instr-dmi`, `--use-dbbcache`, `--use-lscache`, `--tlm-global-quantum` |

**Important constraints**

- quakegeneric currently compiles **only for 32-bit targets** → primary target is `linux32-sc-vp`
  (RV32IMAFDC). RV64 is a stretch goal (64-bit cleanup of the engine).
- Two notions of frame rate must be distinguished:
  - **simulated FPS** – based on `mtime` (simulated time from the instruction timing model, 100 MHz core clock),
  - **wall-clock FPS** – how fast the simulation runs on the host (depends on ISS optimisations).

## Repository layout

```
bsp/                 bare-metal board support (crt0, linker script, UART, FB, input, timer, newlib syscalls)
apps/hello/          Phase 1: UART hello world + framebuffer test pattern + input echo
apps/quake/          Phase 2+: quakegeneric platform layer (QG_* callbacks)
scripts/             build / run / benchmark helpers
third_party/         git submodules: riscv-vp-plusplus, quakegeneric
data/                game data (not committed; pak0.pak)
patches/             patches to RISC-V VP++ (region profiler, palette blitter), applied by scripts/build-vp.sh
docs/                proposal, AI usage log, measurement results, playtest checklist, videos
```

## Phases

### Phase 1 – Environment & bare-metal bring-up
- [x] Repository, submodules (VP++, quakegeneric), plan, proposal
- [x] Build RISC-V VP++ (`RELEASE_BUILD=ON make vps`)
- [x] Bare-metal BSP: `crt0.S`, linker script, trap handler, newlib syscall stubs, UART console
- [x] `apps/hello`: "Hello" on UART, RGB565 test pattern on the framebuffer, keyboard/pointer echo, clean exit via test finisher
- [x] Verify via VNC (automated: `scripts/vnc-screenshot.py`); first data point: time to fill one full frame
  (see [docs/milestones.md](docs/milestones.md#m1--bare-metal-bring-up-2026-12-09))

### Phase 2 – Platform layer for quakegeneric
- [x] `QG_Init/QG_DrawFrame/QG_SetPalette/QG_GetKey/QG_GetMouseMove/QG_Quit` (`apps/quake/qg_vp.c`)
- [x] 8-bit palette → RGB565 conversion, 320×240 → 640×480 scaling (centred on 800×480)
- [x] Linux keycode → Quake key mapping, pointer → relative mouse movement
- [x] `Sys_FloatTime` from CLINT `mtime` (`apps/quake/sys_vp.c`)
- [x] File I/O: QVFS image in MRAM (`scripts/mkimage.py`, `bsp/mramfs.c`), writable RAM files, `quake.args` command line

### Phase 3 – Engine bring-up
- [x] Build quakegeneric for RV32IMAFDC, fix toolchain/newlib issues (misaligned access emulation in `bsp/trap.c`)
- [x] Reach the main menu, start `demo1`, playable via VNC
- [x] Game data: shareware `pak0.pak` and full version (`pak0.pak` + `pak1.pak`)

### Phase 4 – Measurement
- [x] Automated `timedemo demo1` runs, results parsed from UART (`scripts/timedemo.py`)
- [x] Matrix over VP++ options (DMI, DBBCache, LSCache, quantum) (`scripts/bench-matrix.sh`); resolutions still open (quakegeneric renders at a compile-time resolution of 320×240)
- [x] Report simulated FPS, wall-clock FPS, MIPS (M6; simulated time from SystemC, see `docs/vp-findings.md`)

### Phase 5 – Analysis
- [x] Hotspot profile: region profiler in the ISS (`patches/riscv-vp-plusplus/0001-*`, `scripts/profile-run.sh`, `scripts/profile.py`), exact per-function instructions, core cycles and simulated time (M7)
- [x] Hotspots confirmed: `D_DrawSpans8` 24 %, blit 16 %, `R_DrawSurfaceBlock8_*` 17 %, edge setup 14 %, alias models 11 %, soft-float libm 6 %
- [x] Discussion: ISA extensions (Zb*, RVV), accelerators (span rasteriser, surface-cache builder, DMA/blitter), timing-model caveats (M7, `docs/vp-findings.md` §4)

### Phase 6 – Optional acceleration
- [x] SystemC/TLM palette blitter (DMA) with a bus timing model, guest driver `-qgblit` (`patches/riscv-vp-plusplus/0002-*`)
- [x] Hardware-double `floor`/`ceil`/`sqrt`/`sin`/`cos` instead of the soft-float newlib libm, bit-exact test (`apps/quake/fastmath.c`, `apps/mathtest`)
- [x] Before/after measurements (M8): sim FPS 10.08 → 12.54 (+24 %), wall FPS 31.6 → 47.7 (+51 %)
- [ ] Not done: RVV blit (needs a calibrated timing model for vector loads/stores first, see `docs/vp-findings.md` §4), blitter IRQ instead of polling (span rasteriser: done in Phase 8)

### Phase 7 – Optional audio (sound effects + CD music)
The VP has no audio device, and VNC carries no sound, so this phase adds one.

- [ ] **PCM audio peripheral** (SystemC/TLM): sample ring buffer, sample-rate/format registers,
      play-position register, optional IRQ. Host backends:
  - WAV file written in **simulated time** (deterministic; always correct despite the slow simulation)
  - optional live output (SDL/PulseAudio), expected to stutter because the simulation is slower than real time
- [ ] Guest sound driver (`SNDDMA_Init/SNDDMA_GetDMAPos/SNDDMA_Submit/SNDDMA_Shutdown`); Quake's own
      mixer (`snd_dma.c`/`snd_mix.c`) does the rest. Sound effects come from the PAK files.
- [ ] Measure the mixing cost (share of frame time at 11 kHz / 22 kHz)
- [ ] **CD audio, variant A (preferred): "CD drive" peripheral**: the guest sends only commands
      (play track N, loop, stop, pause/resume, volume) via `cd_*.c`; the device streams raw PCM
      straight from the host BIN/CUE image (GOG `game.gog`/`game.cue`, mission packs `gamea`/`gamed`)
      like a real drive's analogue output. No guest CPU cost, no MRAM space needed.
- [ ] CD audio, variant B (comparison): `scripts/mkimage.py` cuts the tracks out using the cue offsets,
      downsamples them (e.g. 11 kHz mono) into the MRAM image, and the guest mixes them like modern source ports.
      Space: the raw CD audio is ~600 MB, while RV32 MRAM is 64 MiB with ~50 MB already used by `PAK0`+`PAK1`,
      so variant B is realistic only on RV64 (512 MiB) or with heavy downsampling.
- [ ] Ripped audio and disc images are never committed (same rule as the PAK files)

### Phase 8 – Performance and resolutions (goal: ≥ 30 simulated FPS at 320×240, playable higher resolutions)
Plain-language summary for the presentation: [docs/optimization.md](docs/optimization.md); details: M9 in [docs/milestones.md](docs/milestones.md).

- [x] Compiler: `-O3` and Zba/Zbb/Zbs by default (`OPT`, `ISA_EXT`, `VARIANT` in the Makefile; flag changes trigger a rebuild)
- [x] Faster, bit-exact `D_DrawSpans8` and `R_DrawSurfaceBlock8_mip*` (modified engine copies in `apps/quake/engine/`, `FASTRENDER=0` for the original)
- [x] Frame hash regression test (`scripts/timedemo.py --hash`, `-qgcrc`, fixed 20 ms clock)
- [x] Palette blitter: response-status bug fixed (2.8 M warnings per run), asynchronous with double buffering
- [x] **Span unit** (SystemC/TLM, `patches/riscv-vp-plusplus/0003-*`): command ring in RAM; textured, turbulent and z spans (`-qgspan`), surface cache building (`-qgsurf`); bit-exact with `-ffp-contract=off`
- [x] Run-time resolution `-qgres WxH` (320×200 … 800×480, 2× or 1× scaling), warp-buffer overflow fixed
- [x] Measured: 320×240 **30.6 sim FPS / 98.6 wall FPS** (from 10.1 / 31.6); 640×480 14.1 / 47.8 (`scripts/bench-phase8.sh`)
- [x] Tried without gain: TLM quantum 1 ms, VP built with `-march=native`, PGO of the VP
- [ ] Next candidates: alias models (`D_PolysetDrawSpans8`, ~10 ms/frame) on the span unit; edge/span setup (~13 ms); blitter and span unit with an IRQ instead of polling

### Stretch goals
- RV64 support (64-bit clean engine) on `linux64-sc-vp`

## Toolchain

Any bare-metal RISC-V GCC with newlib works. The prefix is configurable:

- Arch Linux: `riscv64-elf-gcc` + `riscv64-elf-newlib` (`CROSS=riscv64-elf-`, default)
- Course VM: `riscv-gnu-toolchain-multi` (`CROSS=riscv64-unknown-elf-` or `riscv32-unknown-elf-`)

## AI usage

AI tools are used in this project (Claude Code). Every use is logged in [docs/ai-usage.md](docs/ai-usage.md),
as required by the course rules.
