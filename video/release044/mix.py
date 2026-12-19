"""Mix the voice-over and music to the timeline render.py wrote, and put them on the video.

    python mix.py   -> OpenTeeGolf-0.44-whats-new.mp4
"""
import json
import os
import subprocess

HERE = os.path.dirname(os.path.abspath(__file__))
LEAD = 0.45


def main():
    tl = json.load(open(os.path.join(HERE, "timeline.json")))
    total = tl[-1][0] + tl[-1][1]
    # (the music made to the video's length)
    subprocess.run(["python", os.path.join(HERE, "make_music.py"), f"{total:.2f}", os.path.join(HERE, "music.wav")], check=True)
    inputs, parts = [], []
    k = 0
    for start, dur, key in tl:
        if not key:
            continue
        inputs += ["-i", os.path.join(HERE, "vo", key + ".mp3")]
        k += 1
        ms = int((start + LEAD) * 1000)
        parts.append(f"[{k}:a]aresample=44100,aformat=channel_layouts=stereo,adelay={ms}|{ms}[v{k}]")
    # (the scenes' own sounds - the commentators and the crowd - in with the voice-over)
    for at, wav, vol in json.load(open(os.path.join(HERE, "sounds.json"))):
        inputs += ["-i", wav]
        k += 1
        ms = int(at * 1000)
        parts.append(f"[{k}:a]aresample=44100,aformat=channel_layouts=stereo,volume={vol},adelay={ms}|{ms}[v{k}]")
    n = k
    vo_mix = "".join(f"[v{i}]" for i in range(1, n + 1)) + f"amix=inputs={n}:normalize=0:dropout_transition=0,"
    vo_mix += "highpass=f=80,acompressor=threshold=-20dB:ratio=3:attack=5:release=120,volume=1.6,apad=whole_dur=" + f"{total:.2f}" + "[vo]"
    fade_out = max(0, total - 3.5)
    graph = ";".join(parts + [
        vo_mix,
        "[vo]asplit=2[vo1][vokey]",
        f"[0:a]volume=0.42,afade=t=in:d=1.0,afade=t=out:st={fade_out:.2f}:d=3.5[mus]",
        # (the music dips under the voice and comes back up in the gaps)
        "[mus][vokey]sidechaincompress=threshold=0.02:ratio=6:attack=40:release=650:makeup=1[duck]",
        f"[duck][vo1]amix=inputs=2:normalize=0,atrim=0:{total:.2f},loudnorm=I=-15:TP=-1.5:LRA=11[out]",
    ])
    cmd = ["ffmpeg", "-y", "-loglevel", "error", "-i", os.path.join(HERE, "music.wav")] + inputs + [
        "-filter_complex", graph, "-map", "[out]", "-ar", "48000", os.path.join(HERE, "audio.wav")]
    subprocess.run(cmd, check=True)
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", os.path.join(HERE, "video_only.mp4"),
                    "-i", os.path.join(HERE, "audio.wav"), "-c:v", "copy", "-c:a", "aac", "-b:a", "192k",
                    "-shortest", "-movflags", "+faststart", os.path.join(HERE, "OpenTeeGolf-0.44-whats-new.mp4")], check=True)
    print("wrote OpenTeeGolf-0.44-whats-new.mp4", round(total, 1), "s")


if __name__ == "__main__":
    main()
