"""Voice every script.json line: edge-tts en-US-AvaMultilingualNeural at -4% (every OpenTeeGolf video's narrator)."""
import json, os, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
os.makedirs(os.path.join(HERE, "vo"), exist_ok=True)
only = sys.argv[1:]
for key, text in json.load(open(os.path.join(HERE, "script.json"), encoding="utf-8")):
    if only and key not in only:
        continue
    out = os.path.join(HERE, "vo", key + ".mp3")
    subprocess.run(["edge-tts", "--voice", "en-US-AvaMultilingualNeural", "--rate=-4%", "--text", text, "--write-media", out], check=True)
    d = subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0", out], capture_output=True, text=True).stdout.strip()
    print(key, d)
