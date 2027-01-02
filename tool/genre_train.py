#!/usr/bin/env python3
"""The genre's network, taught on the AcousticBrainz Genre dataset by what
its sources say of each recording (project.md #genre).

	genre_train.py DATA_DIR OUT.inc [--quick] [--store COPY.db --labels LABELS.jsonl]
	genre_train.py DATA_DIR src/genre_weights.inc --judge|--margins

DATA_DIR holds the dataset's label files (*-train.tsv.bz2 and
*-validation.tsv.bz2 of discogs, lastfm, tagtraum) and features/*.bin and
*.bpm, *.strikes and *.sharp from genre_features.py. Each source's labels
are put onto snurra's taxonomy (src/genre.cpp, read for its names, aliases
and wide kinds, spellings to letters only: "deephouse" is "deep house";
LABELS below for those that mean another thing there).

The network answers at three levels, each a sum of its outputs: the wide
kind ("Electronic"), a family of it, an entry of that. Each is taught what
is known of it: the wide kind and the family by the sources' votes, one
that says several split between them, one that speaks alone at half the
weight; the entry, within its family, where two sources agree on one or
one alone names it. A recording known only as "electronic" is taught as
that and no more.

What the strikes step hears (strikes.h) is held back from some as it is
taught, the numbers' mean in its place: all of it from NEITHER of them, as a
glance and what comes in live are asked, and what is struck on each beat
from NO_BEAT more, as a tune with no beat found is.

Teaching wants PyTorch, on the GPU where there is one (demucs' own Python
has it); judging a network only numpy.

Judged on the dataset's validation half, never taught on, against what the
sources agree on. The margins from which an answer is right as often as
WIDE_RIGHT and FAMILY_RIGHT ask are found there too, and go into OUT.inc
for genre.cpp with the weights.
"""

import argparse
import bz2
import collections
import copy
import glob
import json
import math
import os
import re
import sqlite3
import sys
import time
import uuid
import zlib

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
BANDS = 27
WIDTH = 5 * BANDS
TEMPO = 3
STRIKES = 28
SHARP = 82
NEITHER, NO_BEAT = 1 / 3, 0.1
# One said to be the first is often the second, by those who do not know it:
# where one of the dataset's sources says UK garage, another says house in
# 391 of 1145 (project.md #genre).
TAKEN_FOR, REALLY, MISTAKEN = "House", "UK Garage", 0.34


def letters(text):
	return re.sub(r"[^a-z]", "", text.lower())


SOURCES = ("discogs", "lastfm", "tagtraum")
# How often an answer has to be right to be given: each wide kind of its
# own accord, the families taken together -- House alone never is, among so
# much rock, and with a margin of its own would never be said. Asked for
# 0.85 of the families, a collection of dance music had more of them named
# and fewer of those right than before (project.md #genre).
WIDE_RIGHT, FAMILY_RIGHT = 0.9, 0.9

# A source's top genre as snurra's wide kind; one not here says none.
TOP = {
	"Electronic": "electronic trance techno drumnbass dubstep dance newage industrial chillout",
	"Rock": "rock metal postrock posthardcore gothic",
	"Pop": "pop jpopjrock",
	"Hip Hop": "hiphop",
	"Soul and Funk": "soul rnb funk funksoul gospel",
	"Folk and World": "country folk world celtic neofolk folkworldcountry",
	"Reggae": "reggae reggaeton",
	"Jazz": "jazz",
	"Blues": "blues",
	"Latin": "latin brazilian",
	"Classical": "classical",
	"Soundtrack": "soundtrack",
	"Spoken": "comedy spoken",
}

# Labels whose word is another genre's in a file's tag: Discogs' "hardcore"
# under rock is punk, not gabber, and 20,643 recordings were taught as that.
# None: it names no entry, only its top genre's wide kind.
LABELS = {
	"rock---hardcore": "Punk",
	"rock---lofi": "Indie Rock",
	"rock---industrial": "Rock",
	"rock---acoustic": "Rock",
	"rock---lounge": "Rock",
	"hiphop---rnbswing": "R&B",
	"hiphop---trap": "Trap Rap",
	"hiphop---bassmusic": "Hip Hop",
	"electronic---dub": None,
	"electronic---latin": None,
	"funksoul---psychedelic": None,
	"funksoul---rhythmblues": None,
	"dance": None,
	"dance---club": None,
	"dance---ambienttrance": "Trance",
	"soundtrack---orchestral": "Soundtrack",
	"anime": None,
	"anime---animeost": None,
	"comedy---comedyrock": None,
}


class taxonomy_read:
	"""The entries of src/genre.cpp, their families and wide kinds."""

	def __init__(self):
		source = open(os.path.join(HERE, "..", "src", "genre.cpp")).read()
		entries = re.findall(r'\{ "([^"]+)", "([^"]+)", [^,]+, [^,]+, \w+, \w+, \d+, \d+, "([^"]*)", "\w+" \}', source)
		self.names = [name for _, name, _ in entries]
		self.by = {}
		for i, (_, name, aliases) in enumerate(entries):
			for word in [name] + [a for a in aliases.split(";") if a]:
				self.by.setdefault(letters(word), i)
		self.family_of = np.array([self.names.index(family) for family, _, _ in entries])
		self.families = sorted(set(self.family_of.tolist()))
		kinds = source[source.index("WIDE_KINDS[]"):]
		wide_of = {family: wide for wide, family in re.findall(r'\{ "([^"]+)", "([^"]+)" \}', kinds[:kinds.index("};")])}
		wide = [wide_of.get(self.names[f], self.names[f]) for f in self.families]
		self.wides = list(dict.fromkeys(wide))
		# Each entry's place among the families, and among the wide kinds.
		self.family_at = np.array([self.families.index(f) for f in self.family_of])
		self.wide_at = np.array([self.wides.index(wide[k]) for k in self.family_at])
		self.top = {word: self.wides.index(w) for w, words in TOP.items() for word in words.split()}
		self.said = {}

	def label(self, text):
		"""A dataset label's entries, and its top genre's wide kind or -1."""
		if text not in self.said:
			key = "---".join(letters(part) for part in text.split("---"))
			if key in LABELS:
				found = {self.names.index(LABELS[key])} if LABELS[key] else set()
			else:
				found = entries_of(text, self.by)
				# "Folk, world, & country" alone is no one of them.
				if len({int(self.family_of[e]) for e in found}) > 1:
					found = set()
			self.said[text] = found, self.top.get(key.split("---")[0], -1)
		return self.said[text]

	def tag(self, text):
		"""A file's tag's entries, as snurra_genre_of_tag: the whole first
		("Drum & Bass" is one), then its parts."""
		if letters(text) in self.by:
			return {self.by[letters(text)]}
		return {self.by[letters(part)] for part in re.split(r"[/,;|]", text) if letters(part) in self.by}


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


def one_agreed(said):
	"""What two of these sets share, where it is one thing; else what a
	lone set says, where that is one; and whether two did."""
	count = {}
	for one in said:
		for e in one:
			count[e] = count.get(e, 0) + 1
	agreed = [e for e, n in count.items() if n >= 2]
	if len(agreed) == 1:
		return agreed[0], True
	if len(said) == 1 and len(said[0]) == 1:
		return next(iter(said[0])), False
	return -1, False


class labelled:
	"""A split's recordings with numbers: `row` in those, the sources' votes
	for a family and a wide kind, and what is agreed at each level."""

	def __init__(self, data, split, index, tax):
		said = {}
		for source in SOURCES:
			with bz2.open(os.path.join(data, f"acousticbrainz-mediaeval-{source}-{split}.tsv.bz2"), "rt") as f:
				next(f)
				for line in f:
					parts = line.rstrip("\n").split("\t")
					row = index.get(parts[0].replace("-", ""))
					if row is not None:
						said.setdefault(row, []).append([tax.label(label) for label in parts[2:] if label])
		n = len(said)
		self.row = np.fromiter(said, dtype=np.int64, count=n)
		self.families = np.zeros((n, len(tax.families)), np.float32)
		self.wides = np.zeros((n, len(tax.wides)), np.float32)
		self.family_votes, self.wide_votes = np.zeros(n, np.int8), np.zeros(n, np.int8)
		self.family, self.wide, self.entry = (np.full(n, -1, np.int64) for _ in range(3))
		self.entry_agreed = np.zeros(n, bool)
		for i, sources in enumerate(said.values()):
			entries = [e for e in (set().union(*(found for found, _ in one)) for one in sources) if e]
			families = [{int(tax.family_at[e]) for e in one} for one in entries]
			wides = [w for w in ({wide for _, wide in one if wide >= 0} for one in sources) if w]
			for votes, into in ((families, self.families), (wides, self.wides)):
				for one in votes:
					for k in one:
						into[i, k] += 1 / len(one) / len(votes)
			self.family_votes[i], self.wide_votes[i] = len(families), len(wides)
			self.family[i], _ = one_agreed(families)
			self.wide[i], _ = one_agreed(wides)
			subs = [one for one in ({e for e in one if tax.family_of[e] != e} for one in entries) if one]
			self.entry[i], self.entry_agreed[i] = one_agreed(subs)


def tempo_numbers(bpm):
	"""A tempo as the network takes it, as genre.cpp gives it: its octave's
	log against 120, and where it falls within an octave as a turn -- alike
	for a tempo read at half or twice."""
	octave = np.log2(np.asarray(bpm, dtype=np.float64) / 120)
	return np.stack([octave, np.sin(2 * np.pi * octave), np.cos(2 * np.pi * octave)], axis=-1).astype(np.float32)


def features(data, quick):
	"""Each recording's 135 numbers, its tempo's three, its strikes and how
	sharply it moves, and where it is. One without a tempo is left out, rather
	than taught one; one without strikes has none, not a number each."""
	files = sorted(glob.glob(os.path.join(data, "features", "*.bin")))
	if quick:
		files = files[:1] + files[-1:]
	kind = np.dtype([("id", "V16"), ("x", "<f4", (WIDTH,))])
	of_bpm = np.dtype([("id", "V16"), ("bpm", "<f4")])
	numbers, index = [], {}

	def beside(f, ending, width, ids):
		of = np.fromfile(f[: -len(".bin")] + ending, dtype=np.dtype([("id", "V16"), ("x", "<f4", (width,))]))
		row_of = {i.tobytes(): n for n, i in enumerate(of["id"])}
		at = np.array([row_of.get(i, -1) for i in ids])
		return np.where(at[:, None] >= 0, of["x"][at], np.nan).astype(np.float32)

	for f in files:
		every = np.fromfile(f, dtype=kind)
		bpm_of = {r["id"].tobytes(): float(r["bpm"]) for r in np.fromfile(f[: -len(".bin")] + ".bpm", dtype=of_bpm)}
		ids = [i.tobytes() for i in every["id"]]
		keep = np.array([i in bpm_of for i in ids])
		ids = [i for i in ids if i in bpm_of]
		numbers.append(np.concatenate([every["x"][keep], tempo_numbers([bpm_of[i] for i in ids]), beside(f, ".strikes", STRIKES, ids), beside(f, ".sharp", SHARP, ids)], axis=1))
		for i in ids:
			index[uuid.UUID(bytes=i).hex] = len(index)
	return np.concatenate(numbers), index


def softmax(z):
	p = np.exp(z - z.max(axis=1, keepdims=True))
	return p / p.sum(axis=1, keepdims=True)


class network:
	"""The numbers against their mean and spread, two hidden layers, an
	output for each entry."""

	def __init__(self, mean, scale, layers):
		self.mean, self.scale, self.layers = mean, scale, layers

	def scaled(self, x):
		"""Against the taught's; a number not known as its mean."""
		return np.nan_to_num(np.clip((x - self.mean) / self.scale, -4, 4)).astype(np.float32)

	def through(self, x):
		"""What each layer takes, and what the last one gives."""
		taken = [x]
		for k, (w, b) in enumerate(self.layers):
			x = x @ w.T + b
			if k + 1 < len(self.layers):
				x = np.maximum(x, 0)
			taken.append(x)
		return taken

	def says(self, x):
		return np.concatenate([softmax(self.through(self.scaled(x[i:i + 50000]))[-1]) for i in range(0, len(x), 50000)])


def rarer(target, weight, power):
	"""The weights with the rare weighed up, by one over how much there is
	of each to this power: rock has some twenty times house's examples."""
	much = np.maximum((target * weight[:, None]).sum(axis=0), 1)
	weight = weight * (target @ much ** -power)
	return (weight / weight[weight > 0].mean()).astype(np.float32)


def teach(x, told, tax, given):
	import torch
	on = "cuda" if torch.cuda.is_available() else "cpu"
	torch.manual_seed(given.seed)
	rng = np.random.default_rng(given.seed)
	classes = len(tax.names)
	in_family = np.zeros((len(tax.families), classes), np.float32)
	in_family[tax.family_at, np.arange(classes)] = 1
	in_wide = np.zeros((len(tax.wides), classes), np.float32)
	in_wide[tax.wide_at, np.arange(classes)] = 1
	# One that speaks alone at half the weight, and one that cannot make up
	# its mind by what its first choice has.
	sure = lambda votes, target: np.where(votes >= 2, 1, 0.5) * (votes > 0) * target.max(axis=1)
	family_weight = rarer(told.families, sure(told.family_votes, told.families), given.rare)
	wide_weight = rarer(told.wides, sure(told.wide_votes, told.wides), given.rare)
	entry_weight = np.where(told.entry >= 0, np.where(told.entry_agreed, 1, 0.5), 0).astype(np.float32)
	entry_weight /= entry_weight[entry_weight > 0].mean()
	if (times := getattr(told, "times", None)) is not None:
		family_weight, wide_weight, entry_weight = family_weight * times, wide_weight * times, entry_weight * times
	keep = np.flatnonzero((family_weight > 0) | (wide_weight > 0))
	some = x[np.sort(rng.permutation(told.row[keep])[:300000])]
	net = network(np.nanmean(some, axis=0), np.nanstd(some, axis=0) + 1e-6, [])
	taken_for, really = (tax.families.index(tax.names.index(name)) for name in (TAKEN_FOR, REALLY))
	put = lambda values: torch.from_numpy(np.ascontiguousarray(values)).to(on)
	taught = put(net.scaled(x[told.row[keep]]))
	families, family_weight, wides, wide_weight, entries, entry_weight = (put(v[keep]) for v in (told.families, family_weight, told.wides, wide_weight, told.entry, entry_weight))
	in_family, in_wide, family_at = put(in_family), put(in_wide), put(tax.family_at)
	print(f"{len(keep)} taught, on {on}", flush=True)
	sizes = [x.shape[1], given.hidden, given.second, classes]
	layers = []
	for k in range(3):
		spread = math.sqrt((2 if k < 2 else 1) / sizes[k])
		layers.append([(torch.randn(sizes[k + 1], sizes[k], device=on) * spread).requires_grad_(), torch.zeros(sizes[k + 1], device=on, requires_grad=True)])
	batch, step = 1024, 0
	steps = given.epochs * math.ceil(len(keep) / batch)
	taker = torch.optim.Adam([p for layer in layers for p in layer])
	for epoch in range(given.epochs):
		order = torch.randperm(len(keep), device=on)
		took = time.time()
		for start in range(0, len(keep), batch):
			at = order[start:start + batch]
			z = taught[at]
			held = torch.rand(len(at), device=on)
			z[held < NEITHER + NO_BEAT, WIDTH + TEMPO:WIDTH + TEMPO + STRIKES] = 0
			z[held < NEITHER, WIDTH + TEMPO + STRIKES:] = 0
			for k, (w, b) in enumerate(layers):
				z = z @ w.T + b
				if k + 1 < len(layers):
					z = torch.relu(z)
			log_p = torch.log_softmax(z, 1)
			p = log_p.exp()
			family = p @ in_family.T
			# What a source would say of it, which is not what it is: a tune
			# that is garage is called house so often, so that "house" is
			# little evidence against garage, and "garage" all there is for it.
			said = family.clone()
			said[:, taken_for] += given.mistaken * family[:, really]
			said, family = said.clamp_min(1e-9).log(), family.clamp_min(1e-9).log()
			wide = (p @ in_wide.T).clamp_min(1e-9).log()
			# How unlikely what was said is at each level: the family and the
			# wide kind by all their outputs, the entry within its family.
			loss = -(families[at] * said).sum(1) * family_weight[at] - 0.3 * (wides[at] * wide).sum(1) * wide_weight[at]
			e = entries[at].clamp_min(0)
			loss = loss - 0.3 * (log_p.gather(1, e[:, None]) - family.gather(1, family_at[e][:, None]))[:, 0] * entry_weight[at]
			step += 1
			for group in taker.param_groups:
				group["lr"] = 0.5e-3 * (1 + math.cos(math.pi * step / steps))
			taker.zero_grad()
			loss.mean().backward()
			taker.step()
		print(f"pass {epoch + 1}: {time.time() - took:.0f} s", flush=True)
	net.layers = [[p.detach().cpu().numpy() for p in layer] for layer in layers]
	return net


def summed(p, at):
	"""The entries' probabilities summed to the level `at` places them in."""
	out = np.zeros((len(p), int(at.max()) + 1), np.float32)
	for e, k in enumerate(at):
		out[:, k] += p[:, e]
	return out


def answers(p):
	"""Each one's likeliest, and by how much over the next."""
	two = np.sort(p, axis=1)[:, -2:]
	return p.argmax(axis=1), two[:, 1] - two[:, 0]


def margin_for(margin, right, least_right, fewest=40):
	"""The least margin from which `least_right` of the answers are right;
	9, never, where there is none with `fewest` answers to tell by."""
	order = np.argsort(-margin)
	of = np.cumsum(right[order]) / np.arange(1, len(order) + 1)
	good = np.flatnonzero((of >= least_right) & (np.arange(1, len(order) + 1) >= fewest))
	return float(margin[order[good[-1]]]) if len(good) else 9.0


def margins(p, truth, least_right, each):
	"""That margin for every answer there is: its own, or one for all."""
	best, margin = answers(p)
	right = best == truth
	if not each:
		return np.full(p.shape[1], margin_for(margin, right, least_right))
	return np.array([margin_for(margin[best == k], right[best == k], least_right) for k in range(p.shape[1])])


def judge(what, p, truth, given_from=None, names=None):
	"""How often it is right: made to answer, the mean of each truth's own,
	and what it names of its own accord from the margins given."""
	best, margin = answers(p)
	right = best == truth
	each = [right[truth == k].mean() for k in range(p.shape[1]) if (truth == k).sum() >= 50]
	line = f"{what}: {len(truth)}; made to answer {100 * right.mean():.1f}% right, their mean {100 * np.mean(each):.1f}%"
	at = margin_for(margin, right, 0.9)
	line += f"; 90% right from {at:.2f} over the next, {100 * (margin >= at).mean():.1f}% of them"
	if given_from is not None:
		named = margin >= given_from[best]
		line += f"; named by its margins {100 * named.mean():.1f}%, {100 * right[named].mean():.1f}% right"
	print(line, flush=True)
	if names:
		for k in range(p.shape[1]):
			mine = (margin >= given_from[k]) & (best == k)
			said = f"named {mine.sum()}, {100 * right[mine].mean():.0f}% right" if mine.any() else "never named"
			print(f"  {names[k]}: {(truth == k).sum()}, {said}")


def most(shares):
	"""The one that has over half of what is said, or -1."""
	return int(shares.argmax()) if shares.sum() > 0 and shares.max() > shares.sum() / 2 else -1


class collection:
	"""A collection's own tunes: their numbers from what its scans kept, and
	what Discogs says of them (genre_discogs.py), by a part found. Never the
	files' tags: the holder's are no measure of anything (project.md
	#genre). As `labelled` has the dataset's, one source alone."""

	def __init__(self, store, labels, tax):
		said = {}
		with open(labels) as f:
			for line in f:
				one = json.loads(line)
				said[one["path"]] = one
		self.x, self.path, rows = [], [], []
		for path, data in sqlite3.connect(store).execute("SELECT path, data FROM scans ORDER BY path"):
			kept = json.loads(data)
			bands = kept.get("year", {}).get("value", {}).get("bands", [])
			if len(bands) != WIDTH or path not in said:
				continue
			bpm = kept.get("beats", {}).get("value", {}).get("bpm") or 0
			step = kept.get("strikes", {}).get("value", {})
			beside = [step.get(what, []) for what in ("strikes", "sharp")]
			beside = [of if len(of) == width else np.full(width, np.nan) for of, width in zip(beside, (STRIKES, SHARP))]
			self.x.append(np.concatenate([bands, tempo_numbers(bpm) if 30 < bpm < 300 else np.full(TEMPO, np.nan), *beside]))
			self.path.append(path)
			rows.append(said[path])
		if not rows:
			sys.exit(f"no tune of {labels} has its numbers in {store}")
		self.x = np.array(self.x, np.float32)
		n = len(rows)
		self.by = np.array([one["by"] for one in rows])
		# One artist's tunes are all taught or all judged by.
		self.part = np.array([zlib.crc32(one["artist"].encode()) for one in rows])
		self.families, self.wides = np.zeros((n, len(tax.families)), np.float32), np.zeros((n, len(tax.wides)), np.float32)
		self.entry = np.full(n, -1, np.int64)
		for i, one in enumerate(rows):
			entries = collections.Counter()
			for label, share in one["styles"].items():
				found = tax.label(label)[0]
				for e in found:
					entries[e] += share / len(found)
					self.families[i, tax.family_at[e]] += share / len(found)
			# Garage where a fifth says so, as genre_discogs.py has it: the
			# house beside it is not half of what it is.
			if one.get("family") == REALLY:
				house, garage = (tax.families.index(tax.names.index(name)) for name in (TAKEN_FOR, REALLY))
				self.families[i, garage] += self.families[i, house]
				self.families[i, house] = 0
			for genre, share in one["genres"].items():
				if (wide := tax.label(genre)[1]) >= 0:
					self.wides[i, wide] += share
			subs = {e: share for e, share in entries.items() if tax.family_of[e] != e}
			if subs and max(subs.values()) > sum(entries.values()) / 2:
				self.entry[i] = max(subs, key=subs.get)
		self.family, self.wide = (np.array([most(one) for one in of]) for of in (self.families, self.wides))
		for of in (self.families, self.wides):
			of /= np.maximum(of.sum(axis=1, keepdims=True), 1e-9)

	def judge_pair(self, p, tax, family_from):
		"""House and garage, which house's own word does not tell apart: how
		much of the garage is found, and how much called house is named it."""
		family = summed(p, tax.family_at)
		house, garage = (tax.families.index(tax.names.index(name)) for name in (TAKEN_FOR, REALLY))
		best, margin = answers(family)
		named = margin >= family_from[0]
		either = family.copy()
		either[:, house] += either[:, garage]
		either[:, garage] = 0
		both, apart = answers(either)
		pair = ~named & (both == house) & (apart >= family_from[0])
		for name, k in ((TAKEN_FOR, house), (REALLY, garage)):
			of = (self.by == "own") & (self.family == k)
			if of.sum():
				print(f"  said to be {name}: {of.sum()}; made to answer {(best[of] == garage).sum()} garage, {(best[of] == house).sum()} house;"
				      f" named garage {(named & (best == garage))[of].sum()}, house {(named & (best == house))[of].sum()}, one of the two {pair[of].sum()}")
		of = pair & (self.by == "own") & (self.family >= 0)
		if of.sum():
			print(f"  named one of the two: {of.sum()}, {100 * np.isin(self.family[of], (house, garage)).mean():.0f}% right")

	def judge(self, p, tax, wide_from, family_from, names=True):
		for by in ("own", "other", "compiled"):
			w, f = (self.by == by) & (self.wide >= 0), (self.by == by) & (self.family >= 0)
			if w.sum() >= 50:
				judge(f"the collection's wide kinds ({by})", summed(p, tax.wide_at)[w], self.wide[w], wide_from)
			if f.sum() >= 50:
				judge(f"the collection's families ({by})", summed(p, tax.family_at)[f], self.family[f], family_from, [tax.names[i] for i in tax.families] if by == "own" and names else None)


def with_collection(x, told, own, which, weight):
	"""The dataset's with those of the collection's tunes behind it, each
	counted `weight` times as one that a source alone speaks of is."""
	both = copy.copy(told)
	n = len(which)
	both.row = np.concatenate([told.row, len(x) + np.arange(n)])
	both.families, both.wides = np.concatenate([told.families, own.families[which]]), np.concatenate([told.wides, own.wides[which]])
	both.family_votes = np.concatenate([told.family_votes, (own.families[which].sum(axis=1) > 0).astype(np.int8)])
	both.wide_votes = np.concatenate([told.wide_votes, (own.wides[which].sum(axis=1) > 0).astype(np.int8)])
	both.entry, both.entry_agreed = np.concatenate([told.entry, own.entry[which]]), np.concatenate([told.entry_agreed, np.zeros(n, bool)])
	both.times = np.concatenate([np.ones(len(told.row), np.float32), np.full(n, weight, np.float32)])
	return np.concatenate([x, own.x[which]]), both


def write(target, net, tax, wide_from, family_from):
	(first, second, last) = net.layers
	with open(target, "w") as out:
		out.write("/* The network genre.cpp asks, as taught (project.md #genre): made by\n * tool/genre_train.py, not written. */\n")
		out.write(f"constexpr int GENRE_BANDS = {BANDS}, GENRE_TEMPO = {TEMPO}, GENRE_STRIKES = {STRIKES}, GENRE_SHARP = {SHARP}, GENRE_HIDDEN = {len(first[1])}, GENRE_SECOND = {len(second[1])}, GENRE_CLASSES = {len(tax.names)};\n")
		out.write("constexpr const char *GENRE_NAMES[GENRE_CLASSES] = {\n" + ",\n".join(f'\t"{n}"' for n in tax.names) + "\n};\n")
		out.write("/* From how much over the next each is named; 9 never. */\n")
		out.write("struct genre_margin {\n\tconst char *name;\n\tdouble from;\n};\n")
		out.write("constexpr genre_margin GENRE_WIDE_FROM[] = {\n" + "".join(f'\t{{ "{n}", {m:.3f} }},\n' for n, m in zip(tax.wides, wide_from)) + "};\n")
		out.write(f"constexpr double GENRE_FAMILY_FROM = {family_from[0]:.3f};\n")

		def array(name, values):
			out.write(f"constexpr float {name}[{len(values)}] = {{\n")
			for i in range(0, len(values), 12):
				out.write("\t" + ",".join(f"{float(x):.3g}f" if "." in f"{float(x):.3g}" or "e" in f"{float(x):.3g}" else f"{float(x):.3g}.f" for x in values[i:i + 12]) + ",\n")
			out.write("};\n")

		array("GENRE_MEAN", net.mean)
		array("GENRE_SCALE", net.scale)
		for name, (weights, bias) in (("GENRE_IN", first), ("GENRE_MID", second), ("GENRE_OUT", last)):
			array(name, weights.ravel())
			array(name + "_BIAS", bias)
	print(f"written to {target}")


def read(target, tax):
	"""A network as written, to judge it as snurra has it."""
	text = open(target).read()
	of = {name: np.array([float(v.rstrip("f")) for v in body.replace("\n", " ").split(",") if v.strip()], np.float32)
	      for name, body in re.findall(r"constexpr float (\w+)\[\d+\] = \{(.*?)\};", text, re.S)}
	layers = [[of[n].reshape(len(of[n + "_BIAS"]), -1), of[n + "_BIAS"]] for n in ("GENRE_IN", "GENRE_MID", "GENRE_OUT") if n in of]
	return network(of["GENRE_MEAN"], of["GENRE_SCALE"], layers)


def main():
	parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument("data")
	parser.add_argument("target")
	parser.add_argument("--hidden", type=int, default=512)
	parser.add_argument("--second", type=int, default=64)
	parser.add_argument("--epochs", type=int, default=10)
	parser.add_argument("--seed", type=int, default=1)
	parser.add_argument("--rare", type=float, default=0.5, help="each example weighed by one over how many there are of its kind to this power: 0 as they come, 1 all alike")
	parser.add_argument("--quick", action="store_true", help="the first and last feature files alone, to see that it runs")
	parser.add_argument("--judge", action="store_true", help="teach nothing: judge the network OUT.inc holds")
	parser.add_argument("--margins", action="store_true", help="as --judge, and the margins found written into OUT.inc")
	parser.add_argument("--store", help="a collection to judge by too: a COPY of its snurra.db (with its -wal), whose scans keep the numbers heard")
	parser.add_argument("--labels", help="what genre_discogs.py found of that collection: what --store is judged by")
	parser.add_argument("--own", type=float, default=0, help="teach on that collection's tunes too, those found on their artist's own releases, each counted so many times")
	parser.add_argument("--fold", type=lambda text: tuple(int(k) for k in text.split("/")), help="K/N: leave every Nth artist of the collection out, and judge by those alone")
	parser.add_argument("--mistaken", type=float, default=MISTAKEN, help="how often what is garage is called house: 0 takes \"house\" at its word")
	given = parser.parse_args()
	if given.store and not given.labels:
		parser.error("--store is judged by --labels")
	tax = taxonomy_read()
	print(f"{len(tax.names)} entries in the taxonomy, {len(tax.families)} families, {len(tax.wides)} wide kinds", flush=True)
	x, index = features(given.data, given.quick)
	print(f"{len(index)} recordings' numbers", flush=True)
	held = labelled(given.data, "validation", index, tax)
	own = collection(given.store, given.labels, tax) if given.store else None
	if given.judge or given.margins:
		net = read(given.target, tax)
	else:
		told = labelled(given.data, "train", index, tax)
		usable = np.flatnonzero(own.by == "own") if own and given.own else np.array([], int)
		if given.fold:
			at, of = given.fold
			usable = usable[own.part[usable] % of != at]
		print(f"{len(usable)} of the collection's tunes taught", flush=True)
		net = teach(*(with_collection(x, told, own, usable, given.own) if len(usable) else (x, told)), tax, given)
	p = net.says(x[held.row])
	family, wide = summed(p, tax.family_at), summed(p, tax.wide_at)
	f, w = held.family >= 0, held.wide >= 0
	# Found on the one half of what is held back and judged on the other,
	# then on all of it for snurra.
	half = np.random.default_rng(5).random(len(p)) < 0.5
	for what, q, known, truth, least_right, each, names in (("wide kind", wide, w, held.wide, WIDE_RIGHT, True, tax.wides), ("family", family, f, held.family, FAMILY_RIGHT, False, [tax.names[i] for i in tax.families])):
		a, b = known & half, known & ~half
		judge(what, q[b], truth[b], margins(q[a], truth[a], least_right, each), names)
	electronic = f & (tax.wide_at[np.array(tax.families)[held.family]] == tax.wides.index("Electronic"))
	judge("electronic families", family[electronic], held.family[electronic])
	s = held.entry >= 0
	e = held.entry[s]
	inside = np.where(tax.family_at[None, :] == tax.family_at[e][:, None], p[s], 0)
	print(f"subgenres: {len(e)}; right within their family {100 * (inside.argmax(axis=1) == e).mean():.1f}%")
	wide_from, family_from = margins(wide[w], held.wide[w], WIDE_RIGHT, True), margins(family[f], held.family[f], FAMILY_RIGHT, False)
	if own:
		p = net.says(own.x)
		if given.fold:
			apart = own.part % given.fold[1] == given.fold[0]
			own.by = np.where(apart, own.by, "taught")
			np.savez(given.target + ".fold.npz", path=np.array(own.path)[apart], p=p[apart], family=own.family[apart], wide=own.wide[apart], entry=own.entry[apart], by=own.by[apart])
		own.judge(p, tax, wide_from, family_from)
		own.judge_pair(p, tax, family_from)
	if not given.judge:
		write(given.target, net, tax, wide_from, family_from)


if __name__ == "__main__":
	main()
