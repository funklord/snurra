#!/usr/bin/env python3
"""The network of the year a tune sounds like, taught on a collection's own
tunes by when Discogs first has them out (project.md #sounds-like).

	year_train.py COPY.db LABELS.jsonl src/year_weights.inc [--folds N | --judge]

COPY.db is a copy of the collection's snurra.db, whose scans keep the
numbers the year is told by, and LABELS.jsonl what genre_discogs.py found
of it: of each tune on its artist's own release, the first year that very
version came out. The files' own tags are not looked at.

It goes on from the network src/year_weights.inc holds, which the first
time was one taught on 100,000 recordings of AcousticBrainz. So it is not
to be run over its own output: give --from a file with that first network
(git show e963ed6:src/year_weights.inc).

--folds N teaches N times, each with every Nth artist left out, and judges
by those left out; nothing is written. --judge judges the network as it
stands. Teaching wants PyTorch; a minute or two on a graphics card.
"""

import argparse
import json
import re
import sqlite3
import sys
import zlib

import numpy as np

BANDS, HIDDEN, CLASSES, FIRST_YEAR = 27, 32, 13, 1957.5
WIDTH = 5 * BANDS
MIDDLE = FIRST_YEAR + 5 * np.arange(CLASSES)
BLUR = 4.0         # years a date is smeared by over the classes
NAMES = ("MEAN", "SCALE", "IN", "IN_BIAS", "OUT", "OUT_BIAS")


def read(path):
	with open(path) as f:
		text = f.read()
	found = {name: np.array([float(v.rstrip("f")) for v in body.replace("\n", " ").split(",") if v.strip()], np.float32)
	         for name, body in re.findall(r"constexpr float (\w+)\[[^\]]*\] = \{(.*?)\};", text, re.S)}
	net = [found[name] for name in NAMES]
	net[2], net[4] = net[2].reshape(HIDDEN, WIDTH), net[4].reshape(CLASSES, HIDDEN)
	return net


def write(path, net):
	with open(path, "w") as out:
		out.write("/* The network year.cpp asks, as taught (project.md #sounds-like): made by\n * tool/year_train.py, not written. */\n")
		out.write(f"constexpr int BANDS = {BANDS}, HIDDEN = {HIDDEN}, CLASSES = {CLASSES};\n")
		out.write(f"constexpr double FIRST_YEAR = {FIRST_YEAR};   /* the first class's middle, five years to the next */\n")
		for name, values in zip(NAMES, net):
			values = values.ravel()
			said = [f"{float(v):.4g}" for v in values]
			said = [(v if "." in v or "e" in v else v + ".") + "f" for v in said]
			out.write(f"constexpr float {name}[{len(said)}] = {{\n")
			for i in range(0, len(said), 16):
				out.write("\t" + ", ".join(said[i:i + 16]) + ",\n")
			out.write("};\n")


def scaled(x, net):
	return np.clip((x - net[0]) / net[1], -4, 4)


def says(x, net):
	"""As snurra_year_of: the year, the classes' middles by their shares."""
	v = np.maximum(scaled(x, net) @ net[2].T + net[3], 0) @ net[4].T + net[5]
	p = np.exp(v - v.max(axis=1, keepdims=True))
	return p / p.sum(axis=1, keepdims=True) @ MIDDLE


def collection(store, labels):
	with open(labels) as f:
		said = {one["path"]: one for one in map(json.loads, f) if one["by"] == "own" and one.get("year")}
	x, year, part = [], [], []
	for path, data in sqlite3.connect(f"file:{store}?mode=ro", uri=True).execute("SELECT path, data FROM scans ORDER BY path"):
		bands = json.loads(data).get("year", {}).get("value", {}).get("bands", []) if path in said else []
		if len(bands) == WIDTH:
			x.append(bands)
			year.append(said[path]["year"])
			part.append(zlib.crc32(said[path]["artist"].encode()))
	if not x:
		sys.exit(f"no tune of {labels} has its numbers in {store}")
	return np.array(x, np.float32), np.array(year, np.float32), np.array(part)


def judge(what, year, said):
	off = np.abs(year - said)
	decades = [(d, off[(year >= d) & (year < d + 10)]) for d in range(1950, 2030, 10)]
	decades = [(d, np.median(its)) for d, its in decades if len(its) >= 20]
	print(f"{what}: {len(year)} tunes, correlation {np.corrcoef(year, said)[0, 1]:.3f}, half within {np.median(off):.1f} years, {100 * (off <= 5).mean():.0f}% within 5; "
	      f"the decades evened {np.mean([m for _, m in decades]):.1f}: " + ", ".join(f"{d}s {m:.1f}" for d, m in decades), flush=True)


def teach(x, year, start, given):
	"""`start` taught on. A decade with few tunes counts for more, by the
	square root, and the numbers are shaken a little and some left out, or a
	few thousand tunes are learnt by heart."""
	import torch
	import torch.nn.functional as F
	torch.manual_seed(given.seed)
	torch.set_num_threads(2)
	on = "cuda" if torch.cuda.is_available() else "cpu"
	heard = torch.tensor(scaled(x, start), dtype=torch.float32, device=on)
	target = np.exp(-0.5 * ((MIDDLE[None] - year[:, None]) / BLUR) ** 2)
	target = torch.tensor(target / target.sum(axis=1, keepdims=True), dtype=torch.float32, device=on)
	of = np.clip((year - FIRST_YEAR + 2.5) // 5, 0, CLASSES - 1).astype(int)
	many = np.bincount(of, minlength=CLASSES)
	weight = (many + 5.0) ** -0.5
	weight = torch.tensor((weight * many.sum() / (weight * many).sum())[of], dtype=torch.float32, device=on)
	net = [torch.nn.Parameter(torch.tensor(v, device=on)) for v in start[2:]]
	first = [p.detach().clone() for p in net]
	rule = torch.optim.Adam(net, lr=given.rate)
	for _ in range(given.steps):
		b = torch.randint(len(heard), (256,), device=on)
		v = F.dropout(torch.relu(F.linear(heard[b] + 0.1 * torch.randn(256, WIDTH, device=on), net[0], net[1])), given.left_out)
		loss = -(target[b] * F.log_softmax(F.linear(v, net[2], net[3]), 1)).sum(1).mul(weight[b]).mean()
		loss = loss + given.hold * sum(((p - q) ** 2).sum() for p, q in zip(net, first))
		rule.zero_grad()
		loss.backward()
		rule.step()
	return start[:2] + [p.detach().cpu().numpy() for p in net]


def main():
	parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument("store")
	parser.add_argument("labels")
	parser.add_argument("target")
	parser.add_argument("--from", dest="start", help="the network to go on from, TARGET's where not given")
	parser.add_argument("--folds", type=int, default=0)
	parser.add_argument("--judge", action="store_true")
	parser.add_argument("--steps", type=int, default=1500)
	parser.add_argument("--rate", type=float, default=1e-3)
	parser.add_argument("--hold", type=float, default=1e-3, help="how hard it is held to where it began")
	parser.add_argument("--left-out", type=float, default=0.2)
	parser.add_argument("--seed", type=int, default=1)
	given = parser.parse_args()
	x, year, part = collection(given.store, given.labels)
	start = read(given.start or given.target)
	judge("before", year, says(x, start))
	if given.judge:
		return
	if given.folds:
		said = np.zeros(len(year))
		for k in range(given.folds):
			apart = part % given.folds == k
			said[apart] = says(x[apart], teach(x[~apart], year[~apart], start, given))
		judge(f"taught, by artists left out ({given.folds} folds)", year, said)
		return
	net = teach(x, year, start, given)
	judge("taught, by the very tunes it was taught on", year, says(x, net))
	write(given.target, net)
	print(f"written to {given.target}")


if __name__ == "__main__":
	main()
