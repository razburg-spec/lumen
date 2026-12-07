#!/usr/bin/env python3
import json, sys, glob, os

def analyze(path):
    lines = [json.loads(l) for l in open(path)]
    head, rs = lines[0], lines[1:]
    tag = head["tag"]; info = head["info"]
    out = [f"## {tag}  ({info.get('name')}, {info.get('params')} params, layouts {info.get('layouts')}, latency@48k {info.get('latency')}, tail {info.get('tail')}s)"]
    crashes = [r for r in rs if "crash" in r or "timeout" in r or "error" in r]
    for r in crashes:
        out.append(f"  CRASH/TIMEOUT {r.get('crash', r.get('timeout', r.get('error')))} args={r['args'][:6]} {r.get('stderr','')[-120:]!r}")
    for r in rs:
        t = r.get("test")
        if t == "render":
            bad = []
            if r["nonFinite"]: bad.append(f"NaN/Inf x{r['nonFinite']} from sample {r['firstNonFinite']}")
            if r["peakDb"] > 12: bad.append(f"peak {r['peakDb']} dBFS")
            if r["subnormal"]: bad.append(f"subnormal out x{r['subnormal']}")
            if r["rtFactor"] > 0.5: bad.append(f"slow rt={r['rtFactor']}")
            if bad: out.append(f"  RENDER {r['args'][1:6]}: " + "; ".join(bad))
        elif t == "nan":
            if r["badInLastSecond"] or r["lastSecondPeakDb"] < -100:
                out.append(f"  NAN-RECOVERY {r['kind']} {r['mode']}: bad samples in last second={r['badInLastSecond']}, last-second peak {r['lastSecondPeakDb']} dB (total nonfinite {r['nonFinite']})")
        elif t == "latency":
            s = f"  LATENCY {r['sr']} {r['layout']}: reported {r['reported']} measured {r['measured']} (corr {r['corr']}), null vs delayed input {r['nullVsDelayedInputDb']} dB; bypass measured {r['bypassMeasured']} (corr {r['bypassCorr']}) bypass-null {r['bypassNullDb']} dB"
            flag = (r['corr'] > 0.5 and abs(r['measured'] - r['reported']) > 1) or (r['bypassCorr'] > 0.5 and abs(r['bypassMeasured'] - r['reported']) > 1)
            out.append(("  !!" if flag else "  ok") + s[1:])
        elif t == "clicks":
            hits = [x for x in r["results"] if x["clickDb"] > 12]
            hits.sort(key=lambda x: -x["clickDb"])
            for x in hits:
                kind = "switch" if 0 < x["steps"] < 20 else "continuous"
                out.append(f"  CLICK {x['param']!r} ({kind}, steps {x['steps']}): +{x['clickDb']} dB transient vs steady state")
        elif t == "denormal":
            flag = r["subnormalOut"] > 0 or r["lateSilenceRtPerSec"] > 3 * max(r["signalRt"], 1e-4)
            out.append(("  !!" if flag else "  ok") + f" DENORMAL {r['mode']}: signal rt {r['signalRt']}, silence rt/s {r['silenceRtPerSec']}, late {r['lateSilenceRtPerSec']}, subnormal out {r['subnormalOut']}, late peak {r['lateSilencePeakDb']} dB")
        elif t == "cpu":
            if "skip" in r: continue
            out.append(f"  CPU {r['sr']}/{r['block']} {r['layout']} {r['mode']}: {r['cpuPercentOfRealtime']}% of one core")
        elif t == "state":
            out.append(("  !!" if r["mismatches"] else "  ok") + f" STATE round-trip mismatches {r['mismatches']} {r['which'][:300]}")
    return "\n".join(out)

for p in sorted(sys.argv[1:]):
    print(analyze(p)); print()
