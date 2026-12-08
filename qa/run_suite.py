#!/usr/bin/env python3
"""Runs the RBA QA host over one plugin and writes JSON lines. Usage: run_suite.py <tag> <vst3> <outfile>"""
import json, subprocess, sys, itertools
from concurrent.futures import ThreadPoolExecutor

HOST = "/home/claude/qa/host/build/RbaQaHost_artefacts/Release/RbaQaHost"
tag, vst3, outfile = sys.argv[1:4]
RATES = [44100, 48000, 88200, 96000, 176400, 192000]

def run(args, timeout=300):
    try:
        p = subprocess.run([HOST, vst3] + [str(a) for a in args], capture_output=True, text=True, timeout=timeout)
        lines = [l for l in p.stdout.splitlines() if l.startswith("{")]
        if p.returncode != 0 or not lines:
            return {"args": args, "crash": p.returncode, "stderr": p.stderr[-400:]}
        d = json.loads(lines[-1]); d["args"] = args; return d
    except subprocess.TimeoutExpired:
        return {"args": args, "timeout": True}
    except Exception as e:
        return {"args": args, "error": str(e)}

info = run(["info"])
layouts = [l for l in info.get("layouts", "stereo").split(",") if l]
imm = [l for l in layouts if l not in ("mono", "stereo")]
jobs = []
main_layouts = [l for l in ("mono", "stereo") if l in layouts] + (["7.1.4"] if "7.1.4" in imm else imm[-1:])
for sr, lay, blk in itertools.product(RATES, main_layouts, [1, 7, 64, 511, 4096, "var"]):
    for mode in ("default", "random:1"):
        secs = 0.25 if blk in (1, 7) else 0.5
        jobs.append(["render", sr, lay, blk, mode, 0, secs])
for seed in range(2, 9):
    jobs.append(["render", 48000, "stereo", "var", f"random:{seed}", 0, 1.0])
    jobs.append(["render", 192000, "stereo", "var", f"random:{seed}", 0, 0.5])
for kind, mode in itertools.product(("nan", "inf"), ("default", "random:3", "random:6")):
    jobs.append(["nan", 48000, "stereo", kind, mode])
for sr in (44100, 48000, 96000, 192000):
    jobs.append(["latency", sr, "stereo"])
for b in ("default", "random:11", "random:12"): jobs.append(["clicks", 48000, "stereo", b])
for mode in ("default", "random:4", "random:7"):
    jobs.append(["denormal", 48000, "stereo", mode])
for sr, blk in ((48000, 128), (96000, 128), (192000, 64)):
    for mode in ("default", "random:5", "max"):
        jobs.append(["cpu", sr, "stereo", blk, mode])
for lay in imm:
    jobs.append(["cpu", 48000, lay, 128, "default"]); jobs.append(["cpu", 48000, lay, 128, "max"])
    jobs.append(["latency", 48000, lay])
jobs.append(["state", 48000, "stereo"])

with ThreadPoolExecutor(max_workers=int(sys.argv[4]) if len(sys.argv) > 4 else 3) as ex:
    results = list(ex.map(lambda j: run(j, 900 if j[0] in ("clicks",) else 300), jobs))
with open(outfile, "w") as f:
    f.write(json.dumps({"tag": tag, "info": info}) + "\n")
    for r in results:
        f.write(json.dumps(r) + "\n")
print(tag, "done", len(results))
