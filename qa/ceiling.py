import json, subprocess, sys, numpy as np
from scipy.signal import resample_poly
H="/home/claude/qa/host/build/RbaQaHost_artefacts/Release/RbaQaHost"
vst=sys.argv[1]; ceilname=sys.argv[2]
def run(sr, gain, mode, extra):
    out=subprocess.run([H,vst,"loud",str(sr),"stereo",str(gain),mode,"/tmp/c.f32"]+extra,capture_output=True,text=True,timeout=300).stdout
    d=json.loads([l for l in out.splitlines() if l.startswith("{")][-1])
    x=np.fromfile("/tmp/c.f32",dtype=np.float32)[int(sr*0.5):]
    tp=20*np.log10(np.max(np.abs(resample_poly(x.astype(np.float64),8,1)))+1e-12)
    sp=20*np.log10(np.max(np.abs(x))+1e-12)
    ceil=[p.split("=")[1] for p in d["params"].split("|") if p.startswith(ceilname+"=")]
    return sp,tp,ceil,d["params"]
cases=[]
for sr in (44100,48000,96000,192000):
    for g in (6,18):
        cases.append((sr,g,"default",[]))
for seed in range(1,13): cases.append((48000,18,f"random:{seed}",[]))
cases += [(48000,-6,"default",["Level Match=1","Input=0.0"]),(48000,18,"default",["Level Match=1"]),(48000,18,"default",["Phase=0"]),(48000,18,"default",["Bass Protect=1"]),(48000,18,"default",["Oversampling=0"]),(48000,18,"default",["True Peak=0"])]
for c in cases:
    sp,tp,ceil,params=run(*c)
    print(f"{c[0]} in+{c[1]}dB {c[2]} {c[3]}: ceiling {ceil} sample-peak {sp:.2f} true-peak {tp:.2f}" + ("" ) )
    if c[2].startswith("random"): print("    ", params[:400])
