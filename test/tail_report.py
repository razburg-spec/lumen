#!/usr/bin/env python3
"""Tail smoothness and stereo report for the IRs written by `RenderTest irs`, run from the folder holding them.

  dense ms  time until the echo density (Abel and Huang) of each channel stays above 0.9: how soon
            separate echoes merge into a smooth wash (mean of left and right).
  grain     how much the 1-6 kHz tail flickers (std of 3 ms loudness in dB around its decay trend, from
            0.1 s over its first 40 dB of decay), relative to a random-phase copy of the same tail with
            identical spectrum and decay. 1.0 = as smooth as noise can be; higher sounds grainy.
  ring      tallest spectral peak above its local median in the tail, dB: metallic modes.
  corr      L/R correlation of the tail (0 = fully wide, 1 = mono).
  corrLo    the same below 500 Hz (low-frequency width).
"""
import sys
import numpy as np
from scipy import signal
from scipy.io import wavfile

MODES = ["Hall", "Plate", "Room", "Chamber", "Bloom", "Cloud"]
ERAS = ["60s", "70s", "80s", "90s", "Now"]

def density(x, fs, win=0.02):
    n = int(win * fs); w = np.hanning(n); w /= w.sum(); out = []
    for i in range(0, len(x) - n, n // 4):
        s = x[i:i + n]; sd = np.sqrt(np.sum(w * s * s))
        out.append(np.sum(w * (np.abs(s) > sd)) / 0.3173 if sd > 0 else 0)
    return np.array(out), n / 4 / fs

def dense_ms(x, fs):
    d, hop = density(x, fs)
    ok = d > 0.9
    for i in range(len(ok)):
        if ok[i:i + 8].all(): return i * hop * 1000
    return -1

def grain(x, fs, a=0.1, b=1.5, span_db=40):
    y = signal.sosfilt(signal.butter(4, [1000, 6000], "bandpass", fs=fs, output="sos"), x)[int(a * fs):int(b * fs)]
    n = int(0.003 * fs); m = len(y) // n
    e = 10 * np.log10(np.mean(y[:m * n].reshape(m, n) ** 2, axis=1) + 1e-30)
    # Only the part of the tail within span_db of its start (smoothed), so the noise floor never counts.
    sm = np.convolve(e, np.ones(15) / 15, "same")
    stop = np.argmax(sm < sm[:15].max() - span_db) or m
    e = e[:max(stop, 40)]; t = np.arange(len(e))
    return np.std(e - np.polyval(np.polyfit(t, e, 2), t))

def surrogate(x, fs):
    """Same spectrum and decay as x, but with random phases: an ideally smooth tail to compare against."""
    f, t, Z = signal.stft(x, fs, nperseg=1024)
    ph = np.exp(2j * np.pi * np.random.default_rng(1).random(Z.shape))
    return signal.istft(np.abs(Z) * ph, fs, nperseg=1024)[1][:len(x)]

def ring(x, fs, a=0.25, L=1.2):
    seg = x[int(a * fs):int((a + L) * fs)]
    f, p = signal.welch(seg, fs, nperseg=8192, noverlap=6144)
    k = (f > 150) & (f < 6000)
    db = 10 * np.log10(p[k] + 1e-30)
    return (db - signal.medfilt(db, 101)).max()

def corr(x, fs, a=0.1, b=1.2, lo=None):
    s = x[int(a * fs):int(b * fs)]
    if lo: s = signal.sosfilt(signal.butter(4, lo, "lowpass", fs=fs, output="sos"), s, axis=0)
    return np.corrcoef(s[:, 0], s[:, 1])[0, 1]

def report(prefix="ir"):
    rows = {}
    print(f"{'':14}{'dense ms':>9}{'grain':>7}{'ring':>6}{'corr':>6}{'corrLo':>7}")
    for m, mn in enumerate(MODES):
        for e, en in enumerate(ERAS):
            fs, x = wavfile.read(f"{prefix}_m{m}_e{e}.wav"); x = x.astype(np.float64)
            mono = x.mean(axis=1)
            r = (0.5 * (dense_ms(x[:, 0], fs) + dense_ms(x[:, 1], fs)), grain(mono, fs) / grain(surrogate(mono, fs), fs), ring(mono, fs), corr(x, fs), corr(x, fs, lo=500))
            rows[(m, e)] = r
            print(f"{mn + ' ' + en:14}{r[0]:9.0f}{r[1]:7.2f}{r[2]:6.1f}{r[3]:6.2f}{r[4]:7.2f}")
    a = np.array(list(rows.values()))
    print(f"{'mean':14}{a[:,0].mean():9.0f}{a[:,1].mean():7.2f}{a[:,2].mean():6.1f}{a[:,3].mean():6.2f}{a[:,4].mean():7.2f}")
    return rows

if __name__ == "__main__":
    report(sys.argv[1] if len(sys.argv) > 1 else "ir")
