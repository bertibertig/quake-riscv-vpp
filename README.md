# Quake on Bare-Metal RISC-V VP++

Port of Quake 1 ([quakegeneric](https://github.com/erysdren/quakegeneric), WinQuake software renderer)
to run bare-metal on the `linux*-vp` platforms of [RISC-V VP++](https://github.com/ics-jku/riscv-vp-plusplus),
using the VNC framebuffer and input devices.

Course project P03 of *KV Practical Introduction to Modern System Design with C++* (JKU, 2026W).
See [plan.md](plan.md) for the project plan and [docs/proposal.md](docs/proposal.md) for the proposal.

## Status

Quake runs bare-metal on `linux32-sc-vp` (shareware and full version) and is playable via VNC.
`timedemo demo1` at 320×240 reaches **30.6 FPS in simulated time** (100 MHz model) and **98.6 FPS wall-clock**
(what the VNC user sees) with all accelerations: optimised engine loops, the palette blitter and the span unit,
a texture-mapping accelerator added to VP++ (start values: 10.1 / 31.6 FPS). Higher resolutions up to 800×480
are selectable at run time (640×480: 14.1 simulated / 47.8 wall-clock FPS).

For the presentation: [docs/implementation.md](docs/implementation.md) (how the port works) and
[docs/optimization.md](docs/optimization.md) (how it was made 3× faster), both in plain language.
Progress, screenshots, videos and measurements: [docs/milestones.md](docs/milestones.md); notes on VP++ timing:
[docs/vp-findings.md](docs/vp-findings.md); playtest checklist: [docs/playtest.md](docs/playtest.md).

## Dependencies

### 1. Host packages (to build RISC-V VP++ and run the scripts)

RISC-V VP++ needs a C++ compiler, CMake, Boost (`iostreams`, `program_options`, `log`), libvncserver
and nlohmann-json. SystemC is vendored by VP++ and built automatically (no separate installation needed).
The scripts need Python 3 and Pillow (screenshots).

**Arch Linux / Garuda / Manjaro**

```bash
sudo pacman -S --needed base-devel git cmake python python-pillow boost boost-libs libvncserver nlohmann-json qt5-base gperftools tigervnc
```

**Debian 13 / Ubuntu** (package list from the VP++ README and the course VM)

```bash
sudo apt install build-essential git cmake python3 python3-pil libboost-iostreams-dev libboost-program-options-dev libboost-log-dev libvncserver-dev nlohmann-json3-dev qtbase5-dev libgoogle-perftools-dev xtightvncviewer
```

### 2. Bare-metal RISC-V toolchain (GCC + newlib)

The Makefile auto-detects the prefix `riscv64-elf-` or `riscv64-unknown-elf-` (override with `CROSS=...`).

- **Arch Linux packages** (used for development of this project):

  ```bash
  sudo pacman -S --needed riscv64-elf-gcc riscv64-elf-newlib riscv64-elf-binutils riscv64-elf-gdb
  ```

  Limitations: the RV32 newlib exists only as `rv32imafc/ilp32f` (the Makefile then uses `-mabi=ilp32f`
  automatically), and the newlib is built with `-mcmodel=medlow`, so **RV64 builds do not link**
  (RAM starts at `0x80000000`). RV32 works fine.
- **Course toolchain** `riscv-gnu-toolchain-multi-2026.08.07` (Debian build, see the course material):
  install it to `/opt` and run `source /opt/riscv-gnu-toolchain-multi-2026.08.07/env.sh`.
  It has `rv32imafdc/ilp32d`, vector multilibs and a `medany` newlib, so it also supports RV64 and RVV.

### 3. A VNC viewer

Any VNC viewer works, e.g. TigerVNC `vncviewer`, `gvncviewer` or Remmina. The VP listens on port 5900.

### 4. Game data (not in the repository)

- Shareware: `ID1/PAK0.PAK` of Quake 1.06 shareware (freely distributable).
- Full version (optional): `Id1/PAK0.PAK` and `Id1/PAK1.PAK`, e.g. from the GOG release.

Default paths are `~/Games/Quake-Shareware/ID1` and `~/Games/Heroic/Quake/Id1` (if the shareware directory does not exist, the identical `PAK0.PAK` of the full version is used); override them with
`QUAKE_SHAREWARE=...` / `QUAKE_FULL=...` (Makefile variables and environment variables for the scripts).
The data is packed into an image under `build/data/`. VP++ writes into this image, so the original
files are never used directly, and they are never committed.

## Build and run

```bash
git clone --recursive https://github.com/bertibertig/quake-riscv-vpp.git
cd quake-riscv-vpp
# (if cloned without --recursive: git submodule update --init)

make vp            # build RISC-V VP++ (release build, takes several minutes)
make hello         # bare-metal test program (RV32)
make run-hello     # run it; connect with: vncviewer localhost:5900 (ESC quits)
make quake         # build Quake (RV32)
make run-quake     # run the shareware, VNC on port 5900
make run-quake GAME=full QUAKE_ARGS='+map e2m1'   # full version, with a Quake command line
make run-quake QUANTUM=100000 QUAKE_ARGS='-qgblit -qgsurf -qgres 400x240'   # fastest, full screen (patched VP)
```

Exit the VP with `Ctrl-a` followed by `Ctrl-x`.

For playtesting, one command builds the image, starts the VP with the fastest settings and opens the VNC
viewer as soon as the VP is ready (`--help` lists all options):

```bash
scripts/playtest.sh                                   # shareware, -qgblit -qgsurf -qgres 400x240
scripts/playtest.sh --full --map e2m1 --res 640x480   # full version, straight into a map
scripts/playtest.sh --preset plain                    # without accelerators, for comparison
```

`make run-quake` uses all ISS optimisations (`--use-dmi --use-dbbcache --use-lscache`) with the default
TLM quantum of 10 ns. For smoother interactive play, use a larger quantum (about 5x faster):

```bash
make run-quake QUANTUM=100000
```

## Benchmarks and tools

```bash
scripts/timedemo.py --game shareware --quantum 100000          # one configuration (wall-clock + simulated FPS)
scripts/bench-matrix.sh docs/results/matrix.jsonl 3            # full option matrix (takes hours)
scripts/vnc-screenshot.py shot.png --send key:esc key:enter    # screenshot + automated input via VNC
scripts/mkimage.py out.img id1/pak0.pak=/path/PAK0.PAK 'quake.args=@+map e1m1'   # build a data image
scripts/profile-run.sh --save                                   # hotspot profile of timedemo demo1 (M7)
scripts/bench-accel.sh                                          # before/after measurement of the accelerations (M8)
scripts/bench-phase8.sh                                         # step-by-step measurement of Phase 8 and the resolutions (M9)
scripts/timedemo.py --hash --extra-args=-qgsurf                 # frame hash of demo1 (renderer regression test)
scripts/record-showcase.sh out.webm --duration 60 --script "10:key:esc 13:key:enter"   # WebM video with scripted input
make run-mathtest                                               # bit-exact test of apps/quake/fastmath.c on the VP
```

Video recording (`scripts/vnc-record.py`, used by `record-showcase.sh`) reads the VNC framebuffer in the
VP's native RGB565 format, requests at most one update per video frame and runs with `nice` on other CPUs.
Measured effect on `timedemo demo1`: 31.85 vs. 31.8 wall-clock FPS without/with recording (noise),
simulated time unchanged ([results/recorder-overhead.jsonl](docs/results/recorder-overhead.jsonl)).
Benchmark and profile runs are never recorded.

Quake command-line options added by this port (put them into `QUAKE_ARGS` / `quake.args`):
`-mem <MB>` (hunk size, default 32), `-qgstats <N>` (statistics on the UART every N frames),
`-qgexit` (power off after a timedemo), `-qgexitstart` (power off when the timed interval starts),
`-qgblit` (use the palette blitter of the patched VP instead of the CPU for the framebuffer copy; asynchronous,
two frame buffers), `-qgspan` (the span unit of the patched VP draws the textured, turbulent and z spans),
`-qgsurf` (as `-qgspan`, and the unit also builds the surface cache), `-qgres WxH` (rendering resolution,
320…800 × 200…480, default 320×240), `-qgcrc` (frame hash with a fixed clock, used by `timedemo.py --hash`).

Build options: `OPT` (default `-O3`), `ISA_EXT` (default `_zba_zbb_zbs`), `FASTRENDER=0` (original engine loops),
`FASTMATH=0` (newlib libm), `VARIANT=name` (build directory `build/rv32-name`), e.g. `make quake FASTRENDER=0 VARIANT=ref`.
`VP_BIN=<dir>` makes the scripts use another VP build.

### Patches to RISC-V VP++

`make vp` (`scripts/build-vp.sh`) applies the patches in `patches/riscv-vp-plusplus/` to the submodule:

| Patch | Content |
|---|---|
| `0001-iss-region-profiler.patch` | exact per-region profile of instructions, core cycles and simulated time (env `VP_PROFILE=<file>`) |
| `0002-palette-blitter.patch` | palette blitter: DMA device at `0x13000000` that converts the 8-bit frame to RGB565 and writes it 2× scaled to the framebuffer, with a bus timing model |
| `0003-span-unit.patch` | span unit: texture-mapping / surface-cache accelerator at `0x13001000` with a command ring in RAM and a timing model, bit-exact with the engine's C code |

Without `VP_PROFILE` and without the Quake options `-qgblit`/`-qgspan`/`-qgsurf` the patched VP behaves like the original.
`scripts/build-vp.sh` remembers the applied patch set and reapplies all patches when it changes.

## Folder structure

```
quake-riscv-vpp/
├── Makefile                 build of the bare-metal programs, data images, `make vp`, `make run-quake`
├── plan.md                  project plan with all phases and their status
├── README.md                this file
├── .github/workflows/       CI: builds the bare-metal programs
├── bsp/                     board support package: everything a program needs without an OS
│   ├── crt0.S               start-up code (stack, BSS, FPU, trap vector, park other harts)
│   ├── link.ld              linker script (program in RAM at 0x80000000)
│   ├── platform.h           addresses of the VP++ devices
│   ├── bsp.c, bsp.h         UART, framebuffer, keyboard/mouse drivers, timer, power-off
│   ├── syscalls.c           newlib glue: printf → UART, malloc → heap, files → mramfs
│   ├── mramfs.c, mramfs.h   read-only file system on the game data image (+ RAM files)
│   └── trap.c               trap handler, emulates misaligned loads/stores
├── apps/
│   ├── hello/               Phase 1 test program (UART, test pattern, input echo)
│   ├── mathtest/            bit-exact test of apps/quake/fastmath.c against newlib
│   └── quake/               the Quake port
│       ├── qg_vp.c          platform layer: video, blitter, input, command line, statistics, frame hash
│       ├── sys_vp.c         system driver: clock, files, errors
│       ├── fastmath.c       floor/ceil/sqrt/sin/cos with the hardware FPU
│       ├── spanunit.c, .h   driver for the span unit (command ring)
│       └── engine/          modified copies of engine files (marked [quake-riscv-vpp])
│           ├── d_scan.c     faster textured span loop
│           ├── r_surf.c     faster surface lighting, surface building on the span unit
│           ├── d_edge.c     hands surfaces to the span unit
│           ├── d_surf.c     surface cache: waits for the span unit before reusing memory
│           └── vid_null.c   run-time resolution, two frame buffers
├── patches/riscv-vp-plusplus/   my extensions of the simulator (applied by scripts/build-vp.sh)
│   ├── 0001-iss-region-profiler.patch
│   ├── 0002-palette-blitter.patch
│   └── 0003-span-unit.patch
├── scripts/
│   ├── build-vp.sh          applies the patches, builds RISC-V VP++
│   ├── run-vp.sh            starts a program on the VP
│   ├── playtest.sh          one-command playtest: starts Quake + opens the VNC viewer
│   ├── mkimage.py           packs game files + command line into a data image
│   ├── timedemo.py          benchmark: wall-clock + simulated FPS, frame hash
│   ├── bench-*.sh           measurement series (matrix M6, accelerations M8, Phase 8 M9)
│   ├── matrix-table.py      table from the matrix results
│   ├── profile-run.sh, profile.py   hotspot profile with the region profiler
│   ├── vnc-screenshot.py    screenshot + scripted input via VNC
│   └── vnc-record.py, record-showcase.sh, recorder-overhead.sh   WebM videos via VNC
├── docs/
│   ├── implementation.md    how the port works (presentation, plain language)
│   ├── optimization.md      how it was made fast (presentation, plain language)
│   ├── milestones.md        progress M0–M9 with measurements, screenshots, videos
│   ├── vp-findings.md       observations about VP++ (time model, bugs)
│   ├── playtest.md          what to check when playing
│   ├── proposal.md          project proposal
│   ├── ai-usage.md          log of AI tool usage (course rule)
│   ├── results/             raw measurement data and profiles
│   ├── screenshots/         screenshots per milestone
│   └── videos/              milestone and showcase videos (WebM)
├── third_party/             git submodules
│   ├── riscv-vp-plusplus/   RISC-V VP++ (the simulator)
│   └── quakegeneric/        Quake engine (WinQuake software renderer)
└── build/                   build output, data images, logs (not committed)
```

## License

Own code: GPL-2.0-or-later (to match the Quake source). Third-party code keeps its own license
(RISC-V VP++: MIT, quakegeneric/Quake: GPL-2.0).
