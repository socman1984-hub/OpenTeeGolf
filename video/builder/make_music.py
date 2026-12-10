"""Original background music for the OpenTeeGolf course builder video, synthesised from scratch (no samples).

Bright, relaxed pop in D major at 100 BPM (Bm G D A): electric piano, warm pad, bass, soft drums, a light
bell melody in the intro and outro. python make_music.py <seconds> <out.wav>
"""
import sys
import numpy as np

SR = 44100
BPM = 100
BEAT = 60 / BPM
BAR = 4 * BEAT
rng = np.random.default_rng(11)


def midi(n):
    return 440.0 * 2 ** ((n - 69) / 12)


def env_adsr(n, a, d, s, r, length):
    """An ADSR envelope n samples long; the note is held for `length` seconds."""
    t = np.arange(n) / SR
    e = np.where(t < a, t / max(a, 1e-4), s + (1 - s) * np.exp(-(t - a) / max(d, 1e-4)))
    rel = t > length
    e = np.where(rel, e * np.exp(-(t - length) / max(r, 1e-4)), e)
    return e


def lowpass(x, cutoff, q=0.0):
    X = np.fft.rfft(x)
    f = np.fft.rfftfreq(len(x), 1 / SR)
    h = 1 / np.sqrt(1 + (f / cutoff) ** 4)
    return np.fft.irfft(X * h, len(x))


def highpass(x, cutoff):
    X = np.fft.rfft(x)
    f = np.fft.rfftfreq(len(x), 1 / SR)
    h = 1 - 1 / np.sqrt(1 + (f / cutoff) ** 4)
    return np.fft.irfft(X * h, len(x))


def bandpass(x, lo, hi):
    return highpass(lowpass(x, hi), lo)


class Track:
    def __init__(self, seconds):
        self.n = int(seconds * SR) + SR * 4
        self.buf = np.zeros((self.n, 2))

    def add(self, t, sig, pan=0.0, gain=1.0):
        i = int(t * SR)
        if i >= self.n:
            return
        sig = sig[: self.n - i] * gain
        l = np.cos((pan + 1) * np.pi / 4)
        r = np.sin((pan + 1) * np.pi / 4)
        self.buf[i : i + len(sig), 0] += sig * l
        self.buf[i : i + len(sig), 1] += sig * r


# ---- instruments -------------------------------------------------------------------------------

def epiano(note, length, vel=1.0):
    n = int((length + 1.6) * SR)
    t = np.arange(n) / SR
    f = midi(note)
    idx = 1.8 * np.exp(-t * 6) + 0.25
    mod = np.sin(2 * np.pi * f * t) * idx
    tone = np.sin(2 * np.pi * f * t + mod)
    tine = 0.18 * np.sin(2 * np.pi * f * 4.0 * t) * np.exp(-t * 14)
    trem = 1 + 0.12 * np.sin(2 * np.pi * 4.5 * t)
    e = env_adsr(n, 0.004, 1.1, 0.25, 0.35, length)
    return (tone + tine) * e * trem * vel * 0.22


def pad(note, length):
    n = int((length + 2.0) * SR)
    t = np.arange(n) / SR
    f = midi(note)
    s = np.zeros(n)
    for det in (-0.11, -0.04, 0.03, 0.1):
        ph = 2 * np.pi * f * (1 + det / 100 * 6) * t + rng.uniform(0, 6.28)
        # (a soft saw: a few harmonics)
        for h in range(1, 7):
            s += np.sin(ph * h) / h * (0.8 ** h)
    s = lowpass(s, 1400)
    e = env_adsr(n, 0.9, 2.0, 0.85, 1.4, length)
    return s * e * 0.025


def bass(note, length):
    n = int((length + 0.25) * SR)
    t = np.arange(n) / SR
    f = midi(note)
    s = np.sin(2 * np.pi * f * t) + 0.35 * np.sin(4 * np.pi * f * t) * np.exp(-t * 5)
    s = np.tanh(1.6 * s)
    e = env_adsr(n, 0.006, 0.5, 0.7, 0.08, length)
    return s * e * 0.30


def bell(note, length, vel=1.0):
    n = int((length + 2.2) * SR)
    t = np.arange(n) / SR
    f = midi(note)
    mod = np.sin(2 * np.pi * f * 3.5 * t) * 2.2 * np.exp(-t * 3)
    s = np.sin(2 * np.pi * f * t + mod) * np.exp(-t * 2.2)
    s += 0.3 * np.sin(2 * np.pi * f * 2 * t) * np.exp(-t * 4)
    att = np.minimum(1, t / 0.003)
    return s * att * vel * 0.11


def kick():
    n = int(0.45 * SR)
    t = np.arange(n) / SR
    f = 48 + 90 * np.exp(-t * 32)
    ph = 2 * np.pi * np.cumsum(f) / SR
    s = np.sin(ph) * np.exp(-t * 9)
    click = rng.standard_normal(n) * np.exp(-t * 300) * 0.15
    return (s + click) * 0.55


def snare():
    n = int(0.35 * SR)
    t = np.arange(n) / SR
    noise = bandpass(rng.standard_normal(n), 900, 7000) * np.exp(-t * 16)
    body = np.sin(2 * np.pi * 190 * t) * np.exp(-t * 25)
    return (noise * 0.55 + body * 0.35) * 0.45


def hat(open_=False):
    n = int((0.25 if open_ else 0.06) * SR)
    t = np.arange(n) / SR
    s = highpass(rng.standard_normal(n), 7500) * np.exp(-t * (14 if open_ else 70))
    return s * 0.12


def shaker():
    n = int(0.09 * SR)
    t = np.arange(n) / SR
    s = bandpass(rng.standard_normal(n), 4000, 11000)
    e = np.sin(np.pi * np.minimum(t / 0.09, 1)) ** 2
    return s * e * 0.05


# ---- the song ----------------------------------------------------------------------------------

# D major. Chords as midi notes (root for the bass, voicing for piano/pad).
CH = {
    "D": (38, [62, 66, 69, 74]),
    "A": (33, [61, 64, 69, 73]),
    "Bm": (35, [62, 66, 71, 74]),
    "G": (31, [62, 67, 71, 74]),
    "Em": (40, [62, 64, 67, 71]),
    "F#m": (42, [61, 66, 69, 73]),
}
VERSE = ["Bm", "G", "D", "A"]
LIFT = ["Em", "G", "D", "A", "Em", "F#m", "G", "A"]

# A light melody (bar offset in beats, midi note, length in beats) for the intro/outro, over VERSE.
MELODY = [
    (0, 74, 1), (1, 78, 1), (2, 76, 1), (3, 74, 1),
    (4, 74, 1.5), (5.5, 71, 0.5), (6, 74, 2),
    (8, 78, 1.5), (9.5, 76, 0.5), (10, 74, 1), (11, 78, 1),
    (12, 76, 1), (13, 73, 1), (14, 76, 2),
]


def build(seconds):
    tr = Track(seconds)
    bars = int(np.ceil(seconds / BAR))
    # sections: intro (no drums) 4 bars, verse with drums, a lift every so often, outro (last 4 bars)
    plan = []
    b = 0
    while b < bars:
        if b < 4:
            plan += [(c, "intro") for c in VERSE]; b += 4
        elif b >= bars - 4:
            plan += [(c, "outro") for c in VERSE]; b += 4
        elif (b // 4) % 4 == 3 and b + 8 <= bars - 4:
            plan += [(c, "lift") for c in LIFT]; b += 8
        else:
            plan += [(c, "verse") for c in VERSE]; b += 4
    plan = plan[:bars]
    last_bar = len(plan) - 1
    for i, (name, part) in enumerate(plan):
        t0 = i * BAR
        root, voicing = CH[name]
        final = i == last_bar
        # pad: the whole bar
        for nn in voicing[:3]:
            tr.add(t0, pad(nn - 12, BAR * (2 if final else 1)), pan=rng.uniform(-0.5, 0.5), gain=1.0)
        if final:
            for nn in voicing:
                tr.add(t0, epiano(nn, BAR * 1.5, 0.9), pan=0.0)
            tr.add(t0, bass(root, BAR), gain=0.9)
            tr.add(t0, bell(86, 2.0, 0.7), pan=0.3)
            continue
        # e-piano: a syncopated comp (1, the and of 2, 4), softer in the intro
        v = 0.6 if part == "intro" else 0.8
        for beat, ln in ((0, 1.2), (1.5, 0.8), (3, 0.9)):
            for k, nn in enumerate(voicing):
                tr.add(t0 + beat * BEAT + k * 0.006, epiano(nn, ln * BEAT, v * (0.9 if beat else 1.0)), pan=-0.25 + k * 0.17)
        # arpeggio sparkle on the lift
        if part == "lift":
            for s16 in range(8):
                nn = voicing[s16 % 4] + 12
                tr.add(t0 + s16 * BEAT / 2, bell(nn, 0.2, 0.35), pan=0.4 if s16 % 2 else -0.4)
        # bass
        if part != "intro":
            for beat, ln, off in ((0, 1.4, 0), (1.5, 0.4, 0), (2, 0.9, 0), (3, 0.4, 12), (3.5, 0.4, 0)):
                tr.add(t0 + beat * BEAT, bass(root + off, ln * BEAT), gain=0.9)
        elif i >= 2:
            tr.add(t0, bass(root, 3.5 * BEAT), gain=0.6)
        # drums
        if part in ("verse", "lift"):
            for beat in (0, 2.5) if part == "verse" else (0, 1, 2, 2.5, 3):
                tr.add(t0 + beat * BEAT, kick(), gain=0.9)
            for beat in (1, 3):
                tr.add(t0 + beat * BEAT, snare(), pan=0.05)
            for s8 in range(8):
                tr.add(t0 + s8 * BEAT / 2 + (0.012 if s8 % 2 else 0), hat(open_=(s8 == 7)),
                       pan=0.35, gain=1.0 if s8 % 2 == 0 else 0.7)
            for s16 in range(16):
                tr.add(t0 + s16 * BEAT / 4, shaker(), pan=-0.4, gain=0.6 + 0.4 * (s16 % 2))
        elif part == "intro" and i == 3:
            tr.add(t0 + 3.5 * BEAT, snare(), gain=0.5)
        elif part == "outro":
            tr.add(t0, kick(), gain=0.6)
            for s8 in range(8):
                tr.add(t0 + s8 * BEAT / 2, shaker(), pan=-0.4, gain=0.8)
    # melody on the intro and outro
    for start_bar in (0, max(0, last_bar - 4)):
        for beat, nn, ln in MELODY:
            t = start_bar * BAR + beat * BEAT
            if t < (last_bar) * BAR:
                tr.add(t, bell(nn, ln * BEAT, 0.9), pan=0.2)
    return tr


def reverb(x, seconds=2.2, mix=0.22):
    n = int(seconds * SR)
    t = np.arange(n) / SR
    out = np.zeros_like(x)
    for ch in range(2):
        ir = rng.standard_normal(n) * np.exp(-t * 3.2)
        ir = lowpass(ir, 6000)
        ir[: int(0.02 * SR)] = 0
        ir /= np.sqrt(np.sum(ir ** 2))
        L = len(x) + n
        y = np.fft.irfft(np.fft.rfft(x[:, ch], L) * np.fft.rfft(ir, L), L)[: len(x)]
        out[:, ch] = y
    return x * (1 - mix) + out * mix * 1.5


def main():
    seconds = float(sys.argv[1])
    out = sys.argv[2]
    tr = build(seconds)
    x = reverb(tr.buf)
    x = x[: int((seconds + 3) * SR)]
    # (gentle master: a touch of low cut, soft clip, normalise)
    for ch in range(2):
        x[:, ch] = highpass(x[:, ch], 35)
    x = np.tanh(x / np.max(np.abs(x)) * 1.6)
    x = x / np.max(np.abs(x)) * 0.89
    import wave
    with wave.open(out, "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes((x * 32767).astype(np.int16).tobytes())
    print("wrote", out, len(x) / SR, "s")


if __name__ == "__main__":
    main()
