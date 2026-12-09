# How the port works

A plain-language explanation of the implementation, written for the presentation.
How it was made fast is explained separately in [optimization.md](optimization.md); measurements and details
are in [milestones.md](milestones.md).

## 1. The big picture

**RISC-V VP++** is a *virtual prototype*: a C++/SystemC program that behaves like a complete RISC-V computer
(CPU, memory, serial port, screen, keyboard, mouse). Quake runs on it **bare-metal**: there is no Linux, no
operating system at all. My program is the only software on the machine.

```
 ┌──────────────────────────── my PC (host) ─────────────────────────────┐
 │                                                                        │
 │  VNC viewer  <── picture ── ┌──────── RISC-V VP++ (simulated computer) ──────┐
 │  (you play)  ── keys/mouse ─>│                                               │
 │                              │  RV32 CPU ── bus ──┬── RAM 1 GiB (Quake)       │
 │                              │                    ├── framebuffer 800x480     │
 │                              │                    ├── keyboard / mouse        │
 │                              │                    ├── UART (text output)      │
 │                              │                    ├── MRAM: game data image   │
 │                              │                    ├── palette blitter    *    │
 │                              │                    └── span unit          *    │
 │                              └───────────────────────────────────────────────┘
 └────────────────────────────────────────────────────────────────────────┘
   * = hardware I added to the simulator (SystemC/TLM)
```

The software has three layers:

```
 ┌──────────────────────────────────────────────┐
 │ Quake engine (id Software, via quakegeneric) │  third_party/quakegeneric
 ├──────────────────────────────────────────────┤
 │ platform layer: video, input, time, files    │  apps/quake/
 ├──────────────────────────────────────────────┤
 │ BSP: start-up, drivers, C library glue       │  bsp/
 └──────────────────────────────────────────────┘
          RISC-V VP++ (the "hardware")             third_party/riscv-vp-plusplus + patches/
```

## 2. Starting a computer without an operating system (`bsp/`)

On a PC, the operating system loads a program, gives it memory and lets it print and open files. Here I have to
do all of that myself. This part is called the **BSP** (board support package).

| Job | How | File |
|---|---|---|
| First instructions after power-on | set up the stack, clear memory, enable the FPU, install the trap handler, call `main` | `crt0.S` |
| Where code and data go in memory | linker script: program at `0x80000000` (start of RAM), heap and stack after it | `link.ld` |
| `printf`, `malloc`, `fopen` | the C library (newlib) calls tiny "system call" functions; mine send text to the UART, hand out heap memory and read files from the game data image | `syscalls.c` |
| Hardware drivers | UART, framebuffer, keyboard, mouse: just reading and writing device registers at fixed addresses | `bsp.c`, `platform.h` |
| Crash safety net | see below | `trap.c` |

**A surprise during bring-up:** the C library sometimes reads or writes a 4-byte value at an address that is
not a multiple of 4. Real RISC-V chips may refuse that ("misaligned access") and VP++ does. Linux hides this;
here the program just crashed. My trap handler now catches these cases and does the access byte by byte,
like the firmware of real RISC-V boards does. It happens only 139 times during start-up, so it costs nothing.

## 3. Getting the game files in (`scripts/mkimage.py`, `bsp/mramfs.c`)

Quake needs its data file `PAK0.PAK` (18 MB of maps, textures, sounds). There is no disk, but VP++ can map a file
from my PC into the address space (the "MRAM" at `0x40000000`).

- `mkimage.py` packs the game files and a small `quake.args` file (the Quake command line) into one image:
  a table of contents followed by the file contents.
- `mramfs.c` is a tiny file system that finds files in this table. Quake's `fopen("id1/pak0.pak")` ends up there.
  Files Quake writes (e.g. `config.cfg`) are kept in RAM.
- The original game files are never used directly and never committed (VP++ writes into the image).

## 4. Connecting Quake to the machine (`apps/quake/`)

**quakegeneric** is a version of Quake's original software renderer (WinQuake, 1996) that needs only six functions
from the platform. I implemented them for VP++ in `qg_vp.c`:

| Function | What it does here |
|---|---|
| `QG_Init` | prepare input, clear the screen |
| `QG_DrawFrame` | show the finished frame: 8-bit picture → 16-bit colours, scaled 2× and centred on the 800×480 VNC screen (by the CPU or by the blitter) |
| `QG_SetPalette` | remember the 256 colours (they change for damage flashes, underwater, …) |
| `QG_GetKey` | read the VNC keyboard and translate Linux key codes into Quake keys |
| `QG_GetMouseMove` | the VNC mouse gives absolute positions; Quake wants movement, so I take the differences |
| `QG_Quit` | nothing to do |

**Time:** Quake needs a clock (`Sys_FloatTime` in `sys_vp.c`). It reads the RISC-V `time` register.
On these VPs that register shows **real time of my PC** (I found and documented a bug in the alternative memory-mapped
timer, see [vp-findings.md](vp-findings.md)). So the game always runs at real speed, however fast the simulation is.

**Resolution** (`apps/quake/engine/vid_null.c`): chosen at start with `-qgres 640x480`; the picture buffers are
allocated then. 320×240 and 400×240 are shown 2× enlarged, larger ones 1:1.

**Engine changes** are kept out of the original source: `apps/quake/engine/` contains modified copies of six
engine files, and the Makefile uses them instead of the originals. Every change is marked `[quake-riscv-vpp]`.

## 5. The hardware I added

The simulator is extended with project patches (`patches/riscv-vp-plusplus/`, applied by `make vp`).

### Palette blitter (copying the picture)

A small DMA engine: the CPU tells it "convert this 8-bit picture with this palette and write it 2× enlarged to the
framebuffer", and it does the whole frame by itself. Quake has two picture buffers: while the blitter copies
frame N, Quake already draws frame N+1 into the other one.

### Span unit (a tiny graphics card)

Quake draws the world as **spans**: horizontal runs of pixels on one screen line that belong to the same wall or
floor. For each pixel it computes which texel of the texture is visible there (with perspective correction) and
its depth. That is the heaviest work of the game, and the span unit does it in hardware.

How CPU and unit talk, a **command ring** (like a queue of order slips in a kitchen):

```
            CPU writes commands                         unit takes them in order
   ┌────┬────┬────┬────┬────┬────┬────┬────┐
   │ S1 │ S2 │ W3 │ S4 │    │    │    │    │   ring of 128 commands in RAM
   └────┴────┴────┴────┴────┴────┴────┴────┘
     ▲ TAIL (unit: "done up to here")   ▲ HEAD (CPU: "new commands up to here")

   S = "build this lit texture"     W = "draw these spans of this wall/floor (texture + depth)"
```

- The CPU fills a command (where the texture is, how the surface is oriented on screen, which spans to fill)
  and moves HEAD forward. It does not wait.
- The unit works through the commands and moves TAIL forward.
- The CPU waits only when it must: before drawing monsters (they need the depth values of the walls), before it
  reuses memory the unit may still read, and when the ring is full.

```
time ───────────────────────────────────────────────>
CPU:   [find edges][prepare S1][prepare W1][prepare S2][prepare W2] ... [wait] [monsters]
unit:                      [S1]      [W1 ......]  [S2]    [W2 .......]
```

Both work in parallel, which is why the gain is bigger than "just faster pixels".

The unit is modelled with a **timing model**: it takes as many simulated clock cycles as a simple hardware
implementation would need (1 pixel per cycle, bus bursts with setup cycles), so the simulated frame rate stays honest.
Its pixels are **bit-identical** to Quake's own C code (checked with a frame hash).

## 6. Measuring

- **`scripts/timedemo.py`** runs Quake's built-in benchmark (`timedemo demo1`) automatically and reads the result
  from the serial output. The simulated time comes from the simulator itself; because the demo's start-up also
  takes simulated time, the script runs Quake twice (once stopping when the benchmark starts) and subtracts.
- **Profiler** (patch 0001): records instructions and simulated time per function → hotspot tables.
- **Frame hash** (`--hash`): fingerprint of all frames to prove an optimisation changed nothing visible.
- **VNC tools**: screenshots and videos (`vnc-screenshot.py`, `vnc-record.py`), also used to send key presses.

## 7. One frame, start to finish

1. Quake runs game logic and finds visible walls (BSP tree, edges, spans): **CPU**.
2. For each visible surface: lighting into the surface cache, then drawing its spans: **span unit** (queued).
3. Sky: CPU. Monsters, weapons, particles: CPU, after waiting for the unit.
4. Status bar and console: CPU.
5. `QG_DrawFrame`: the **blitter** copies the frame to the screen while step 1 of the next frame starts.
6. VNC sends the framebuffer to the viewer on my PC.
