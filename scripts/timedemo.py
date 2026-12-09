#!/usr/bin/env python3
"""
Benchmark Quake ("timedemo <demo>") on RISC-V VP++ and report wall-clock and simulated results.

    scripts/timedemo.py [--game shareware|full] [--demo demo1] [--xlen 32]
                        [--vp-opts "--use-dmi --use-dbbcache --use-lscache"] [--quantum NS]
                        [--json results.jsonl] [--label name] [--vnc-port 5900]

Two kinds of time:
  * wall-clock: the linux VPs use a real-time CLINT (LWRT_CLINT), so Quake's own timedemo
    result is in host wall-clock time. This is the frame rate a VNC user sees.
  * simulated: SystemC time, printed by the VP when it stops. Two runs are made:
      A) timedemo, then power-off (-qgexit)
      B) power-off as soon as the timed interval of the timedemo starts (-qgexitstart)
    simulated demo time = sim(A) - sim(B); the same for the retired instructions.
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


def run_vp(args, qargs, tag, timeout):
    """Run the VP until it powers off. Returns (log lines, wall seconds, wall time of 'Host_Init done')."""
    home = os.path.expanduser("~")
    full = os.environ.get("QUAKE_FULL", f"{home}/Games/Heroic/Quake/Id1")
    # the shareware PAK0.PAK is identical to the full version's PAK0.PAK (v1.06)
    sw_default = f"{home}/Games/Quake-Shareware/ID1"
    sw = os.environ.get("QUAKE_SHAREWARE", sw_default if os.path.exists(f"{sw_default}/PAK0.PAK") else full)
    img = f"{ROOT}/build/data/bench-{tag}.img"
    log = f"{ROOT}/build/logs/bench-{tag}.log"
    files = [f.format(sw=sw, full=full) for f in GAME_FILES[args.game]]
    subprocess.run([f"{ROOT}/scripts/mkimage.py", img, *files, f"quake.args=@{qargs}"], check=True,
                   stdout=subprocess.DEVNULL)

    opts = args.vp_opts.split()
    if args.quantum:
        opts += ["--tlm-global-quantum", str(args.quantum)]
    elf = args.elf or f"{ROOT}/build/rv{args.xlen}/quake.elf"
    cmd = [f"{ROOT}/scripts/run-vp.sh", "--xlen", args.xlen, "--mram", img, "--", elf, *opts,
           "--vnc-port", str(args.vnc_port)]

    lines = []
    t0 = time.monotonic()
    t_init = None
    with open(log, "w") as logf:
        proc = subprocess.Popen(cmd, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                text=True, errors="replace", cwd=ROOT)
        try:
            for line in proc.stdout:
                logf.write(line)
                line = line.replace("\r", "").rstrip("\n")
                lines.append(line)
                if line.startswith("Host_Init done") and t_init is None:
                    t_init = time.monotonic()
                if "TRAP" in line or "Sys_Error" in line:
                    print(line, file=sys.stderr)
                if time.monotonic() - t0 > timeout:
                    print(f"timeout, see {log}", file=sys.stderr)
                    break
        finally:
            proc.kill()
            proc.wait()
    t1 = time.monotonic()
    os.remove(img)
    return lines, t1 - t0, (t_init - t0) if t_init else None, log


def parse_core0(lines):
    """simulation time (ns) and num-instr from the register dump of core 0"""
    sim_ns = instr = None
    in_core0 = False
    for line in lines:
        if line.startswith("=[ core : 0 ]"):
            in_core0 = True
        elif line.startswith("=[ core :"):
            in_core0 = False
        if in_core0:
            m = re.match(r"simulation time: (\d+) ns", line)
            if m:
                sim_ns = int(m.group(1))
            m = re.match(r"num-instr = (\d+)", line)
            if m:
                instr = int(m.group(1))
    return sim_ns, instr


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--game", default="shareware", choices=GAME_FILES)
    ap.add_argument("--demo", default="demo1")
    ap.add_argument("--xlen", default="32")
    ap.add_argument("--vp-opts", default=DEFAULT_OPTS)
    ap.add_argument("--quantum", type=int, default=0, help="TLM global quantum in ns (0 = VP default, 10 ns)")
    ap.add_argument("--extra-args", default="", help="extra Quake command line")
    ap.add_argument("--elf", help="Quake ELF (default build/rv<xlen>/quake.elf)")
    ap.add_argument("--timeout", type=float, default=4 * 3600)
    ap.add_argument("--json", help="append the result to this JSON lines file")
    ap.add_argument("--label", default="")
    ap.add_argument("--vnc-port", type=int, default=5900)
    ap.add_argument("--hash", action="store_true",
                    help="only run A with -qgcrc (fixed 20 ms clock per frame), print the hash over all timedemo frames (renderer regression test)")
    args = ap.parse_args()

    os.makedirs(f"{ROOT}/build/data", exist_ok=True)
    os.makedirs(f"{ROOT}/build/logs", exist_ok=True)
    tag = re.sub(r"[^A-Za-z0-9_.-]", "_", args.label or f"{args.game}-{args.demo}")
    extra = args.extra_args.strip()

    if args.hash:
        lines, _, _, log = run_vp(args, f"{extra} -qgcrc -qgexit +timedemo {args.demo}".strip(), tag + "-H",
                                  args.timeout)
        for line in lines:
            if line.startswith("[qgcrc]"):
                print(line)
                return 0
        print(f"no [qgcrc] line, see {log}")
        return 1

    # A) timedemo + power-off
    linesA, wallA, initA, logA = run_vp(args, f"{extra} -qgexit +timedemo {args.demo}".strip(), tag + "-A",
                                        args.timeout)
    td = None
    for line in linesA:
        m = re.search(r"(\d+) frames\s+([\d.]+) seconds\s+([\d.]+) fps", line)
        if m:
            td = (int(m.group(1)), float(m.group(2)), float(m.group(3)))
    simA, instrA = parse_core0(linesA)
    if not td or simA is None:
        print(f"run A failed, see {logA}")
        return 1

    # B) reference: stop when the timed interval starts
    linesB, wallB, _, logB = run_vp(args, f"{extra} -qgexitstart +timedemo {args.demo}".strip(), tag + "-B",
                                    args.timeout)
    simB, instrB = parse_core0(linesB)
    if simB is None:
        print(f"run B failed, see {logB}")
        return 1

    frames, wall_s, wall_fps = td
    sim_demo_s = (simA - simB) / 1e9
    instr_demo = (instrA - instrB) if instrA and instrB else None
    out = {
        "label": args.label, "game": args.game, "demo": args.demo, "xlen": args.xlen,
        "vp_opts": args.vp_opts, "quantum_ns": args.quantum or 10, "extra_args": extra,
        "elf": os.path.relpath(args.elf, ROOT) if args.elf else f"build/rv{args.xlen}/quake.elf",
        "frames": frames,
        "wall_seconds": wall_s, "wall_fps": wall_fps,
        "sim_seconds": round(sim_demo_s, 3), "sim_fps": round(frames / sim_demo_s, 3),
        "minstr_per_frame": round(instr_demo / frames / 1e6, 3) if instr_demo else None,
        "mips_wall": round(instr_demo / wall_s / 1e6, 1) if instr_demo else None,
        "sim_mips": round(instr_demo / sim_demo_s / 1e6, 1) if instr_demo else None,
        "slowdown": round(wall_s / sim_demo_s, 2),
        "host_seconds_runA": round(wallA, 1), "host_seconds_runB": round(wallB, 1),
    }
    for k, v in out.items():
        print(f"{k:>20}: {v}")
    if args.json:
        with open(args.json, "a") as f:
            f.write(json.dumps(out) + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
