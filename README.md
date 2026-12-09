# Quake on Bare-Metal RISC-V VP++

Port of Quake 1 ([quakegeneric](https://github.com/erysdren/quakegeneric), WinQuake software renderer)
to run bare-metal on the `linux*-vp` platforms of [RISC-V VP++](https://github.com/ics-jku/riscv-vp-plusplus),
using the VNC framebuffer and input devices.

Course project P03 of *KV Practical Introduction to Modern System Design with C++* (JKU, 2026W).
See [plan.md](plan.md) for the project plan and [docs/proposal.md](docs/proposal.md) for the proposal.

## Status

Phase 1 done: bare-metal bring-up (UART, framebuffer, input) works on `linux32-sc-vp`.
Quake does not run yet. Progress and screenshots: [docs/milestones.md](docs/milestones.md).

## Requirements

- Host build tools for RISC-V VP++: `cmake`, `boost` (iostreams, program_options, log), `libvncserver`,
  `nlohmann-json`, `qt5-base` (see the VP++ README)
- Bare-metal RISC-V GCC with newlib, with multilib support for `rv32imafdc/ilp32d` (and `rv64imafdc/lp64d`), either
  - Arch Linux: `riscv64-elf-gcc riscv64-elf-newlib`, or
  - the course toolchain `riscv-gnu-toolchain-multi-2026.08.07` (`source /opt/riscv-gnu-toolchain-multi-2026.08.07/env.sh`)
- A VNC viewer (e.g. TigerVNC `vncviewer`, `gvncviewer`, Remmina)

## Quick start

```bash
git clone --recursive <this repo>
make vp            # build RISC-V VP++ (takes a while)
make hello         # build the bare-metal test program (RV32)
make run-hello     # run it; then connect: vncviewer localhost:5900
```

Exit the VP with `Ctrl-a` followed by `Ctrl-x`.

## Layout

| Path | Content |
|---|---|
| `bsp/` | bare-metal board support: startup code, linker script, drivers, newlib syscalls |
| `apps/hello/` | Phase 1 test program (UART, framebuffer test pattern, input echo) |
| `scripts/` | build/run helpers |
| `third_party/` | submodules: RISC-V VP++, quakegeneric |
| `docs/` | proposal, AI usage log, results |

## License

Own code: GPL-2.0-or-later (to match the Quake source). Third-party code keeps its own license
(RISC-V VP++: MIT, quakegeneric/Quake: GPL-2.0).
