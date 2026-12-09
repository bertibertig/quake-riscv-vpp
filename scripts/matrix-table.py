#!/usr/bin/env python3
"""Print docs/results/matrix.jsonl as a Markdown table (sorted by options and quantum)."""
import json
import sys

ORDER = ["", "--use-dmi", "--use-dmi --use-dbbcache", "--use-dmi --use-dbbcache --use-lscache"]
path = sys.argv[1] if len(sys.argv) > 1 else "docs/results/matrix.jsonl"
rows = [json.loads(line) for line in open(path) if line.strip()]
rows.sort(key=lambda d: (d["quantum_ns"] != 10, ORDER.index(d["vp_opts"]) if d["vp_opts"] in ORDER else 9,
                         d["quantum_ns"]))
print("| ISS options | quantum | wall s | **wall FPS** | MIPS (wall) | sim s | **sim FPS** | sim MIPS | Minstr/frame | slowdown |")
print("|---|---|---|---|---|---|---|---|---|---|")
for d in rows:
    q = d["quantum_ns"]
    qs = f"{q} ns" if q < 1000 else f"{q // 1000} µs" if q < 1000000 else f"{q // 1000000} ms"
    opts = d["vp_opts"].replace("--use-", "") .replace(" ", " + ") or "none"
    print(f"| {opts} | {qs} | {d['wall_seconds']} | **{d['wall_fps']}** | {d['mips_wall']} | {d['sim_seconds']} | "
          f"**{d['sim_fps']}** | {d['sim_mips']} | {d['minstr_per_frame']} | {d['slowdown']} |")
