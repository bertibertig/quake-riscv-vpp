# Findings about RISC-V VP++ (linux VPs)

Observations made while benchmarking Quake on `linux32-sc-vp` (VP++ commit `89f0c8e2`).
They matter for anyone who measures time on these platforms.

## 1. `mtime` / `time` is host wall-clock time on the linux VPs

`vp/src/platform/linux/linux_main.cpp` instantiates `LWRT_CLINT` ("lightweight real-time CLINT",
`vp/src/core/common/lwrt_clint.h`) instead of the simulation-time `CLINT` (`clint.h`):

```cpp
LWRT_CLINT<NUM_CORES> clint("CLINT");
```

`LWRT_CLINT::get_time()` returns microseconds of `std::chrono::high_resolution_clock` since the
start of the simulation. Both the memory-mapped `mtime` register and the `time`/`timeh` CSRs
(`update_and_get_mtime()`) therefore return **host wall-clock time**, not SystemC time.

This is a sensible choice for interactive Linux guests (timers, input and screen updates run at
human speed). But it means:

- a guest that measures its own performance with `mtime`/`rdtime` measures **wall-clock** performance
  of the simulation, not the performance of the modelled 100 MHz system;
- Quake's `timedemo` result on these VPs is a wall-clock frame rate (what a VNC user sees);
- the simulated (SystemC) time is only visible from outside, e.g. in the register dump the VP prints
  at the end (`simulation time: ... ns`).

Our benchmark (`scripts/timedemo.py`) therefore uses two runs and the final SystemC time
to get the simulated frame rate (see [milestones.md](milestones.md), M6).

## 2. Unit mismatch in `LWRT_CLINT::pre_read_mtime` (probable bug)

```cpp
bool pre_read_mtime(RegisterRange::ReadInfo t) {
    uint64_t now = get_time() + t.delay.value();   // get_time(): us, t.delay.value(): ps
    mtime.write(now);
    return true;
}
```

`get_time()` is in microseconds, but `sc_time::value()` is in units of the SystemC time
resolution (picoseconds by default). The ISS-local delay is thus added about 10⁶ times too large:
a local delay of 40 ns adds 40,000 µs (40 ms) to the value read over the bus.

The simulation-time `CLINT` does the conversion correctly:
`(sc_core::sc_time_stamp() + t.delay).value() / scaler`.

**Effect observed:** reading `mtime` over the bus gives values that jump forward and then
(when the local delay is smaller) backward. With larger TLM quanta the differences between
consecutive reads became negative (wrap-around to ~1.8·10¹⁹). The `time` CSR path
(`update_and_get_mtime()`) is not affected, because it neither adds the delay nor goes backward.

**Workaround in this project:** `bsp/bsp.h` reads the time with `rdtime`/`rdtimeh`.

**Possible fix:** `get_time() + t.delay.value() / scaler` (with `scaler` = ps per µs), or no
delay at all, since a wall-clock register has no meaningful relation to the ISS-local simulation time.

## 3. Default TLM global quantum of 10 ns

`platform/common/options.h`: `unsigned int tlm_global_quantum = 10;` — one clock cycle at 100 MHz.
For a single-core bare-metal workload without interrupts, a larger quantum changes the wall-clock
speed dramatically (see M6). The default is a safe choice for accuracy, but should be part of
any performance comparison.

## 4. Instruction timing model and the load/store cache

Unless a property tree says otherwise, the ISS uses the *legacy* instruction timing model
(`core/rv32/iss_ctemplate.cpp`, `use_legacy_instr_clock_cycle_model` defaults to 1):

| Instructions | cycles |
|---|---|
| integer loads/stores (`LB`…`LW`, `SB`…`SW`) | 4 |
| `MUL*`, `DIV*`, `REM*`, `CLMUL*` | 8 |
| everything else, **including FP loads/stores, AMOs and all vector instructions** | 1 |

On top of that, a memory access through DMI adds `dmi_access_delay` (4 cycles, `core/common/mem.h`),
but only on the DMI path of the memory interface. With `--use-lscache` most accesses are served by the
load/store cache from a host pointer and this delay is **not** added. This is why the simulated frame
rate with `--use-lscache` is 1.6× higher than without (M6): the option changes the timing model,
not only the simulation speed.

Consequences for measurements on these VPs:

- the simulated CPI (≈ 2 for Quake) comes almost entirely from the 4-cycle integer loads/stores;
- a TLM device without DMI and without an annotated delay (e.g. the VNC framebuffer) is as fast as RAM;
- vector or FP memory operations cost 1 cycle, so RVV code would look unrealistically fast unless a
  property tree with a calibrated model is used (e.g. `VLE32_V_instr_clock_cycles`).

The region profiler (M7) shows this directly: the memory/bus share of the simulated time is 0.2 %.
