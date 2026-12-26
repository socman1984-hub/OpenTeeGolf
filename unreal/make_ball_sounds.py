"""Cuts the ball's sounds (unreal/OpenTeeGolf/BallSounds/*.wav) from real recordings on Freesound.

    python unreal/make_ball_sounds.py [folder to keep the downloads in]

Each row below is one hit: which recording, when in it (the impact itself), how it's trimmed and tuned.
The game picks one of a kind at random, never the same twice running (OTGBallRecordings.cpp).
Needs ffmpeg and numpy. Every source is CC0 or CC BY: NOTICE.md credits them, so add a row there with any
new one - and read a recording's page first: some "CC0" golf sounds are cut from television.
"""
import os, subprocess, sys, urllib.request, wave
import numpy as np

RATE = 48000
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "OpenTeeGolf", "BallSounds")
PREVIEW = {  # Freesound number: its preview's path
    78413: "78/78413_43", 593483: "593/593483_12595642", 98334: "98/98334_1386366", 349320: "349/349320_6004478",
    160761: "160/160761_2895542", 622414: "622/622414_2911101", 349325: "349/349325_6004478", 349322: "349/349322_6004478",
    654498: "654/654498_13726799", 21877: "21/21877_119168", 408260: "408/408260_7906405", 593482: "593/593482_12595642",
    20428: "20/20428_50975", 570971: "570/570971_7987826", 570972: "570/570972_7987826", 570974: "570/570974_7987826",
    570976: "570/570976_7987826", 570966: "570/570966_7987826", 521587: "521/521587_9395330", 543699: "543/543699_11072224",
    655635: "655/655635_13806325", 655636: "655/655636_13806325", 655637: "655/655637_13806325", 81172: "81/81172_384035",
}
# kind: (seconds before the impact, seconds after, high pass Hz, speed-up, [(recording, impact at)...])
KINDS = {
    "driver": (0.004, 0.42, 110, 1.0, [(78413, 1.20), (78413, 12.03), (78413, 30.57), (78413, 32.42), (78413, 53.56), (78413, 59.89), (593483, 0.69)]),
    "iron": (0.022, 0.22, 90, 1.0, [(98334, 1.33), (98334, 3.40), (98334, 6.86), (98334, 10.58), (349320, 25.09), (160761, 0.22)]),
    "wedge": (0.018, 0.20, 90, 1.0, [(349325, 1.95), (349322, 0.75), (654498, 0.68), (622414, 0.51), (21877, 1.02)]),
    "putter": (0.002, 0.16, 180, 1.0, [(408260, 1.19), (408260, 2.20), (408260, 3.85), (408260, 6.11), (408260, 9.79), (408260, 11.62)]),
    # (stones dropped on grass, sped up to something as small as a ball)
    "grass": (0.006, 0.13, 60, 1.6, [(570971, 0.10), (570972, 0.12), (570974, 0.07), (570976, 0.055), (570966, 0.06)]),
    "sand": (0.006, 0.30, 90, 1.25, [(543699, 6.58), (543699, 9.68), (543699, 15.60), (543699, 11.47)]),
    "hard": (0.002, 0.10, 120, 1.0, [(655635, 0.16), (655636, 0.09), (655637, 0.09), (81172, 0.64)]),
    "cup": (0.004, 1.15, 90, 1.0, [(593482, 1.04), (593482, 4.34), (20428, 0.08)]),
}


def load(n, folder):
    path = os.path.join(folder, f"{n}.mp3")
    if not os.path.exists(path):
        req = urllib.request.Request(f"https://cdn.freesound.org/previews/{PREVIEW[n]}-hq.mp3", headers={"User-Agent": "Mozilla/5.0"})
        with urllib.request.urlopen(req, timeout=60) as r, open(path, "wb") as f:
            f.write(r.read())
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-f", "f32le", "-ac", "1", "-ar", str(RATE), "-"], capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.float32).astype(float)


def high_pass(x, hz):
    f = np.fft.rfftfreq(len(x) * 2, 1 / RATE)
    r = (f / hz) ** 4
    return np.fft.irfft(np.fft.rfft(x, len(x) * 2) * r / (1 + r))[: len(x)]


def cut(x, at, before, after, hz, speed):
    # (the impact: the loudest moment within 25 ms of where the table says)
    around = int(0.3 * RATE)
    c = int(at * RATE)
    lo = max(0, c - around)
    s = high_pass(x[lo : c + int((after * speed + 0.3) * RATE)], hz)
    w = int(0.025 * RATE)
    a = max(0, c - lo - w)
    peak = a + int(np.abs(s[a : c - lo + w]).argmax())
    start = max(0, peak - int(before * speed * RATE))
    s = s[start : peak + int(after * speed * RATE)]
    if speed != 1:
        s = np.interp(np.arange(0, len(s) - 1, speed), np.arange(len(s)), s)
    rise = max(8, int(before * RATE * 0.7))
    s[:rise] *= np.linspace(0, 1, rise) ** 2
    # (its end faded, so the recording's own background goes with it)
    fade = int(len(s) * 0.55)
    s[-fade:] *= np.cos(np.linspace(0, np.pi / 2, fade)) ** 2
    return s


def level(clips):
    """Each as loud as the next over its loudest 40 ms, the sharpest peaks rounded off, the kind's top peak at 0.95"""
    w = int(0.04 * RATE)
    out = [np.tanh(s / np.sqrt(np.convolve(s**2, np.ones(w) / w)).max() * 0.13) for s in clips]
    top = max(np.abs(s).max() for s in out)
    return [s * 0.95 / top for s in out]


def save(name, s):
    with wave.open(os.path.join(OUT, name + ".wav"), "wb") as f:
        f.setnchannels(1), f.setsampwidth(2), f.setframerate(RATE)
        f.writeframes((np.clip(s, -1, 1) * 32767).astype("<i2").tobytes())


def main():
    folder = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.environ.get("TEMP", "/tmp"), "ball-sounds")
    os.makedirs(folder, exist_ok=True)
    os.makedirs(OUT, exist_ok=True)
    have = {n: load(n, folder) for n in PREVIEW}
    made = {}
    for kind, (before, after, hz, speed, takes) in KINDS.items():
        made[kind] = level([cut(have[n], at, before, after, hz, speed) for n, at in takes])

    def over(a, b, gain, late=0.0):
        n, d = max(len(a), len(b) + int(late * RATE)), int(late * RATE)
        s = np.zeros(n)
        s[: len(a)] += a
        s[d : d + len(b)] += b * gain
        return s

    # the rough: the same thud, duller, with grass brushed aside (a boot's step through it)
    steps = have[521587]
    e = np.convolve(high_pass(steps, 900) ** 2, np.ones(4800) / 4800, "same")
    brush = []
    while len(brush) < len(made["grass"]):
        i = int(e.argmax())
        b = cut(steps, i / RATE, 0.004, 0.16, 900, 1.0)
        b *= np.exp(-np.arange(len(b)) / (0.035 * RATE))
        brush.append(b / np.abs(b).max())
        e[max(0, i - 14400) : i + 14400] = 0
    made["rough"] = level([over(g, b, 0.22) for g, b in zip(made["grass"], brush)])
    # a bunker shot: the club through the sand, and only a little of the ball
    made["bunker"] = level([over(s, w, 0.3) for s, w in zip(made["sand"], made["wedge"][1:])])
    for kind, clips in made.items():
        for i, s in enumerate(clips, 1):
            save(f"{kind}_{i}", s)
        print(kind, len(clips), " ".join(f"{len(s) / RATE:.2f}s/{np.abs(s).max():.2f}" for s in clips))


main()
