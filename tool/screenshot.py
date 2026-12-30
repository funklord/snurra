#!/usr/bin/env python3
"""The README's pictures, made from the current build: `make screenshots`.

    python3 tool/screenshot.py PATH_TO_SNURRA OUT_DIR

Two demo tunes are made here -- a kick, a bass and a chord, at 124 and
128 BPM -- so nothing of anybody's is in the picture, and snurra is run
headless (-platform offscreen) on them, as a train and on the DJ player's
decks, its window grabbed by
snurra itself when $SNURRA_SCREENSHOT names a file (src/main.cpp). Its
cache, settings and runtime directory are a temporary directory of this
run's own, removed with it: the person's are never read or written.

Bounded: each snurra is given 60 s and then killed.
"""

import json
import math
import os
import struct
import subprocess
import sys
import tempfile
import wave

RATE = 44100


def tune(path, bpm, root_hz, seconds):
	"""A loop of four bars: a kick on each beat, a bass on the off-beat,
	and a chord swelling across each bar, quiet at its start."""
	frames = int(seconds * RATE)
	beat = 60.0 / bpm
	out = bytearray()
	for i in range(frames):
		t = i / RATE
		in_beat = t % beat
		kick = math.sin(2 * math.pi * (50 + 90 * math.exp(-in_beat * 30)) * in_beat) * math.exp(-in_beat * 9)
		off = (t + beat / 2) % beat
		bass = 0.5 * math.sin(2 * math.pi * root_hz * t) * math.exp(-off * 6)
		bar = (t % (4 * beat)) / (4 * beat)
		chord = 0.12 * bar * sum(math.sin(2 * math.pi * root_hz * 4 * r * t) for r in (1, 1.25, 1.5))
		value = max(-1.0, min(1.0, 0.6 * kick + bass + chord))
		sample = int(value * 30000)
		out += struct.pack("<hh", sample, sample)
	with wave.open(path, "wb") as w:
		w.setnchannels(2)
		w.setsampwidth(2)
		w.setframerate(RATE)
		w.writeframes(bytes(out))


def main(argv):
	if len(argv) != 3:
		print(__doc__.strip().splitlines()[2], file=sys.stderr)
		return 2
	snurra, out_dir = os.path.abspath(argv[1]), os.path.abspath(argv[2])
	if not os.access(snurra, os.X_OK):
		print("screenshot: no snurra at %s" % snurra, file=sys.stderr)
		return 1
	os.makedirs(out_dir, exist_ok=True)
	with tempfile.TemporaryDirectory(prefix="snurra-shot.") as scratch:
		first = os.path.join(scratch, "Night Drive.wav")
		second = os.path.join(scratch, "Harbour Lights.wav")
		tune(first, 124, 55.0, 24)
		tune(second, 128, 49.0, 24)
		runtime = os.path.join(scratch, "run")
		os.mkdir(runtime, 0o700)
		# A screen of 1600 x 1200: the offscreen platform's own is 720 px
		# tall, under what the deck view needs, and squeezed its mixer.
		screen = os.path.join(scratch, "screen.json")
		with open(screen, "w") as f:
			json.dump({"screens": [{"name": "shot", "x": 0, "y": 0, "width": 1600, "height": 1200,
			                        "logicalDpiX": 96, "logicalDpiY": 96}]}, f)
		env = dict(os.environ, SNURRA_DEMUCS="/nonexistent", SNURRA_WHISPER="/nonexistent", QT_QPA_PLATFORM="offscreen:configfile=" + screen, SNURRA_CACHE=os.path.join(scratch, "cache"),
		           XDG_CONFIG_HOME=os.path.join(scratch, "config"), XDG_CACHE_HOME=os.path.join(scratch, "cache"),
		           XDG_DATA_HOME=os.path.join(scratch, "data"),
		           XDG_RUNTIME_DIR=runtime, SNURRA_RUNTIME_DIR=runtime, HOME=scratch,
		           SNURRA_THEME="dark", SNURRA_OUTPUT="null")
		# The player with the two as a train, and the DJ player with one on
		# each deck.
		shots = [("player.png", ["--geometry", "720x260+0+0", first, second]),
		         ("dj.png", ["--dj", "--geometry", "1100x760+0+0", first, second])]
		for picture, arguments in shots:
			target = os.path.join(out_dir, picture)
			env["SNURRA_SCREENSHOT"] = target
			try:
				subprocess.run([snurra, "--nosound"] + arguments, env=env, cwd=scratch, timeout=60, check=True,
				               stdout=subprocess.DEVNULL)
			except subprocess.TimeoutExpired:
				print("screenshot: snurra did not finish in 60 s", file=sys.stderr)
				return 1
			except subprocess.CalledProcessError as e:
				print("screenshot: snurra exited %d" % e.returncode, file=sys.stderr)
				return 1
			if not os.path.isfile(target) or os.path.getsize(target) == 0:
				print("screenshot: snurra wrote no picture", file=sys.stderr)
				return 1
			print("screenshot: %s" % target)
	return 0


if __name__ == "__main__":
	sys.exit(main(sys.argv))
