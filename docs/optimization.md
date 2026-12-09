# How the Quake port was made 3× faster

This is the plain-language version of the optimisation work, written for the presentation.
Measurement details, raw data and profiles are in [milestones.md](milestones.md) (M5–M9).

**Result in one line:** `timedemo demo1` at 320×240 went from **10.1 to 30.6 frames per second** on the simulated
100 MHz RISC-V system (3.0×), and from **31.6 to 98.6 frames per second** as seen in the VNC window (3.1×).
Higher resolutions are now usable: 640×480 runs at 48 FPS in the VNC window.

## 1. Two kinds of "fast"

A virtual prototype is a program that pretends to be a computer. So there are two different speeds:

| | What it means | Who cares |
|---|---|---|
| **Simulated FPS** | How fast Quake would run on the modelled hardware: a 100 MHz RISC-V core. Counted in simulated clock cycles. | The hardware designer: "is this chip fast enough?" |
| **Wall-clock FPS** | How fast the picture moves in the VNC window on my PC. Depends on how fast the simulator itself runs. | The player in front of the VNC window |

Think of a flight simulator: *simulated speed* is how fast the virtual plane flies, *wall-clock speed* is how
smoothly the simulator runs on your PC. Some changes help one, some the other, the best ones help both.

Goal of this phase: **at least 30 simulated FPS** at Quake's normal resolution, and higher resolutions that are playable.

## 2. First find out where the time goes

Guessing is not optimising. I added a small **profiler** to the simulator (a patch to the instruction-set
simulator): it records exactly how many instructions and clock cycles every function of Quake uses.
It measures exactly instead of sampling, so it doesn't miss anything and doesn't change the result.

Where one frame (99 ms) went at the start:

```
drawing textured pixels (spans)    ███████████████▊               31 %
building lit textures (surfaces)   ████████▊                      18 %
copying the picture to the screen  ████████▏                      16 %
finding visible edges              ██████▉                        14 %
monsters and weapons (models)      █████▌                         11 %
slow math library                  ███▏                            6 %
everything else (game logic, ...)  █▊                              4 %
```

So: drawing pixels is the main job, and almost half the time goes into just two small loops.

## 3. The steps

### Step 1: Use the floating-point unit for math (+6 %)

The RISC-V core has a hardware unit for double-precision math, but the C library from the Linux toolchain
was built without it, so `floor`, `ceil`, `sqrt`, `sin`, `cos` ran in software, one bit at a time.
I wrote replacements that use the hardware instructions, and a test that compares 100,041 values bit by bit
with the library: **0 differences**.

*Like using a calculator instead of doing long division on paper.*

### Step 2: A "blitter" copies the picture to the screen (+16 %)

Quake draws into an 8-bit picture (256 colours). The screen wants 16-bit colours and a 2× larger picture.
The CPU did this conversion pixel by pixel: 153,600 memory writes per frame.
I built a small **DMA device in SystemC/TLM** (a hardware block next to the CPU) that does the conversion
by itself, line by line, with a realistic bus timing model. The CPU only says "go".

Later improvements:
- **Double buffering:** Quake now draws the next frame into a second buffer while the blitter is still copying
  the last one, so the CPU never waits for it.
- **A bug that cost 20 % wall-clock time:** the device reported every bus transfer as an error (the memory model
  never says "OK", the CPU model sets "OK" itself beforehand). The picture was correct, but the simulator
  printed 2.8 million warnings per benchmark. Found with a profiler on the host PC.

*Like a printer with its own memory: you send the page and continue working.*

### Step 3: Better compiler settings (+10 %)

- `-O3` instead of `-O2`: the compiler works harder (unrolls loops, inlines more).
- The **Zba/Zbb/Zbs** bit-manipulation extensions of RISC-V, which the simulator supports:
  e.g. `sh2add` computes `a + b*4` (an array address) in one instruction instead of two.

### Step 4: Rewrite the two hottest loops (+12 %)

Same result, fewer instructions:

1. **The compiler had to reload values for every pixel.** In C, writing a byte through a `char` pointer may
   change *any* variable, so after each pixel the compiler re-read globals like the texture width from memory.
   Copying them into local variables first removed those loads.
2. **No multiplication per pixel.** The texel address was `(s>>16) + (t>>16)*width`, so one multiplication per pixel
   (8 cycles in this model). Now the address is updated by adding a step and the carry bits of the fractions,
   which is the trick Quake's original x86 assembly used.
3. **Four pixels at a time.** Lighting a texture now reads 4 texels with one 32-bit load and writes 4 lit pixels
   with one 32-bit store, instead of one byte at a time.

The pixel loop went from about 27 to about 19 cycles per pixel.

### Step 5: A texture-mapping unit, a small "GPU" (+56 %)

The biggest step. Even the best loop still needs ~19 cycles per pixel on a simple CPU. So I built a second
SystemC/TLM device, the **span unit**, that does the pixel work in hardware:

- For every visible surface the CPU writes a small **command** (32 words: where the texture is, how it is
  oriented, which screen lines to fill) into a **ring buffer in RAM** and moves on.
- The unit reads the commands in order and draws the textured pixels and their depth values (z-buffer)
  itself, at about 1 pixel per clock, with a timing model for its bus accesses.
- The CPU and the unit **work at the same time**: while the unit draws surface 1, the CPU already prepares
  surface 2. The CPU only waits when it really needs the result (before drawing monsters, which need the
  depth values, or before it reuses memory the unit may still read).

*Like a kitchen with a second cook: the head cook prepares the next plate while the second one finishes the last.*

Then the unit got more jobs:
- **Building lit textures** (the surface cache, 18 % at the start). Because the commands are processed in order,
  a texture is always finished before pixels that use it are drawn, so no extra waiting is needed (+25 %).
- **Water, slime and lava** (wavy "turbulent" textures).

**Bit-exact:** the unit computes exactly the same pixels as the original C code. One detail mattered here:
the RISC-V compiler fuses `a*b + c` into one instruction with a single rounding step, while the C++ code on
the PC rounds twice. Turning this fusion off (`-ffp-contract=off`) for the engine makes both identical.

### Step 6: Higher resolutions

The resolution was fixed at 320×240 when compiling. Now it is a start option (`-qgres 640x480`), the
picture buffers are allocated at start-up, and the screen output picks 2× or 1× scaling. 400×240 fills the
whole 800×480 VNC screen (widescreen) at the same speed as 320×240.
(This also fixed a hidden buffer overflow in the underwater effect at heights above 200 lines.)

## 4. Results

`timedemo demo1`, shareware, measured one after the other on a 16-core Ryzen PC ([raw data](results/m9-phase8.jsonl)):

| Step | simulated FPS | wall-clock FPS | instructions per frame |
|---|---|---|---|
| Start (CPU only, M8 baseline) | 10.1 | 31.6 | 4.88 M |
| + math, blitter (M8, bug fixed) | 12.7 | 57.3 | 3.93 M |
| + `-O3`, Zba/Zbb/Zbs | 14.0 | 61.0 | 3.40 M |
| + rewritten inner loops | 15.7 | 60.5 | 3.67 M ¹ |
| + span unit (pixels, water) | 24.4 | 84.5 | 2.03 M |
| **+ surface building on the unit** | **30.6** | **98.6** | **1.49 M** |

¹ more but cheaper instructions: the loops no longer use the 8-cycle multiplication.

```
simulated FPS at 320x240
start        ██████████                                10.1
M8           ████████████▋                             12.7
compiler     ██████████████                            14.0
loops        ███████████████▋                          15.7
span unit    ████████████████████████▍                 24.4
+ surfaces   ██████████████████████████████▌           30.6   <- goal: 30
```

Resolutions (all accelerations vs. the CPU-only renderer):

| Resolution | CPU only: sim / wall FPS | with span unit: sim / wall FPS |
|---|---|---|
| 320×240 (2× scaled) | 15.7 / 60.5 | **30.6 / 98.6** |
| 400×240 (2×, full screen) | 14.2 / 55.3 | **30.0 / 95.7** |
| 640×480 | 5.4 / 21.3 | **14.1 / 47.8** |
| 800×480 (full screen) | 4.7 / 19.8 | **14.0 / 45.0** |

Videos for the presentation: [CPU vs. span unit side by side](videos/m9-cpu-vs-spanunit-timedemo.webm),
[400×240 full screen](videos/m9-showcase-400x240-fullscreen.webm), [640×480](videos/m9-showcase-640x480.webm).

## 5. How I know nothing broke

- A **frame fingerprint** (`scripts/timedemo.py --hash`): a hash over all 943 frames of the demo. To make it
  repeatable, the game clock runs in fixed 20 ms steps during the test. Original engine, optimised loops,
  span unit and surface building all give the **same hash** (also at 640×480).
- The math replacements have their own bit-by-bit test (`make run-mathtest`).
- Screenshots at every resolution, and the playtest checklist ([playtest.md](playtest.md)).

## 6. What did *not* help (also a result)

| Tried | Effect | Why |
|---|---|---|
| larger simulation time slice (TLM quantum 1 ms instead of 0.1 ms) | none | the simulator rarely synchronises anyway at 0.1 ms |
| compiling the simulator for my CPU (`-march=native`) | none (±1 %) | the instruction interpreter is limited by jumps, not math |
| profile-guided optimisation of the simulator (PGO) | none | same reason |
| unrolling loops (`-funroll-loops`) | none | `-O3` already does enough |

## 7. What is left

At 30 FPS one frame takes 33 ms. The remaining big blocks run on the CPU:
- monsters and weapons (alias models): ~10 ms, could get their own command in the span unit,
- finding visible edges and sorting them into spans: ~13 ms, harder to move to hardware,
- waiting for the span unit at the end of the world drawing: ~2 ms.

Note on the timing model: the simulator charges 4 cycles for every integer load/store and 8 for a
multiplication, without caches ([vp-findings.md](vp-findings.md) §4). The accelerators are modelled with
conservative bus timings (no overlap of their pipeline stages), so their gains are not over-estimated.
