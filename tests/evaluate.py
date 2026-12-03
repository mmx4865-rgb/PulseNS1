"""Compare PulseNS1 with plain RNNoise on a scene from make_scene.py.

    python3 tests/evaluate.py <path/to/vk_offline> <scene_dir> [extra vk_offline args...]

Prints latency and per-event level change (output vs. input, dB, after
aligning each mode by its measured latency).
"""
import json, os, subprocess, sys
import numpy as np
import soundfile as sf

tool, sd = sys.argv[1], sys.argv[2]
extra = sys.argv[3:]
FS = 48000

MODES = {
    "PulseNS1 0ms": ["--mode", "pulsens1"] + extra,
    "PulseNS1 5ms": ["--mode", "pulsens1", "--low-latency"] + extra,
    "RNNoise": ["--mode", "rnnoise"],
    "RNNoise+VAD60": ["--mode", "rnnoise-vad", "--vad-thr", "0.6", "--grace", "200"],
}


def run(inp, out, args):
    r = subprocess.run([tool] + args + [inp, out], capture_output=True, text=True)
    if r.returncode:
        sys.exit(r.stderr)
    return r.stderr.strip()


def latency(x, y, maxlag=4800):
    best, lag = -1, 0
    for L in range(0, maxlag):
        c = np.dot(x[: len(x) - L], y[L:]) / (np.linalg.norm(x[: len(x) - L]) * np.linalg.norm(y[L:]) + 1e-12)
        if c > best:
            best, lag = c, L
    return lag, best


def edb(x):
    return 10 * np.log10(np.sum(x.astype(np.float64) ** 2) + 1e-20)


events = json.load(open(os.path.join(sd, "events.json")))
scene, _ = sf.read(os.path.join(sd, "scene.wav"))
lat_in, _ = sf.read(os.path.join(sd, "latency.wav"))

rows = {}
for name, args in MODES.items():
    o = os.path.join(sd, "out_" + name.replace(" ", "_").replace("+", "_") + ".wav")
    info = run(os.path.join(sd, "scene.wav"), o, args)
    lo = o.replace(".wav", "_lat.wav")
    run(os.path.join(sd, "latency.wav"), lo, args)
    yl, _ = sf.read(lo)
    seg = slice(FS, FS * 5)
    # coarse search on the speech part
    lag, corr = latency(lat_in[seg][::1], yl[seg][::1], maxlag=2400)
    y, _ = sf.read(o)
    y = np.concatenate([y[lag:], np.zeros(lag)])  # align
    res = {"latency_ms": lag * 1000 / FS, "corr": corr, "speed": info.split("(")[-1].split(")")[0] if "(" in info else ""}
    groups = {}
    for e in events:
        a, b = int(e["start"] * FS), int(e["end"] * FS)
        if e["kind"].startswith("click"):
            b = a + int(0.036 * FS)  # click + short tail
        d = edb(y[a:b]) - edb(scene[a:b])
        groups.setdefault(e["kind"], []).append(d)
    for k, v in groups.items():
        res[k] = float(np.mean(v))
    # breath relative to speech at the output
    sp = [e for e in events if e["kind"] == "speech"]
    br = [e for e in events if e["kind"] == "breath_loud"]
    def lvl(sig, evs):
        return 10 * np.log10(np.mean(np.concatenate([sig[int(e["start"] * FS): int(e["end"] * FS)] for e in evs]) ** 2) + 1e-20)
    res["breath_vs_speech_in"] = lvl(scene, br) - lvl(scene, sp)
    res["breath_vs_speech_out"] = lvl(y, br) - lvl(y, sp)
    rows[name] = res

keys = ["latency_ms", "noise_only", "speech", "shout", "scream", "high_note", "clap", "click", "click_far", "click_under_speech",
        "breath_soft", "breath_medium", "breath_loud", "breath_vs_speech_in", "breath_vs_speech_out", "speed"]
labels = {
    "latency_ms": "latency (ms)", "noise_only": "noise-only section (dB)", "speech": "normal speech (dB)",
    "shout": "shout (dB)", "scream": "scream, clipped (dB)", "high_note": "sung high note (dB)", "clap": "clap (dB)", "click": "keyboard click (dB)",
    "click_under_speech": "click under speech (dB)", "breath_soft": "very soft breath (dB)",
    "click_far": "far/quiet click (dB)", "breath_medium": "normal breath (dB)",
    "breath_loud": "loud breath (dB)", "breath_vs_speech_in": "loud breath vs speech, input (dB)",
    "breath_vs_speech_out": "loud breath vs speech, output (dB)", "speed": "speed",
}
w = 36
print("".ljust(w) + "".join(n.rjust(15) for n in rows))
for k in keys:
    line = labels[k].ljust(w)
    for n, r in rows.items():
        v = r.get(k, "")
        line += (f"{v:15.1f}" if isinstance(v, float) else str(v).rjust(15))
    print(line)
