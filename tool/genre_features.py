#!/usr/bin/env python3
"""The 135 Bark-band numbers snurra's year and genre are taught on, read
from the AcousticBrainz Genre dataset's feature archives (project.md
#genre, #sounds-like): for each recording, each of the 27 bands' share of
the whole and four ratios to it -- spread, median, the mean change from
frame to frame and its spread -- as year.cpp works them out from the sound,
here from Essentia's barkbands mean, var, median, dmean and dvar.

	genre_features.py ARCHIVE.tar.bz2 OUT.bin
	genre_features.py --bpm ARCHIVE.tar.bz2 OUT.bpm
	genre_features.py --more ARCHIVE.tar.bz2 OUT.more
	genre_features.py --strikes ARCHIVE.tar.bz2 OUT.strikes
	genre_features.py --sharp ARCHIVE.tar.bz2 OUT.sharp

With --bpm, each recording's tempo instead (Essentia's rhythm.bpm), as its
id and one float32: what tells house from trance, which the bands hardly
do, and what snurra's beats give it too. With --more, four more to try
before snurra measures any of them: the ReplayGain, the dynamic complexity,
the onset rate and the danceability, as its id and four float32. With
--strikes, what is struck on each beat, as strikes.h has it, from Essentia's
beats_loudness and beats_loudness_band_ratio: its id and 28 float32. With
--sharp, how sharply each band moves, as strikes.h has it too, from the
barkbands' dmean2, dvar2 and max, and how often something begins, the onset
rate: its id and 82 float32.

Reads the archive as a stream, a recording's JSON at a time, and writes for
each: its MusicBrainz recording id (16 bytes) and 135 float32, little-
endian, bands within each of the five. Standard library only, to run on the
NAS beside the data. Ends at the archive's end; a recording without bark
bands is passed over and counted.
"""

import bz2
import json
import math
import struct
import sys
import tarfile
import uuid

BANDS = 27


def numbers_of(low):
	bark = low.get("lowlevel", {}).get("barkbands")
	if not bark:
		return None
	mean, var, median = bark.get("mean"), bark.get("var"), bark.get("median")
	dmean, dvar = bark.get("dmean"), bark.get("dvar")
	if not all(isinstance(x, list) and len(x) == BANDS for x in (mean, var, median, dmean, dvar)):
		return None
	total = sum(mean)
	if total < 1e-12:
		return None
	out = [0.0] * (5 * BANDS)
	for b in range(BANDS):
		m = mean[b] / total + 1e-12
		scale = 1 / total
		of = (
			math.log(m),
			math.log(math.sqrt(max(var[b], 0)) * scale + 1e-12) - math.log(m),
			math.log(median[b] * scale + 1e-12) - math.log(m),
			math.log(dmean[b] * scale + 1e-12) - math.log(m),
			math.log(math.sqrt(max(dvar[b], 0)) * scale + 1e-12) - math.log(m),
		)
		for k in range(5):
			out[k * BANDS + b] = of[k]
	return out


def bpm_of(low):
	bpm = low.get("rhythm", {}).get("bpm")
	return [float(bpm)] if isinstance(bpm, (int, float)) and 30 < bpm < 300 else None


def more_of(low):
	gain = low.get("metadata", {}).get("audio_properties", {}).get("replay_gain")
	found = [gain, low.get("lowlevel", {}).get("dynamic_complexity"), low.get("rhythm", {}).get("onset_rate"), low.get("rhythm", {}).get("danceability")]
	return [float(v) for v in found] if all(isinstance(v, (int, float)) for v in found) else None


def strikes_of(low):
	rhythm = low.get("rhythm", {})
	share, loud = rhythm.get("beats_loudness_band_ratio"), rhythm.get("beats_loudness")
	if not isinstance(share, dict) or not isinstance(loud, dict) or not loud.get("mean") or rhythm.get("beats_count", 0) < 32:
		return None
	out = [float(v) for v in share["mean"]] + [math.sqrt(max(v, 0)) for v in share["var"]] + [float(v) for v in share["dmean"]] + [float(v) for v in share["dmean2"]]
	out += [math.log(v / loud["mean"] + 1e-3) for v in (loud["median"], loud["dmean"], loud["dmean2"], math.sqrt(max(loud["var"], 0)))]
	return out if len(out) == 28 and all(math.isfinite(v) for v in out) else None


def sharp_of(low):
	bark, onsets = low.get("lowlevel", {}).get("barkbands"), low.get("rhythm", {}).get("onset_rate")
	if not bark or not isinstance(onsets, (int, float)) or not all(isinstance(bark.get(k), list) and len(bark[k]) == BANDS for k in ("mean", "dmean2", "dvar2", "max")):
		return None
	total = sum(bark["mean"])
	if total < 1e-12:
		return None
	means = [math.log(v / total + 1e-12) for v in bark["mean"]]
	out = []
	for of in (bark["dmean2"], [math.sqrt(max(v, 0)) for v in bark["dvar2"]], bark["max"]):
		out += [math.log(v / total + 1e-12) - m for v, m in zip(of, means)]
	out.append(float(onsets))
	return out if all(math.isfinite(v) for v in out) else None


def main():
	mode = sys.argv[1] if sys.argv[1:2] in (["--bpm"], ["--more"], ["--strikes"], ["--sharp"]) else ""
	given = sys.argv[2:] if mode else sys.argv[1:]
	if len(given) != 2:
		sys.exit(__doc__)
	source, target = given
	kept = passed = 0
	record = {"--bpm": struct.Struct("<16sf"), "--more": struct.Struct("<16s4f"), "--strikes": struct.Struct("<16s28f"), "--sharp": struct.Struct("<16s82f")}.get(mode, struct.Struct("<16s%df" % (5 * BANDS)))
	read = {"--bpm": bpm_of, "--more": more_of, "--strikes": strikes_of, "--sharp": sharp_of}.get(mode, numbers_of)
	with bz2.open(source, "rb") as raw, tarfile.open(fileobj=raw, mode="r|") as archive, open(target, "wb") as out:
		for member in archive:
			if not member.isfile() or not member.name.endswith(".json"):
				continue
			name = member.name.rsplit("/", 1)[-1][: -len(".json")]
			try:
				recording = uuid.UUID(name.split("-", 5)[0] if len(name) < 36 else name[:36])
				numbers = read(json.load(archive.extractfile(member)))
			except (ValueError, KeyError, TypeError, json.JSONDecodeError):
				numbers = None
			if numbers is None:
				passed += 1
				continue
			out.write(record.pack(recording.bytes, *numbers))
			kept += 1
			if kept % 50000 == 0:
				print(f"{source}: {kept} recordings so far", flush=True)
	print(f"{source}: {kept} recordings written to {target}, {passed} passed over")


if __name__ == "__main__":
	main()
