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
docs/                proposal, AI usage log, measurement results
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
- [ ] `QG_Init/QG_DrawFrame/QG_SetPalette/QG_GetKey/QG_GetMouseMove/QG_Quit`
- [ ] 8-bit palette → RGB565 conversion, 320×240 → 640×480 scaling (centred on 800×480)
- [ ] Linux keycode → Quake key mapping, pointer → relative mouse movement
- [ ] `Sys_FloatTime` from CLINT `mtime`
- [ ] File I/O: `pak0.pak` served from MRAM (`--mram-root-image`), read-only, zero-copy

### Phase 3 – Engine bring-up
- [ ] Build quakegeneric for RV32IMAFDC, fix toolchain/newlib issues
- [ ] Reach the main menu, start `demo1`, playable via VNC
- [ ] Game data: shareware `pak0.pak` (and/or LibreQuake)

### Phase 4 – Measurement
- [ ] Automated `timedemo demo1` runs, results parsed from UART
- [ ] Matrix over VP++ options (DMI, DBBCache, LSCache, quantum) and resolutions
- [ ] Report simulated FPS, wall-clock FPS, MIPS

### Phase 5 – Analysis
- [ ] Hotspot profile (PC histogram in the ISS or instruction counters per function)
- [ ] Expected hotspots: `D_DrawSpans8`, `R_DrawSurfaceBlock*`, `D_PolysetDraw*`, edge sorting, framebuffer blit (TLM, no DMI)
- [ ] Discussion: ISA extensions (Zb*, Zfh, RVV), accelerators (span rasteriser, surface-cache builder, DMA/blitter)

### Phase 6 – Optional acceleration
- [ ] RVV-optimised blit / palette conversion and/or a SystemC/TLM accelerator with a plausible timing model
- [ ] Before/after measurements

### Stretch goals
- RV64 support (64-bit clean engine) on `linux64-sc-vp`
- Sound (no audio device on the VP; out of scope unless one is added)

## Toolchain

Any bare-metal RISC-V GCC with newlib works. The prefix is configurable:

- Arch Linux: `riscv64-elf-gcc` + `riscv64-elf-newlib` (`CROSS=riscv64-elf-`, default)
- Course VM: `riscv-gnu-toolchain-multi` (`CROSS=riscv64-unknown-elf-` or `riscv32-unknown-elf-`)

## AI usage

AI tools are used in this project (Claude Code). Every use is logged in [docs/ai-usage.md](docs/ai-usage.md),
as required by the course rules.
