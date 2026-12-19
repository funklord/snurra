#!/usr/bin/env python3
"""The genre's network, taught on the AcousticBrainz Genre dataset by what
its sources agree on (project.md #genre).

	genre_train.py DATA_DIR OUT.inc [--hidden 64] [--epochs 6] [--quick]

DATA_DIR holds the dataset's label files (*-train.tsv.bz2 and
*-validation.tsv.bz2 of discogs, lastfm, tagtraum) and features/*.bin from
genre_features.py. Each source's labels are put onto snurra's taxonomy
(src/genre.cpp, read for its names and aliases, spellings to letters only:
"deephouse" is "deep house"); a recording is taught the most particular
entry two sources agree on, or, where one source alone speaks, its entry
at half the weight; where they disagree, it is left out. The network is
year.cpp's shape -- the 135 numbers, each against its mean and spread,
one hidden layer -- with an output for every entry: a family is the sum
of its entries. Judged on the dataset's validation half, never taught on.
OUT.inc is for genre.cpp to include.
"""

import bz2
import glob
import math
import os
import re
import sys
import time

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
BANDS = 27
WIDTH = 5 * BANDS


def letters(text):
	return re.sub(r"[^a-z]", "", text.lower())


def taxonomy():
	"""The entries of src/genre.cpp: (family, name, aliases) each."""
	source = open(os.path.join(HERE, "..", "src", "genre.cpp")).read()
	entries = re.findall(r'\{ "([^"]+)", "([^"]+)", [^,]+, [^,]+, \w+, \w+, \d+, \d+, "([^"]*)", "(\w+)" \}', source)
	nodes = [(family, name, [a for a in aliases.split(";") if a]) for family, name, aliases, _ in entries]
	by = {}
	for i, (family, name, aliases) in enumerate(nodes):
		for word in [name] + aliases:
			by.setdefault(letters(word), i)
	family_of = []
	for family, name, _ in nodes:
		family_of.append(next(i for i, n in enumerate(nodes) if n[1] == family))
	return nodes, by, family_of


def entries_of(label, by):
	"""A dataset label's entries: its subgenre's, else its genre's; parts of
	"funk / soul" and "folk, world, & country" each."""
	found = set()
	for part in re.split(r"[/,&]", label.split("---")[-1]):
		if letters(part) in by:
			found.add(by[letters(part)])
	if not found and "---" in label:
		for part in re.split(r"[/,&]", label.split("---")[0]):
			if letters(part) in by:
				found.add(by[letters(part)])
	return found


def labels(data, split, by, family_of):
	"""recording id -> (entry, weight) by the sources' agreement."""
	votes = {}
	for source in ("discogs", "lastfm", "tagtraum"):
		path = os.path.join(data, f"acousticbrainz-mediaeval-{source}-{split}.tsv.bz2")
		with bz2.open(path, "rt") as f:
			next(f)
			for line in f:
				parts = line.rstrip("\n").split("\t")
				said = set()
				for label in parts[2:]:
					if label:
						said |= entries_of(label, by)
				if said:
					votes.setdefault(parts[0], []).append(said)
	out = {}
	for recording, said in votes.items():
		count = {}
		for one in said:
			# A subgenre speaks for its family too.
			for e in one | {family_of[e] for e in one}:
				count[e] = count.get(e, 0) + 1
		agreed = [e for e, n in count.items() if n >= 2]
		subs = [e for e in agreed if family_of[e] != e]
		fams = [e for e in agreed if family_of[e] == e]
		if len(subs) == 1:
			out[recording] = subs[0], 1.0
		elif len(fams) == 1:
			out[recording] = fams[0], 1.0
		elif len(said) == 1:
			subs = [e for e in said[0] if family_of[e] != e]
			fams = {family_of[e] for e in said[0]}
			if len(subs) == 1:
				out[recording] = subs[0], 0.5
			elif len(fams) == 1:
				out[recording] = fams.pop(), 0.5
	return out


def tempo_numbers(bpm):
	"""A tempo as the network takes it, as genre.cpp gives it: its octave's
	log against 120, and where it falls within an octave as a turn -- alike
	for a tempo read at half or twice."""
	octave = np.log2(np.asarray(bpm, dtype=np.float64) / 120)
	return np.stack([octave, np.sin(2 * np.pi * octave), np.cos(2 * np.pi * octave)], axis=-1).astype(np.float32)


MORE = ("replay gain", "dynamic complexity", "onset rate", "danceability")


def features(data, quick, tempo, more=()):
	files = sorted(glob.glob(os.path.join(data, "features", "*.bin")))
	if quick:
		files = files[:1]
	kind = np.dtype([("id", "u1", (16,)), ("x", "<f4", (WIDTH,))])
	parts = [np.fromfile(f, dtype=kind) for f in files]
	every = np.concatenate(parts) if parts else np.zeros(0, dtype=kind)
	import uuid
	ids = [uuid.UUID(bytes=r.tobytes()).hex for r in every["id"]]
	x = every["x"]
	if tempo:
		# A recording without a tempo is left out, rather than taught one.
		bpm_of = {}
		for f in files:
			for r in np.fromfile(f[: -len(".bin")] + ".bpm", dtype=np.dtype([("id", "u1", (16,)), ("bpm", "<f4")])):
				bpm_of[uuid.UUID(bytes=r["id"].tobytes()).hex] = float(r["bpm"])
		keep = np.array([i in bpm_of for i in ids])
		x = np.concatenate([x[keep], tempo_numbers([bpm_of[i] for i, k in zip(ids, keep) if k])], axis=1)
		ids = [i for i, k in zip(ids, keep) if k]
		print(f"{int(keep.sum())} of {len(keep)} with a tempo", flush=True)
	if more:
		# To try before snurra measures them (genre_features.py --more).
		more_of = {}
		for f in files:
			for r in np.fromfile(f[: -len(".bin")] + ".more", dtype=np.dtype([("id", "u1", (16,)), ("v", "<f4", (len(MORE),))])):
				more_of[uuid.UUID(bytes=r["id"].tobytes()).hex] = r["v"][list(more)]
		keep = np.array([i in more_of for i in ids])
		x = np.concatenate([x[keep], np.array([more_of[i] for i, k in zip(ids, keep) if k], dtype=np.float32)], axis=1)
		ids = [i for i, k in zip(ids, keep) if k]
		print(f"{int(keep.sum())} of {len(keep)} with the {', '.join(MORE[m] for m in more)}", flush=True)
	return x, {i: n for n, i in enumerate(ids)}


def main():
	import argparse
	parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument("data")
	parser.add_argument("target")
	parser.add_argument("--hidden", type=int, default=64)
	parser.add_argument("--epochs", type=int, default=6)
	parser.add_argument("--quick", action="store_true", help="the first feature file alone, a tenth of it kept back to judge by")
	parser.add_argument("--rare", type=float, default=0.5, help="each example weighed by one over its entry's count to this power: 0 as they come, 1 all entries alike")
	parser.add_argument("--tempo", action="store_true", help="the tempo too (features/*.bpm, genre_features.py --bpm)")
	parser.add_argument("--more", default="", help="numbers of genre_features.py --more to try too, by place: 0 ReplayGain, 1 dynamic complexity, 2 onset rate, 3 danceability")
	parser.add_argument("--collection", help="a collection's own tunes to judge by too: lines of a tag, a tab and the 135 numbers snurra heard"
	                                         " (the_heard_genres_of_files_named with $SNURRA_GENRE_DUMP)")
	given = parser.parse_args()
	data, target, hidden, epochs, quick = given.data, given.target, given.hidden, given.epochs, given.quick
	nodes, by, family_of = taxonomy()
	classes = len(nodes)
	print(f"{classes} entries in the taxonomy, {len(set(family_of))} families", flush=True)
	more = tuple(int(m) for m in given.more.split(",") if m)
	x, index = features(data, quick, given.tempo, more)
	width = x.shape[1]
	print(f"{len(index)} recordings' numbers", flush=True)
	sets = {}
	for split in ("train", "validation"):
		told = labels(data, split, by, family_of)
		rows, ys, ws = [], [], []
		for recording, (entry, weight) in told.items():
			i = index.get(recording.replace("-", ""))
			if i is not None:
				rows.append(i)
				ys.append(entry)
				ws.append(weight)
		sets[split] = (np.array(rows, dtype=np.int64), np.array(ys, dtype=np.int64), np.array(ws, dtype=np.float32))
		print(f"{split}: {len(told)} labelled by agreement, {len(rows)} of them with numbers", flush=True)
	if quick and len(sets["validation"][0]) == 0:
		# One archive alone: a tenth of its own taught kept back to judge by.
		rows, ys, ws = sets["train"]
		cut = len(rows) // 10
		sets["validation"] = (rows[:cut], ys[:cut], ws[:cut])
		sets["train"] = (rows[cut:], ys[cut:], ws[cut:])
	train_rows, train_y, train_w = sets["train"]
	# The rare weighed up: rock has some thirty times house's examples, and
	# taught as they come it would answer rock. By one over the square root
	# of an entry's count, the usual middle way between as they come and
	# all alike.
	counts = np.bincount(train_y, minlength=classes).astype(np.float32)
	train_w = train_w * np.maximum(counts[train_y], 1) ** -given.rare
	train_w = (train_w / train_w.mean()).astype(np.float32)
	mean = x[train_rows].mean(axis=0)
	scale = x[train_rows].std(axis=0) + 1e-6

	def scaled(rows):
		return np.clip((x[rows] - mean) / scale, -4, 4).astype(np.float32)

	rng = np.random.default_rng(1)
	w1 = (rng.standard_normal((hidden, width)) * math.sqrt(2 / width)).astype(np.float32)
	b1 = np.zeros(hidden, np.float32)
	w2 = (rng.standard_normal((classes, hidden)) * math.sqrt(1 / hidden)).astype(np.float32)
	b2 = np.zeros(classes, np.float32)
	params = [w1, b1, w2, b2]
	m = [np.zeros_like(p) for p in params]
	v = [np.zeros_like(p) for p in params]
	step = 0
	rate, batch = 1e-3, 1024
	for epoch in range(epochs):
		order = rng.permutation(len(train_rows))
		took = time.time()
		loss_sum = 0.0
		for start in range(0, len(order), batch):
			pick = order[start:start + batch]
			xb, yb, wb = scaled(train_rows[pick]), train_y[pick], train_w[pick]
			h = xb @ w1.T + b1
			a = np.maximum(h, 0)
			z = a @ w2.T + b2
			z -= z.max(axis=1, keepdims=True)
			p = np.exp(z)
			p /= p.sum(axis=1, keepdims=True)
			loss_sum += float(-(np.log(p[np.arange(len(yb)), yb] + 1e-9) * wb).sum())
			g = p
			g[np.arange(len(yb)), yb] -= 1
			g *= (wb / wb.sum())[:, None]
			grads = [None] * 4
			grads[2] = g.T @ a
			grads[3] = g.sum(axis=0)
			ga = (g @ w2) * (h > 0)
			grads[0] = ga.T @ xb
			grads[1] = ga.sum(axis=0)
			step += 1
			for k in range(4):
				m[k] = 0.9 * m[k] + 0.1 * grads[k]
				v[k] = 0.999 * v[k] + 0.001 * grads[k] * grads[k]
				params[k] -= rate * (m[k] / (1 - 0.9 ** step)) / (np.sqrt(v[k] / (1 - 0.999 ** step)) + 1e-8)
		print(f"epoch {epoch + 1}: loss {loss_sum / max(1, train_w.sum()):.3f}, {time.time() - took:.0f} s", flush=True)

	fam = np.array(family_of)
	families = sorted(set(family_of))

	def judge(what, numbers, ys):
		"""How often the family is right, and where it is sure."""
		z = np.maximum(np.clip((numbers - mean) / scale, -4, 4) @ w1.T + b1, 0) @ w2.T + b2
		z -= z.max(axis=1, keepdims=True)
		p = np.exp(z)
		p /= p.sum(axis=1, keepdims=True)
		fp = np.stack([p[:, fam == f].sum(axis=1) for f in families], axis=1)
		best = np.array(families)[fp.argmax(axis=1)]
		right = best == fam[ys]
		print(f"{what}: {len(ys)} recordings; the family right {100 * right.mean():.1f}%")
		sure = np.sort(fp, axis=1)
		margin = sure[:, -1] - sure[:, -2]
		for least in (0.2, 0.4, 0.6):
			named = margin >= least
			if named.any():
				print(f"  where the family stands {least} above the next: {100 * named.mean():.0f}% named, {100 * right[named].mean():.1f}% right")
		is_sub = fam[ys] != ys
		if is_sub.any():
			sub_right = p[is_sub].argmax(axis=1) == ys[is_sub]
			print(f"  subgenres given: {is_sub.sum()}, the entry right {100 * sub_right.mean():.1f}%")

	# Judged on what it was not taught.
	rows, ys, ws = sets["validation"]
	judge("validation", x[rows], ys)
	if given.collection:
		# A tag names its entry where all it names is of one family; the
		# tags are weak (project.md #genre), so this is agreement with them.
		numbers, ys = [], []
		# Lines of a tag, the tempo snurra's beats found (0 none) and the 135.
		for line in open(given.collection):
			fields = line.rstrip("\n").split("\t")
			if len(fields) != 3:
				continue
			found = entries_of(fields[0], by)
			if not found or len({family_of[e] for e in found}) > 1:
				continue
			values = [float(v) for v in fields[2].split()]
			if len(values) != WIDTH:
				continue
			if given.tempo:
				bpm = float(fields[1])
				values += list(tempo_numbers(bpm)) if 30 < bpm < 300 else list(mean[WIDTH:WIDTH + 3])
			values += list(mean[len(values):])   # what the collection has not, as the taught's mean
			numbers.append(values)
			ys.append(min(found))
		if ys:
			judge("collection", np.array(numbers), np.array(ys))
	if more:
		print(f"{target} not written: snurra does not measure the {', '.join(MORE[m] for m in more)} yet")
		return
	with open(target, "w") as out:
		out.write("/* The network genre.cpp asks, as taught (project.md #genre): made by\n * tool/genre_train.py, not written. */\n")
		out.write(f"constexpr int GENRE_BANDS = {BANDS}, GENRE_TEMPO = {int(given.tempo)}, GENRE_HIDDEN = {hidden}, GENRE_CLASSES = {classes};\n")
		out.write("constexpr const char *GENRE_NAMES[GENRE_CLASSES] = {\n" + ",\n".join(f'\t"{n[1]}"' for n in nodes) + "\n};\n")

		def array(name, values):
			out.write(f"constexpr float {name}[{len(values)}] = {{\n")
			for i in range(0, len(values), 12):
				out.write("\t" + ", ".join(f"{float(x):.4g}f" for x in values[i:i + 12]) + ",\n")
			out.write("};\n")

		array("GENRE_MEAN", mean)
		array("GENRE_SCALE", scale)
		array("GENRE_IN", w1.ravel())
		array("GENRE_IN_BIAS", b1)
		array("GENRE_OUT", w2.ravel())
		array("GENRE_OUT_BIAS", b2)
	print(f"written to {target}")


if __name__ == "__main__":
	main()
