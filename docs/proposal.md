# Project Proposal: Quake on Bare-Metal RISC-V VP++

**Course:** KV Practical Introduction to Modern System Design with C++ (2026W)
**Project:** P03 – Port a Game to Bare-Metal RISC-V VP++ (own game idea, approval requested)
**Team:** _name(s), matriculation number(s)_

## Idea

Instead of Doom or Peanut-GB, we propose to port **Quake (1996)** to run bare-metal on the
`linux*-vp` platform of RISC-V VP++, using its VNC framebuffer and keyboard/pointer devices.
Quake has a pure software renderer, so it does not need a GPU. Compared to Doom it uses a real
3D pipeline (perspective-correct texture mapping, z-buffer, surface cache with lightmaps, 3D models).
This makes the performance analysis and the discussion of acceleration more interesting.

## Basis

- **Engine:** [quakegeneric](https://github.com/erysdren/quakegeneric) (GPL-2.0). It is the
  WinQuake source with a small platform interface, similar to doomgeneric.
- **Game data:** Quake shareware `pak0.pak` (freely distributable) and/or LibreQuake (free assets).
- **Target:** `linux32-sc-vp` (RV32IMAFDC). quakegeneric is currently 32-bit only. RV64 is a stretch goal.

## Work packages

1. **Bring-up:** bare-metal BSP (startup code, linker script, trap handler, newlib syscalls, UART).
2. **Platform layer:** RGB565 framebuffer output (palette conversion and scaling), keyboard/pointer
   input, CLINT-based timing, and game data served from the memory-mapped MRAM image.
3. **Playable demo:** Quake running interactively via VNC.
4. **Measurement:** automated `timedemo` runs. We compare the simulation options of RISC-V VP++
   (DMI, DBBCache, LSCache, TLM quantum). We report both simulated FPS and wall-clock FPS.
5. **Analysis:** where execution time is spent (rasteriser spans, surface cache, model drawing,
   framebuffer transfer over TLM), and how it could be accelerated with ISA extensions, RVV or
   SystemC/TLM accelerators.
6. **Optional:** implement one acceleration (e.g. an RVV-based or TLM-based blitter or span rasteriser)
   and measure the speed-up.

## Deliverables

- Git repository with BSP, platform layer, scripts and documentation
- Measurement results and analysis
- Live demonstration (Quake via VNC on RISC-V VP++)

## Use of AI tools

We use Claude Code (Anthropic) as a coding assistant. All AI-assisted work is logged
(tool, purpose, what was changed) in the repository. We review, understand and can explain
every part of the solution.

## Risks and fallback

The main risk is simulation speed for interactive play. As a fallback, we would demonstrate
deterministic `timedemo` playback at a reduced resolution, which still allows the full
measurement and analysis part. If the Quake engine port fails, we fall back to
Doom (doomgeneric), which is listed as a standard option.
