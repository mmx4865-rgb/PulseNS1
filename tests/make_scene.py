"""Build a synthetic test scene with known event positions.

    python3 tests/make_scene.py <speech.parquet|speech_dir_of_wavs> <outdir>

Writes (48 kHz, mono, float):
    scene.wav      everything mixed
    impulse.wav    noise + a few clicks of a single sample, for latency checks
    events.json    list of {kind, start, end} in seconds
The speech source can be the LibriSpeech dummy parquet (hf-internal-testing)
or a folder of WAV files with real speech.
"""
import io, json, os, sys
import numpy as np
import soundfile as sf
from scipy import signal

FS = 48000
rng = np.random.default_rng(1)


def load_speech(src):
    clips = []
    if src.endswith(".parquet"):
        import pyarrow.parquet as pq
        t = pq.read_table(src)
        for a in t.column("audio").to_pylist():
            d, sr = sf.read(io.BytesIO(a["bytes"]))
            if 2.5 < len(d) / sr < 6.0:   # short utterances keep the scene compact
                clips.append((d, sr))
            if len(clips) >= 8:
                break
    else:
        for f in sorted(os.listdir(src)):
            if f.lower().endswith(".wav"):
                d, sr = sf.read(os.path.join(src, f))
                clips.append((d if d.ndim == 1 else d.mean(1), sr))
    out = []
    for d, sr in clips:
        y = signal.resample_poly(d, FS, sr) if sr != FS else d
        y = y / (np.sqrt(np.mean(y ** 2)) + 1e-9)  # unit RMS
        out.append(y.astype(np.float64))
    return out


def db(x):
    return 10 ** (x / 20)


def fan_noise(n):
    w = rng.standard_normal(n)
    b, a = signal.butter(2, [150, 3000], "bandpass", fs=FS)
    hum_free_fan = signal.lfilter(b, a, w)
    hiss = signal.lfilter(*signal.butter(1, 4000, "highpass", fs=FS), rng.standard_normal(n))
    pink = signal.lfilter([0.049922035, -0.095993537, 0.050612699, -0.004408786],
                          [1, -2.494956002, 2.017265875, -0.522189400], rng.standard_normal(n))
    x = hum_free_fan + 0.5 * hiss + 0.8 * pink
    return x / np.sqrt(np.mean(x ** 2))


def click(n_ms=6.0):
    n = int(FS * n_ms / 1000)
    t = np.arange(n) / FS
    burst = rng.standard_normal(n) * np.exp(-t / 0.0015)
    burst = signal.lfilter(*signal.butter(2, 1500, "highpass", fs=FS), burst)
    return burst / np.max(np.abs(burst))


def clap():
    n = int(FS * 0.25)
    t = np.arange(n) / FS
    x = rng.standard_normal(n) * (np.exp(-t / 0.012) + 0.08 * np.exp(-t / 0.08))
    x = signal.lfilter(*signal.butter(2, [400, 9000], "bandpass", fs=FS), x)
    return x / np.max(np.abs(x))


def breath(dur=0.45):
    n = int(FS * dur)
    x = signal.lfilter(*signal.butter(2, [500, 2500], "bandpass", fs=FS), rng.standard_normal(n))
    env = np.sin(np.pi * np.arange(n) / n) ** 1.5
    x = x * env
    return x / np.sqrt(np.mean(x ** 2))


def harmonic(f0, dur, formants=((800, 1.0), (1200, 0.7), (2900, 0.4)), jitter=0.0, vib=0.0):
    n = int(FS * dur)
    t = np.arange(n) / FS
    f = f0(t) if callable(f0) else np.full(n, f0)
    f = f * (1 + vib * np.sin(2 * np.pi * 5.5 * t)) * (1 + jitter * np.cumsum(rng.standard_normal(n)) / np.sqrt(n))
    ph = 2 * np.pi * np.cumsum(f) / FS
    x = np.zeros(n)
    for k in range(1, 40):
        fk = k * f
        amp = sum(a / (1 + ((fk - fc) / (0.15 * fc)) ** 2) for fc, a in formants) / k ** 0.5
        x += amp * np.sin(k * ph) * (fk < 20000)
    env = np.minimum(1, np.minimum(t / 0.05, (dur - t) / 0.08))
    return x * env


def scream():
    """High (650 -> 950 Hz), rough, hard-clipped scream."""
    x = harmonic(lambda t: 650 + 300 * t / t[-1], 1.2, formants=((1000, 1.0), (1800, 0.9), (3200, 0.6)), jitter=0.3)
    x += 0.15 * signal.lfilter(*signal.butter(2, [1000, 6000], "bandpass", fs=FS), rng.standard_normal(len(x)))
    x = np.clip(4 * x / np.max(np.abs(x)), -1, 1)
    return x / np.sqrt(np.mean(x ** 2))


def high_note():
    """Sung high note, 880 Hz with vibrato."""
    x = harmonic(880, 1.5, formants=((900, 1.0), (1300, 0.5), (3000, 0.3)), vib=0.02)
    return x / np.sqrt(np.mean(x ** 2))


def shout(y):
    """Louder, brighter, pitched-up, slightly overdriven version of speech."""
    y = signal.resample_poly(y, 4, 5)       # +3.9 semitones (and faster)
    y = signal.lfilter(*signal.butter(1, 1500, "highpass", fs=FS), y) * 1.5 + y
    y = np.tanh(2.5 * y / np.max(np.abs(y))) # overdrive
    return y / np.sqrt(np.mean(y ** 2))


def main():
    src, outdir = sys.argv[1], sys.argv[2]
    os.makedirs(outdir, exist_ok=True)
    speech = load_speech(src)
    total = int(FS * 60)
    clean = np.zeros(total)
    events = []

    def put(x, t0, kind, gain_db, rms_ref=True):
        i0 = int(t0 * FS)
        x = x * db(gain_db)
        clean[i0:i0 + len(x)] += x[: total - i0]
        events.append({"kind": kind, "start": t0, "end": t0 + len(x) / FS})

    speech_db = -26.0     # RMS dBFS of normal speech
    t = 2.0
    put(speech[0], t, "speech", speech_db); t += len(speech[0]) / FS + 0.6
    put(breath(), t, "breath_loud", speech_db - 4); t += 0.7      # loud gasp
    put(speech[1], t, "speech", speech_db); t += len(speech[1]) / FS + 0.6
    put(breath(0.35), t, "breath_soft", speech_db - 24); t += 0.6  # very soft breath (near noise)
    put(speech[4], t, "speech", speech_db); t += len(speech[4]) / FS + 0.5
    put(breath(0.4), t, "breath_medium", speech_db - 14); t += 0.6  # ordinary audible breath
    sh = shout(speech[2])
    put(sh, t, "shout", speech_db + 16); t += len(sh) / FS + 0.8
    # typing in a pause
    for k in range(8):
        put(click(), t + k * 0.13 + rng.uniform(0, 0.03), "click", -30 + rng.uniform(-3, 3))
    t += 1.3
    for k in range(6):  # quieter keyboard further away
        put(click(), t + k * 0.15, "click_far", -40)
    t += 1.2
    # claps
    for k in range(3):
        put(clap(), t + k * 0.45, "clap", -8)
    t += 1.8
    put(speech[3], t, "speech", speech_db)
    # typing under speech
    for k in range(6):
        put(click(), t + 0.4 + k * 0.17, "click_under_speech", -30)
    t += len(speech[3]) / FS + 0.6
    put(sh[: int(FS * 1.5)], t, "shout", speech_db + 20); t += 2.0
    put(scream(), t, "scream", speech_db + 18); t += 1.8
    put(high_note(), t, "high_note", speech_db + 4); t += 2.0
    total_used = int(min(total, (t + 1.0) * FS))
    clean = clean[:total_used]
    events = [e for e in events if e["end"] <= total_used / FS]

    noise = fan_noise(total_used) * db(-52)
    for e in events:
        e["start"] = round(e["start"], 4); e["end"] = round(e["end"], 4)
    events.append({"kind": "noise_only", "start": 0.3, "end": 1.9})
    scene = clean + noise
    sf.write(os.path.join(outdir, "scene.wav"), scene.astype(np.float32), FS, subtype="FLOAT")
    sf.write(os.path.join(outdir, "scene_clean.wav"), clean.astype(np.float32), FS, subtype="FLOAT")
    sf.write(os.path.join(outdir, "scene_noise.wav"), noise.astype(np.float32), FS, subtype="FLOAT")
    with open(os.path.join(outdir, "events.json"), "w") as f:
        json.dump(events, f, indent=1)

    # Latency probe: noise floor + speech + sparse unit impulses.
    imp = fan_noise(FS * 6) * db(-52)
    imp[FS * 1: FS * 1 + min(len(speech[5]), FS * 5)] += speech[5][: FS * 5] * db(speech_db)
    sf.write(os.path.join(outdir, "latency.wav"), imp.astype(np.float32), FS, subtype="FLOAT")
    print(f"scene {total_used / FS:.1f}s, {len(events)} events -> {outdir}")


if __name__ == "__main__":
    main()
