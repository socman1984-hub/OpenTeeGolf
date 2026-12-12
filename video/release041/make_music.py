"""Original upbeat background music for OpenTeeGolf's release videos, synthesised from scratch (no samples).

Bright dance-pop in A major at 124 BPM (A E F#m D): four-on-the-floor kick, claps, off-beat hats, a
pumping octave bass, plucked chords, a sidechained pad and a catchy hook in the intro, the choruses and
the outro, with risers and crashes at the section changes.   python make_music.py <seconds> <out.wav>
"""
import sys
import wave

import numpy as np

SR = 44100
BPM = 124
BEAT = 60 / BPM
BAR = 4 * BEAT
rng = np.random.default_rng(41)


def midi(n):
    return 440.0 * 2 ** ((n - 69) / 12)


def lowpass(x, cutoff):
    X = np.fft.rfft(x)
    f = np.fft.rfftfreq(len(x), 1 / SR)
    return np.fft.irfft(X / np.sqrt(1 + (f / cutoff) ** 4), len(x))


def highpass(x, cutoff):
    X = np.fft.rfft(x)
    f = np.fft.rfftfreq(len(x), 1 / SR)
    return np.fft.irfft(X * (1 - 1 / np.sqrt(1 + (f / cutoff) ** 4)), len(x))


def bandpass(x, lo, hi):
    return highpass(lowpass(x, hi), lo)


def saw(f, t, harmonics=12):
    s = np.zeros_like(t)
    for h in range(1, harmonics + 1):
        if f * h > SR / 2.2:
            break
        s += np.sin(2 * np.pi * f * h * t) / h
    return s


class Bus:
    def __init__(self, n):
        self.buf = np.zeros((n, 2))

    def add(self, t, sig, pan=0.0, gain=1.0):
        i = int(t * SR)
        if i >= len(self.buf) or i < 0:
            return
        sig = sig[: len(self.buf) - i] * gain
        self.buf[i: i + len(sig), 0] += sig * np.cos((pan + 1) * np.pi / 4)
        self.buf[i: i + len(sig), 1] += sig * np.sin((pan + 1) * np.pi / 4)


# ---- instruments -------------------------------------------------------------------------------

def kick():
    n = int(0.4 * SR)
    t = np.arange(n) / SR
    f = 50 + 120 * np.exp(-t * 38)
    s = np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t * 7.5)
    s = np.tanh(s * 1.8)
    click = highpass(rng.standard_normal(n), 2000) * np.exp(-t * 400) * 0.25
    return (s + click) * 0.62


def clap():
    n = int(0.3 * SR)
    t = np.arange(n) / SR
    noise = bandpass(rng.standard_normal(n), 1000, 6500)
    e = np.zeros(n)
    for k, d in enumerate((0.0, 0.009, 0.018, 0.027)):
        tt = t - d
        e += np.where(tt >= 0, np.exp(-np.maximum(tt, 0) * (90 if k < 3 else 18)), 0)
    return noise * e * 0.32


def hat(open_=False):
    n = int((0.22 if open_ else 0.05) * SR)
    t = np.arange(n) / SR
    s = highpass(rng.standard_normal(n), 8000) * np.exp(-t * (16 if open_ else 90))
    return s * (0.16 if open_ else 0.09)


def crash():
    n = int(2.2 * SR)
    t = np.arange(n) / SR
    return highpass(rng.standard_normal(n), 5000) * np.exp(-t * 1.9) * 0.13


def riser(seconds):
    n = int(seconds * SR)
    t = np.arange(n) / SR
    u = t / seconds
    noise = rng.standard_normal(n)
    # (a band sweeping up: done in slices so the filter can move)
    out = np.zeros(n)
    k = 16
    for i in range(k):
        a, b = i * n // k, (i + 1) * n // k
        c = 800 * (12 ** (i / k))
        out[a:b] = bandpass(noise[a:b], c * 0.6, c * 1.8)
    return out * (u ** 2) * 0.22


def bass(note, length):
    n = int((length + 0.05) * SR)
    t = np.arange(n) / SR
    f = midi(note)
    s = saw(f, t, 10) * 0.6 + np.sin(2 * np.pi * f * t) * 0.8
    s = lowpass(s, 900)
    e = np.minimum(1, t / 0.004) * np.where(t < length, 1.0, np.exp(-(t - length) / 0.02)) * (0.75 + 0.25 * np.exp(-t * 8))
    return np.tanh(s * 1.4) * e * 0.30


def pluck(note, length, vel=1.0):
    n = int((length + 0.35) * SR)
    t = np.arange(n) / SR
    f = midi(note)
    s = np.zeros(n)
    for det in (-0.12, 0.0, 0.12):
        s += saw(f * (1 + det / 100 * 5), t + rng.uniform(0, 0.01), 14)
    # (the filter closing fast: a pluck)
    bright = lowpass(s, 6000) * np.exp(-t * 9) + lowpass(s, 1500) * (1 - np.exp(-t * 9))
    e = np.minimum(1, t / 0.003) * np.exp(-t * 5.5) * np.where(t < length, 1.0, np.exp(-(t - length) / 0.06))
    return bright * e * vel * 0.045


def pad(note, length):
    n = int((length + 1.0) * SR)
    t = np.arange(n) / SR
    f = midi(note)
    s = np.zeros(n)
    for det in (-0.15, -0.05, 0.05, 0.15):
        s += saw(f * (1 + det / 100 * 6), t + rng.uniform(0, 0.02), 8)
    s = lowpass(s, 2200)
    e = np.minimum(1, t / 0.25) * np.where(t < length, 1.0, np.exp(-(t - length) / 0.4))
    return s * e * 0.018


def lead(note, length, vel=1.0):
    n = int((length + 0.6) * SR)
    t = np.arange(n) / SR
    f = midi(note) * (1 + 0.003 * np.sin(2 * np.pi * 5.5 * t) * np.minimum(1, t / 0.25))
    ph = 2 * np.pi * np.cumsum(f) / SR
    sq = np.sign(np.sin(ph)) * 0.35 + np.sin(ph) * 0.5 + np.sin(2 * ph) * 0.15
    sq = lowpass(sq, 4500)
    bellish = np.sin(ph + 1.5 * np.sin(2 * ph) * np.exp(-t * 6)) * np.exp(-t * 3)
    e = np.minimum(1, t / 0.006) * (0.65 + 0.35 * np.exp(-t * 4)) * np.where(t < length, 1.0, np.exp(-(t - length) / 0.12))
    return (sq * 0.6 + bellish * 0.5) * e * vel * 0.10


# ---- the song ----------------------------------------------------------------------------------

CH = {   # root (bass) and voicing (plucks / pad)
    "A": (45, [64, 69, 73, 76]),
    "E": (40, [64, 68, 71, 76]),
    "F#m": (42, [61, 66, 69, 73]),
    "D": (38, [62, 66, 69, 74]),
    "Bm": (47, [62, 66, 71, 74]),
}
LOOP = ["A", "E", "F#m", "D"]
BUILD = ["D", "E", "F#m", "E"]
HOOK = [   # (beat in the four bars, midi note, length in beats)
    (0, 76, .5), (0.5, 76, .5), (1, 73, .5), (1.5, 76, 1), (2.5, 78, .5), (3, 76, 1),
    (4, 71, .5), (4.5, 73, .5), (5, 76, 1), (6, 73, .5), (6.5, 71, 1.5),
    (8, 73, .5), (8.5, 73, .5), (9, 69, .5), (9.5, 73, 1), (10.5, 76, .5), (11, 78, 1),
    (12, 78, .5), (12.5, 76, .5), (13, 74, .5), (13.5, 73, .5), (14, 71, 1), (15, 69, 1),
]
PLUCK_RHYTHM = [(0, .4), (0.75, .3), (1.5, .4), (2.5, .4), (3.25, .3), (3.5, .4)]


def plan_for(bars):
    """Each bar's (chord, part): intro 4, then groove/chorus/break blocks, the outro the last 4."""
    plan, b = [], 0
    block = 0
    while b < bars:
        left = bars - b
        if b == 0:
            part = [(c, "intro") for c in LOOP]
        elif left <= 5:
            part = [(c, "outro") for c in LOOP] + [("A", "end")]
        else:
            kind = ("groove", "chorus", "groove", "break")[block % 4]
            block += 1
            if kind == "break":
                part = [(c, "break") for c in BUILD]
            else:
                part = [(c, kind) for c in LOOP] * 2
        plan += part
        b += len(part)
    plan = plan[:bars]
    if plan and plan[-1][1] != "end":
        plan[-1] = ("A", "end")
    return plan


def build(seconds):
    bars = int(np.ceil(seconds / BAR)) + 1
    n = int((bars * BAR + 3) * SR)
    drums, music = Bus(n), Bus(n)
    plan = plan_for(bars)
    for i, (name, part) in enumerate(plan):
        t0 = i * BAR
        root, voicing = CH[name]
        nxt = plan[i + 1][1] if i + 1 < len(plan) else None
        if part == "end":
            for k, nn in enumerate(voicing):
                music.add(t0 + k * 0.01, pluck(nn, BAR * 1.5, 1.1), pan=-0.3 + k * 0.2)
                music.add(t0, pad(nn - 12, BAR * 1.5), pan=-0.3 + k * 0.2)
            music.add(t0, bass(root, BAR * 0.9))
            drums.add(t0, kick())
            drums.add(t0, crash(), pan=0.2)
            music.add(t0, lead(81, BEAT * 3, 0.8), pan=0.15)
            continue
        full = part in ("groove", "chorus", "outro")
        # section starts: a crash; the bar before a new section: a riser
        if i > 0 and plan[i - 1][1] != part and part in ("groove", "chorus"):
            drums.add(t0, crash(), pan=0.2)
        if nxt and nxt != part and nxt in ("groove", "chorus") and (i + 1) % 4 == 0:
            music.add(t0, riser(BAR), pan=0.0, gain=1.0)
        # drums
        if full or (part == "intro" and i >= 2):
            for b4 in range(4):
                drums.add(t0 + b4 * BEAT, kick(), gain=0.75 if part == "intro" else 1.0)
        if full:
            for b4 in (1, 3):
                drums.add(t0 + b4 * BEAT, clap(), pan=0.05)
            for b8 in range(4):
                drums.add(t0 + (b8 + 0.5) * BEAT, hat(True), pan=0.3)
            for s16 in range(16):
                if s16 % 4 != 2:
                    drums.add(t0 + s16 * BEAT / 4, hat(), pan=-0.35, gain=0.6 + 0.4 * (s16 % 2))
        elif part == "break":
            for s16 in range(16):
                drums.add(t0 + s16 * BEAT / 4, hat(), pan=-0.35, gain=0.4 + 0.3 * (s16 % 2))
            if i % 4 == 3:   # (a snare-roll of claps into the drop)
                for s16 in range(8, 16):
                    drums.add(t0 + s16 * BEAT / 4, clap(), gain=0.25 + 0.06 * (s16 - 8))
        # bass: pumping octaves on the off-beats
        if full:
            for e8 in range(8):
                note = root + (12 if e8 % 2 else 0)
                music.add(t0 + e8 * BEAT / 2 + 0.01, bass(note, BEAT / 2 * 0.8), gain=1.0 if e8 % 2 else 0.85)
        elif part == "break":
            music.add(t0, bass(root, BAR * 0.95), gain=0.7)
        # plucked chords
        vel = 0.75 if part in ("intro", "break") else 1.0
        for beat, ln in PLUCK_RHYTHM:
            for k, nn in enumerate(voicing):
                music.add(t0 + beat * BEAT + k * 0.004, pluck(nn, ln * BEAT, vel), pan=-0.35 + k * 0.23)
        # pad (pumped below)
        if part != "intro" or i >= 2:
            for k, nn in enumerate(voicing[:3]):
                music.add(t0, pad(nn - 12, BAR), pan=(-0.5, 0.0, 0.5)[k])
    # the hook: intro, every chorus, the outro (four bars each, from bars where LOOP begins)
    i = 0
    while i < len(plan):
        part = plan[i][1]
        if part in ("intro", "chorus", "outro") and plan[i][0] == "A":
            for beat, nn, ln in HOOK:
                t = i * BAR + beat * BEAT
                if int(t / BAR) < len(plan) and plan[int(t / BAR)][1] != "end":
                    music.add(t, lead(nn, ln * BEAT * 0.92, 0.85 if part == "intro" else 1.0), pan=0.12)
                    if part == "chorus":
                        music.add(t, lead(nn - 12, ln * BEAT * 0.92, 0.45), pan=-0.12)
            i += 4
        else:
            i += 1
    # sidechain pump: the music ducks on every beat of the kick
    t = np.arange(n) / SR
    ph = (t % BEAT) / BEAT
    pump = 1 - 0.55 * np.exp(-ph * 9)
    music.buf *= pump[:, None]
    return drums.buf + music.buf, n


def reverb(x, seconds=1.6, mix=0.16):
    n = int(seconds * SR)
    t = np.arange(n) / SR
    out = np.zeros_like(x)
    for ch in range(2):
        ir = rng.standard_normal(n) * np.exp(-t * 4.0)
        ir = lowpass(ir, 7000)
        ir[: int(0.015 * SR)] = 0
        ir /= np.sqrt(np.sum(ir ** 2))
        L = len(x) + n
        out[:, ch] = np.fft.irfft(np.fft.rfft(x[:, ch], L) * np.fft.rfft(ir, L), L)[: len(x)]
    return x * (1 - mix) + out * mix * 1.4


def main():
    seconds = float(sys.argv[1])
    out = sys.argv[2]
    x, _ = build(seconds)
    x = reverb(x)
    x = x[: int((seconds + 3) * SR)]
    for ch in range(2):
        x[:, ch] = highpass(x[:, ch], 30)
    x = np.tanh(x / np.max(np.abs(x)) * 1.8)
    x = x / np.max(np.abs(x)) * 0.9
    with wave.open(out, "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes((x * 32767).astype(np.int16).tobytes())
    print("wrote", out, round(len(x) / SR, 1), "s")


if __name__ == "__main__":
    main()
