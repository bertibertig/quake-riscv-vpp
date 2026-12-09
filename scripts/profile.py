#!/usr/bin/env python3
"""
Map a VP++ region profile (env VP_PROFILE, see patches/riscv-vp-plusplus) to functions.

    scripts/profile.py build/rv32/quake.elf A.prof [--minus B.prof] [--top 30]
                       [--frames N] [--md out.md] [--json out.json]

A.prof - B.prof isolates an interval, e.g. the timed part of a timedemo (B stops where it starts,
like scripts/timedemo.py). Columns per function:
  instr    retired instructions
  core     core cycles from the ISS instruction timing model (CPI 1 + branch/mul/div penalties)
  sim      simulated time, including memory and TLM peripheral latencies
  mem      sim - core = time spent waiting for memory and bus transactions
"""
import argparse
import bisect
import json
import os
import subprocess
import sys


def load_profile(path):
    res_ps = 1
    regions = {}
    with open(path) as f:
        for line in f:
            if line.startswith("#"):
                for tok in line.split():
                    if tok.startswith("time_resolution_ps="):
                        res_ps = int(tok.split("=")[1])
                continue
            pc, n, instr, core_ps, sim = line.split()
            regions[int(pc, 16)] = [int(n), int(instr), int(core_ps), int(sim) * res_ps]
    return regions


def load_symbols(elf, cross):
    out = subprocess.run([f"{cross}nm", "-n", "-S", "--defined-only", elf], capture_output=True, text=True,
                         check=True).stdout
    syms = []
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 4 and parts[2] in "tTwW":
            syms.append((int(parts[0], 16), int(parts[1], 16), parts[3]))
        elif len(parts) == 3 and parts[1] in "tTwW":
            syms.append((int(parts[0], 16), 0, parts[2]))
    syms.sort()
    return syms


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("elf")
    ap.add_argument("profile")
    ap.add_argument("--minus", help="profile to subtract (e.g. the run that stops when the interval starts)")
    ap.add_argument("--top", type=int, default=30)
    ap.add_argument("--frames", type=int, default=0, help="frames in the interval (adds per-frame columns)")
    ap.add_argument("--cross", default=os.environ.get("CROSS", "riscv64-elf-"))
    ap.add_argument("--md", help="write a markdown table")
    ap.add_argument("--json", help="write all functions as JSON")
    args = ap.parse_args()

    regions = load_profile(args.profile)
    if args.minus:
        for pc, v in load_profile(args.minus).items():
            r = regions.setdefault(pc, [0, 0, 0, 0])
            for i in range(4):
                r[i] -= v[i]

    syms = load_symbols(args.elf, args.cross)
    starts = [s[0] for s in syms]
    funcs = {}
    for pc, (n, instr, core_ps, sim_ps) in regions.items():
        i = bisect.bisect_right(starts, pc) - 1
        name = syms[i][2] if i >= 0 and (syms[i][1] == 0 or pc < syms[i][0] + syms[i][1]) else f"?{pc:#x}"
        f = funcs.setdefault(name, [0, 0, 0, 0])
        f[0] += n
        f[1] += instr
        f[2] += core_ps
        f[3] += sim_ps

    tot = [sum(f[i] for f in funcs.values()) for i in range(4)]
    rows = sorted(funcs.items(), key=lambda kv: -kv[1][3])
    pct = lambda a, b: 100.0 * a / b if b else 0.0

    hdr = (f"{'function':<28} {'sim %':>6} {'sim ms':>10} {'instr %':>7} {'Minstr':>9} "
           f"{'core %':>6} {'mem %':>6} {'CPI':>5}")
    print(hdr)
    print("-" * len(hdr))
    md = ["| Function | sim time % | sim ms" + (" / frame" if args.frames else "") +
          " | instr % | Minstr" + (" / frame" if args.frames else "") +
          " | core cycles % | memory/bus share of its time | CPI (incl. memory) |",
          "|---|---|---|---|---|---|---|---|"]
    out_json = []
    cycle_ps = 10000  # 100 MHz
    for name, (n, instr, core_ps, sim_ps) in rows:
        out_json.append({"function": name, "samples": n, "instr": instr, "core_ps": core_ps, "sim_ps": sim_ps})
    for name, (n, instr, core_ps, sim_ps) in rows[:args.top]:
        mem_share = pct(sim_ps - core_ps, sim_ps)
        cpi = sim_ps / cycle_ps / instr if instr else 0.0
        div = args.frames or 1
        print(f"{name[:28]:<28} {pct(sim_ps, tot[3]):6.2f} {sim_ps / 1e9 / div:10.3f} {pct(instr, tot[1]):7.2f} "
              f"{instr / 1e6 / div:9.3f} {pct(core_ps, tot[2]):6.2f} {mem_share:6.1f} {cpi:5.2f}")
        md.append(f"| `{name}` | {pct(sim_ps, tot[3]):.1f} | {sim_ps / 1e9 / div:.2f} | {pct(instr, tot[1]):.1f} | "
                  f"{instr / 1e6 / div:.3f} | {pct(core_ps, tot[2]):.1f} | {mem_share:.0f} % | {cpi:.2f} |")
    print("-" * len(hdr))
    div = args.frames or 1
    print(f"{'total':<28} {100:6.2f} {tot[3] / 1e9 / div:10.3f} {100:7.2f} {tot[1] / 1e6 / div:9.3f} "
          f"{100:6.2f} {pct(tot[3] - tot[2], tot[3]):6.1f} {tot[3] / cycle_ps / tot[1] if tot[1] else 0:5.2f}")
    print(f"(sim time {tot[3] / 1e12:.3f} s, core time {tot[2] / 1e12:.3f} s, {tot[1] / 1e6:.1f} Minstr, "
          f"{sum(f[0] for f in funcs.values())} samples" + (f", {args.frames} frames, values per frame" if args.frames else "") + ")")
    md.append(f"| **total** | 100 | {tot[3] / 1e9 / div:.2f} | 100 | {tot[1] / 1e6 / div:.3f} | 100 | "
              f"{pct(tot[3] - tot[2], tot[3]):.0f} % | {tot[3] / cycle_ps / tot[1] if tot[1] else 0:.2f} |")
    if args.md:
        with open(args.md, "w") as f:
            f.write("\n".join(md) + "\n")
    if args.json:
        with open(args.json, "w") as f:
            json.dump({"total": {"instr": tot[1], "core_ps": tot[2], "sim_ps": tot[3]}, "frames": args.frames,
                       "functions": out_json}, f, indent=1)
    return 0


if __name__ == "__main__":
    sys.exit(main())
