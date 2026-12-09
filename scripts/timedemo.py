#!/usr/bin/env python3
"""
Run "timedemo <demo>" of Quake on RISC-V VP++ and report simulated and wall-clock results.

    scripts/timedemo.py [--game shareware|full] [--demo demo1] [--xlen 32]
                        [--vp-opts "--use-dmi --use-dbbcache --use-lscache"] [--stats 100]
                        [--json results.json] [--label name]

Simulated time comes from the CLINT mtime (instruction timing model of the VP),
wall-clock time is measured on the host from VP start until the timedemo result.
"""
import argparse
import json
import os
import re
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEFAULT_OPTS = "--use-dmi --use-dbbcache --use-lscache"
GAME_FILES = {
    "shareware": ["id1/pak0.pak={sw}/PAK0.PAK"],
    "full": ["id1/pak0.pak={full}/PAK0.PAK", "id1/pak1.pak={full}/PAK1.PAK"],
}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--game", default="shareware", choices=GAME_FILES)
    ap.add_argument("--demo", default="demo1")
    ap.add_argument("--xlen", default="32")
    ap.add_argument("--vp-opts", default=DEFAULT_OPTS)
    ap.add_argument("--stats", type=int, default=100, help="print [qgstats] every N frames (0 = off)")
    ap.add_argument("--extra-args", default="", help="extra Quake command line")
    ap.add_argument("--timeout", type=float, default=3600)
    ap.add_argument("--json", help="append the result to this JSON lines file")
    ap.add_argument("--label", default="")
    args = ap.parse_args()

    home = os.path.expanduser("~")
    sw = os.environ.get("QUAKE_SHAREWARE", f"{home}/Games/Quake-Shareware/ID1")
    full = os.environ.get("QUAKE_FULL", f"{home}/Games/Heroic/Quake/Id1")

    os.makedirs(f"{ROOT}/build/data", exist_ok=True)
    os.makedirs(f"{ROOT}/build/logs", exist_ok=True)
    tag = re.sub(r"[^A-Za-z0-9_.-]", "_", args.label or f"{args.game}-{args.demo}")
    img = f"{ROOT}/build/data/timedemo-{tag}.img"
    log = f"{ROOT}/build/logs/timedemo-{tag}.log"

    qargs = f"{args.extra_args} -qgstats {args.stats} +timedemo {args.demo}".strip()
    files = [f.format(sw=sw, full=full) for f in GAME_FILES[args.game]]
    subprocess.run([f"{ROOT}/scripts/mkimage.py", img, *files, f"quake.args=@{qargs}"], check=True,
                   stdout=subprocess.DEVNULL)

    elf = f"{ROOT}/build/rv{args.xlen}/quake.elf"
    cmd = [f"{ROOT}/scripts/run-vp.sh", "--xlen", args.xlen, "--mram", img, "--", elf, *args.vp_opts.split()]
    print("+", " ".join(cmd), flush=True)

    result = None
    stats = []
    t_start = time.monotonic()
    t_init = None
    with open(log, "w") as logf:
        proc = subprocess.Popen(cmd, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                text=True, errors="replace", cwd=ROOT)
        try:
            for line in proc.stdout:
                logf.write(line)
                line = line.strip()
                if line.startswith("Host_Init done"):
                    t_init = time.monotonic()
                if line.startswith("[qgstats]"):
                    stats.append({k: int(v.split("/")[0]) for k, v in re.findall(r"(\w+)=([\d/]+)", line)})
                m = re.search(r"(\d+) frames ([\d.]+) seconds\s+([\d.]+) fps", line)
                if m:
                    result = (int(m.group(1)), float(m.group(2)), float(m.group(3)))
                    break
                if "TRAP" in line or "Sys_Error" in line:
                    print(line)
                if time.monotonic() - t_start > args.timeout:
                    break
        finally:
            t_end = time.monotonic()
            proc.kill()
            proc.wait()

    if not result:
        print(f"no timedemo result, see {log}")
        return 1

    frames, sim_s, sim_fps = result
    wall_total = t_end - t_start
    wall_demo = t_end - (t_init or t_start)
    minstr = sum(s.get("minstr", 0) for s in stats)
    mcycles = sum(s.get("mcycles", 0) for s in stats)
    blit_ms = sum(s.get("blit_ms", 0) for s in stats)
    sfr = sum(s.get("frames", 0) for s in stats)
    sim_ms_stats = sum(s.get("sim_ms", 0) for s in stats)

    out = {
        "label": args.label, "game": args.game, "demo": args.demo, "xlen": args.xlen, "vp_opts": args.vp_opts,
        "frames": frames, "sim_seconds": sim_s, "sim_fps": sim_fps,
        "wall_seconds_total": round(wall_total, 2), "wall_seconds_demo": round(wall_demo, 2),
        "wall_fps": round(frames / wall_demo, 3) if wall_demo > 0 else None,
    }
    if sfr:
        out.update({
            "minstr_per_frame": round(minstr / sfr, 2),
            "mcycles_per_frame": round(mcycles / sfr, 2),
            "blit_share_of_sim_time": round(blit_ms / sim_ms_stats, 3) if sim_ms_stats else None,
            "mips_wall": round(minstr / wall_demo, 1) if wall_demo > 0 else None,
        })

    for k, v in out.items():
        print(f"{k:>24}: {v}")
    if args.json:
        with open(args.json, "a") as f:
            f.write(json.dumps(out) + "\n")
    os.remove(img)
    return 0


if __name__ == "__main__":
    sys.exit(main())
