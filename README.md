# Quake on Bare-Metal RISC-V VP++

Port of Quake 1 ([quakegeneric](https://github.com/erysdren/quakegeneric), WinQuake software renderer)
to run bare-metal on the `linux*-vp` platforms of [RISC-V VP++](https://github.com/ics-jku/riscv-vp-plusplus),
using the VNC framebuffer and input devices.

Course project P03 of *KV Practical Introduction to Modern System Design with C++* (JKU, 2026W).
See [plan.md](plan.md) for the project plan and [docs/proposal.md](docs/proposal.md) for the proposal.

## Status

Quake runs bare-metal on `linux32-sc-vp` (shareware and full version) and is playable via VNC.
With all ISS optimisations and a TLM quantum of 100 µs, `timedemo demo1` reaches 10.1 FPS in simulated time
(100 MHz model) and 18–32 FPS wall-clock depending on the host. With the accelerations of Phase 6
(hardware-double math, palette blitter `-qgblit`) it reaches **12.5 FPS simulated (+24 %)** and 47.7 FPS
wall-clock on a 32-thread host (+51 %). A hotspot profile (M7) shows where the time goes.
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
```

Exit the VP with `Ctrl-a` followed by `Ctrl-x`.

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
`-qgblit` (use the palette blitter of the patched VP instead of the CPU for the framebuffer copy).

### Patches to RISC-V VP++

`make vp` (`scripts/build-vp.sh`) applies the patches in `patches/riscv-vp-plusplus/` to the submodule:

| Patch | Content |
|---|---|
| `0001-iss-region-profiler.patch` | exact per-region profile of instructions, core cycles and simulated time (env `VP_PROFILE=<file>`) |
| `0002-palette-blitter.patch` | palette blitter: DMA device at `0x13000000` that converts the 8-bit frame to RGB565 and writes it 2× scaled to the framebuffer, with a bus timing model |

Without `VP_PROFILE` and without `-qgblit` the patched VP behaves like the original.

## Layout

| Path | Content |
|---|---|
| `bsp/` | bare-metal board support: startup code, linker script, drivers, trap handler (misaligned-access emulation), newlib syscalls, MRAM file system |
| `apps/hello/` | Phase 1 test program (UART, framebuffer test pattern, input echo) |
| `apps/quake/` | quakegeneric platform layer (`qg_vp.c`), system driver (`sys_vp.c`), hardware-double `floor`/`ceil`/`sqrt` (`fastmath.c`) |
| `apps/mathtest/` | bit-exact test of `fastmath.c` against newlib's libm |
| `patches/` | patches to RISC-V VP++ (profiler, palette blitter) |
| `scripts/` | build/run helpers, data image tool, benchmarks, VNC screenshot tool |
| `third_party/` | submodules: RISC-V VP++, quakegeneric |
| `docs/` | proposal, milestones with screenshots and videos, measurement results, VP++ findings, playtest checklist, AI usage log |

## License

Own code: GPL-2.0-or-later (to match the Quake source). Third-party code keeps its own license
(RISC-V VP++: MIT, quakegeneric/Quake: GPL-2.0).
