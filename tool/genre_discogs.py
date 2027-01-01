#!/usr/bin/env python3
"""What Discogs says of a collection's own tunes (project.md #genre).

	genre_discogs.py read RELEASES.xml.gz OUT_DIR [--workers N]
	genre_discogs.py match OUT_DIR COPY.db LABELS.jsonl

Discogs gives its whole database away each month (CC0,
https://data.discogs.com/), so a collection is looked up here and no name
of a tune goes out. `read` takes what is needed of each release and ends
with the file: who made it, its title and year, whether it is a
compilation or mixed by a DJ, its genres and styles, its tracks with who
made and who remixed each. OUT_DIR gets a part-N.jsonl.gz to each worker,
a line a release, and `read.json` with how many, written last.

`match` finds the collection's tunes among those, by artist and title and
which version it is, and writes a line a tune found: where from, and what
share of it each genre and style has. A tune's own genre tag is not looked
at. Its artist and title are read both from its tags and from its file's
name and folders, each way of reading them tried; one that is wrong finds
nothing, as the artist and the title have to be right together. COPY.db is
a copy of the collection's snurra.db.

Discogs says it of a release and not of a track. So each work's pressings
count once, by its master, and the best there is of these is taken:
"own", the version in question on a release of its artist's; "other",
another version of it on one; "compiled", on a compilation, whose genres
are those of all that is on it.
"""

import argparse
import collections
import glob
import gzip
import json
import multiprocessing
import os
import re
import sqlite3
import sys
import time
import unicodedata
import xml.etree.ElementTree as ElementTree

CHUNK = 16 << 20
END = b"</release>"


def names(element):
	"""The artists under it: each name, and as it stands on the sleeve."""
	found = []
	for one in element if element is not None else ():
		for what in ("name", "anv"):
			said = (one.findtext(what) or "").strip()
			# "Kojak (2)" is the second of that name.
			said = re.sub(r"\s\(\d+\)$", "", said)
			if said and said not in found:
				found.append(said)
	return found


def remixers(element):
	return names([one for one in element if "remix" in (one.findtext("role") or "").lower()]) if element is not None else []


def tracks_of(tracklist):
	"""Its tracks; those of a medley or a two-part side beside their heading."""
	for one in tracklist if tracklist is not None else ():
		if one.tag != "track":
			continue
		title = (one.findtext("title") or "").strip()
		below = one.find("sub_tracks")
		if title and (one.findtext("position") or below is not None):
			yield [title, (one.findtext("duration") or "").strip(), names(one.find("artists")), remixers(one.find("extraartists"))]
		if below is not None:
			yield from tracks_of(below)


def release_of(element):
	descriptions = {d.text for f in element.iterfind("formats/format") for d in f.iterfind("descriptions/description")}
	year = re.match(r"\d{4}", element.findtext("released") or "")
	return {
		"id": int(element.get("id")),
		"master": int(element.findtext("master_id") or 0),
		"year": int(year.group()) if year else 0,
		"title": (element.findtext("title") or "").strip(),
		"artists": names(element.find("artists")),
		"kinds": sorted(descriptions & {"Compilation", "Mixed", "Partially Mixed", "Sampler", "Unofficial Release"}),
		"genres": [g.text for g in element.iterfind("genres/genre")],
		"styles": [s.text for s in element.iterfind("styles/style")],
		"tracks": list(tracks_of(element.find("tracklist"))),
	}


def work(number, queue, out, done):
	many = bad = 0
	with gzip.open(os.path.join(out, f"part-{number}.jsonl.gz"), "wt", compresslevel=3, encoding="utf-8") as f:
		while (chunk := queue.get()) is not None:
			for text in chunk.split(END):
				at = text.find(b"<release ")
				if at < 0:
					continue
				try:
					one = release_of(ElementTree.fromstring(text[at:] + END))
				except ElementTree.ParseError as e:
					bad += 1
					if bad < 5:
						print(f"a release that does not read: {e}: {text[at:at + 80]!r}", file=sys.stderr, flush=True)
					continue
				f.write(json.dumps(one, ensure_ascii=False, separators=(",", ":")) + "\n")
				many += 1
	done.put((many, bad))


def read(given):
	os.makedirs(given.out, exist_ok=True)
	queue, done = multiprocessing.Queue(given.workers * 2), multiprocessing.Queue()
	workers = [multiprocessing.Process(target=work, args=(k, queue, given.out, done), daemon=True) for k in range(given.workers)]
	for one in workers:
		one.start()
	began, size, rest, said = time.time(), 0, b"", 0
	with gzip.open(given.releases, "rb") as f:
		while block := f.read(CHUNK):
			size += len(block)
			block = rest + block
			cut = block.rfind(END)
			cut = cut + len(END) if cut >= 0 else 0
			rest = block[cut:]
			if cut:
				queue.put(block[:cut])
			if not all(one.is_alive() for one in workers):
				sys.exit("a worker ended early")
			if size >> 32 > said:
				said = size >> 32
				print(f"{size / 1e9:.0f} GB of XML in {time.time() - began:.0f} s", flush=True)
	for _ in workers:
		queue.put(None)
	counts = [done.get() for _ in workers]
	for one in workers:
		one.join()
	told = {"from": os.path.basename(given.releases), "releases": sum(n for n, _ in counts), "unread": sum(n for _, n in counts), "xml_bytes": size}
	with open(os.path.join(given.out, "read.json"), "w") as f:
		json.dump(told, f)
	print(told, f"{time.time() - began:.0f} s")
	if told["unread"] * 1000 > told["releases"]:
		sys.exit("more than one in a thousand did not read")


VERSIONS = frozenset("mix remix rmx edit dub rework bootleg version vip acapella acappella instrumental mixed remaster remastered live karaoke cover refix mashup flip original extended remode".split())
# Said of a version that is still the same song: how long, off what.
PLAIN = frozenset("mix mixed edit version original radio extended full length album single remaster remastered club main long short inch in the a video digital vs feat ft 7 10 12".split())
IDLE = frozenset("official video audio music hq hd 4k lyrics lyric visualizer visualiser full free download explicit".split())
LEAVE = str.maketrans({"\u00f8": "o", "\u00e6": "ae", "\u0153": "oe", "\u0142": "l", "\u0111": "d", "\u00f0": "d", "\u0131": "i", "'": "", "\u2019": "", "\u2018": "", "`": "", "\u00b4": ""})
SIGNS = re.compile(r"[\W_]+")
GUEST = re.compile(r"\b(?:feat|ft|featuring)\b.*", re.I)
SEVERAL = re.compile(r"\s*(?:,|;|/|&|\+|\b(?:and|feat|ft|featuring|vs|versus|with|pres|presents|x)\b\.?)\s*", re.I)
# Seconds a version may differ by and be that one: a pressing's run-out, not
# the album's cut beside the single's.
SAME_LENGTH = 15
# The share of its releases' styles one has to have to be its genre.
STYLE_LEADS = 0.25
NOBODY = frozenset(("", "various", "various artists", "va", "unknown", "unknown artist", "artist"))


def fold(text):
	"""As song_match.cpp folds: small letters without marks, signs as spaces."""
	text = text.lower().translate(LEAVE)
	if not text.isascii():
		text = "".join(c for c in unicodedata.normalize("NFKD", text) if not unicodedata.combining(c))
	return " ".join(w for w in SIGNS.sub(" ", text).split() if w != "and")


def title_of(text):
	"""A title's words without its brackets, the same with those that tell
	of no version, and which version it is: what tells it from others."""
	outside, inside, by, named = text, [], set(), False
	if "(" in text or "[" in text:
		parts = re.split(r"[\(\[]([^\)\]]*)[\)\]]?", text)
		outside, inside = " ".join(parts[::2]), parts[1::2]
	outside = GUEST.sub("", outside)
	# "Title - Someone's Remix"
	before, dash, after = outside.rpartition(" - ")
	if dash and before.strip() and VERSIONS & set(fold(after).split()):
		outside, inside = before, inside + [after]
	base = fold(outside)
	more = []
	for one in inside:
		said = fold(GUEST.sub("", one)).split()
		if VERSIONS & set(said):
			telling = [w for w in said if w not in PLAIN and not re.fullmatch(r"(19|20)\d\d", w)]
			by.update(telling)
		elif said and not set(said) <= IDLE:
			more += said
	# In the order they stand, for "(I Can't Get No) Satisfaction".
	whole = fold(GUEST.sub("", text)) if more and not by else base
	return base, whole, frozenset(by)


def artists_of(text):
	"""Those it names: whole, for "Simon & Garfunkel", and one by one."""
	found = {fold(text)} | {fold(one) for one in SEVERAL.split(text)}
	return {re.sub(r"^the ", "", one) for one in found} - NOBODY


def readings_of(path, tags):
	"""Each way to read a tune's artist and title: pairs of those as written."""
	found = []
	if tags.get("title"):
		found.append((tags.get("artist", ""), tags["title"]))
	name = os.path.splitext(os.path.basename(path))[0].replace("_", " ")
	name = re.sub(r"\s*[\[\(][\w-]{11}[\]\)]\s*$", lambda m: m.group() if m.group().strip(" []()").isalpha() else "", name)
	for one in (name, re.sub(r"^\W*(?:\d{1,3}|[a-d]\d?)[\s\)\].:-]+(?=\S)", "", name, flags=re.I)):
		parts = [p.strip() for p in re.split(r"\s+-+\s+|\s*\u2013\s*", one) if p.strip()]
		for at in range(1, len(parts)):
			found.append((parts[at - 1], " - ".join(parts[at:])))
		if parts:
			found.append(("", parts[-1]))
	return list(dict.fromkeys(found))


class wanted:
	"""The collection's tunes, by the folded words of their titles."""

	def __init__(self, store):
		self.paths, self.seconds, self.folders, self.albums = [], [], [], []
		self.by_title = collections.defaultdict(set)
		self.names = set()     # every artist a reading or a folder could name
		self.known_as = {}
		for path, data in sqlite3.connect(f"file:{store}?mode=ro", uri=True).execute("SELECT path, data FROM tags ORDER BY path"):
			tags, at = json.loads(data), len(self.paths)
			self.paths.append(path)
			self.seconds.append(tags.get("length_us", 0) / 1e6)
			folders = path.split("/")[-3:-1]
			self.folders.append(f" {fold(' '.join(folders))} ")
			self.albums.append({fold(a) for a in [tags.get("album", ""), *folders]} - {""})
			words = self.folders[at].split()
			self.names.update(" ".join(words[i:j]) for i in range(len(words)) for j in range(i + 1, min(i + 7, len(words) + 1)))
			for artist, title in readings_of(path, tags):
				base, whole, by = title_of(title)
				self.names.update(artists_of(artist))
				for key in {base, whole} - {""}:
					self.by_title[key].add((at, frozenset(artists_of(artist)), by))

	def whose(self, artists):
		"""Those names, where one of them is in the collection, else none:
		asked of each release, and nearly all of them are not."""
		key = tuple(artists)
		if key not in self.known_as:
			if len(self.known_as) > 500000:
				self.known_as.clear()
			every = set().union(*(artists_of(a) for a in artists)) if artists else set()
			if len(artists) > 1:
				every |= {re.sub(r"^the ", "", fold(" ".join(artists)))}
			self.known_as[key] = every if every & self.names else frozenset()
		return self.known_as[key]

	def found(self, release):
		"""The tunes that are on this release, and how well each fits."""
		mine = self.whose(release["artists"])
		best = {}
		for title, length, artists, remixed in release["tracks"]:
			whose = self.whose(artists) if artists else mine
			if not whose:
				continue
			base, whole, by = title_of(title)
			tunes = self.by_title.get(base, set()) | (self.by_title.get(whole, set()) if whole != base else set())
			if not tunes:
				continue
			seconds = 0
			if re.fullmatch(r"\d+(:\d\d){1,2}", length):
				for part in length.split(":"):
					seconds = seconds * 60 + int(part)
			for at, named, version in tunes:
				# In the folder's name only where it says enough to tell, and is
				# not the title over again: a single's folder is called as it
				# is, and so is some band's song.
				its = named & whose or (not named and {a for a in whose if len(a) > 4 and a != base and f" {a} " in self.folders[at]})
				if not its:
					continue
				off = abs(seconds - self.seconds[at]) if seconds and self.seconds[at] else None
				same = version == by and (off is None or off <= SAME_LENGTH)
				said = (same, off is not None and off <= 6, off, fold(release["title"]) in self.albums[at], max(its, key=lambda a: (len(a), a)))
				if at not in best or (said[0], said[1]) > (best[at][0], best[at][1]):
					best[at] = said
		return best


def search(job):
	part, store = job
	mine, found, genre_of, seen = wanted(store), [], collections.Counter(), 0
	with gzip.open(part, "rt", encoding="utf-8") as f:
		for line in f:
			release = json.loads(line)
			seen += 1
			if len(release["genres"]) == 1:
				genre_of.update((style, release["genres"][0]) for style in release["styles"])
			if not release["genres"]:
				continue
			for at, (same, length, off, album, artist) in mine.found(release).items():
				compiled = "Compilation" in release["kinds"] or "Mixed" in release["kinds"] or release["artists"][:1] == ["Various"]
				found.append((at, release["id"], release["master"], "compiled" if compiled else "own" if same else "other", same, off, album, release["genres"], release["styles"], artist, release["year"]))
	return seen, found, genre_of


def name_them(lines):
	"""The one genre to show of each: the style most of its releases have.
	A release has several and says not which is this track's, so between two
	said as often goes what its artist is called over all their tunes here.
	Where no style leads, the wide genre most of them have, else none."""
	mostly = collections.defaultdict(collections.Counter)
	shares = []
	for one in lines:
		styles = collections.Counter()
		for label, share in one["styles"].items():
			styles["Hardcore Punk" if label == "Rock---Hardcore" else label.split("---")[1]] += share
		shares.append(styles)
		mostly[one["artist"]].update(styles)
	for one, styles in zip(lines, shares):
		its = mostly[one["artist"]]
		whole = sum(its.values()) or 1
		name = max(styles, key=lambda s: (styles[s] + 0.1 * its[s] / whole, s), default=None)
		if name is None or styles[name] < STYLE_LEADS:
			name = max(one["genres"], key=one["genres"].get, default="")
			if one["genres"].get(name, 0) < 0.5:
				name = ""
		one["genre"] = name


def match(given):
	parts = sorted(glob.glob(os.path.join(given.out, "part-*.jsonl.gz")))
	with open(os.path.join(given.out, "read.json")) as f:
		told = json.load(f)
	began = time.time()
	found, genre_of, seen = collections.defaultdict(list), collections.Counter(), 0
	with multiprocessing.Pool(given.workers) as pool:
		for many, some, counted in pool.imap_unordered(search, [(part, given.store) for part in parts]):
			seen += many
			genre_of.update(counted)
			for one in some:
				found[one[0]].append(one[1:])
	if seen != told["releases"]:
		sys.exit(f"{seen} releases in {given.out}, {told['releases']} were written")
	# A style stands under no genre of its own in a release with several:
	# it is taken for the one of those it mostly has alone.
	tunes, tiers = wanted(given.store), collections.Counter()
	lines = []
	for at in sorted(found):
		by_tier = collections.defaultdict(list)
		for one in found[at]:
			if one[2] == "compiled" and not one[3]:
				continue
			by_tier[one[2]].append(one)
		tier = next((t for t in ("own", "other", "compiled") if t in by_tier), None)
		if tier is None:
			continue
		works = collections.defaultdict(list)
		for one in by_tier[tier]:
			works[one[1] or -one[0]].append(one)
		genres, styles = collections.Counter(), collections.Counter()
		for work in works.values():
			for *_, its, kinds, _, _ in work:
				for g in its:
					genres[g] += 1 / len(its) / len(work) / len(works)
				for s in kinds:
					styles[f"{max(its, key=lambda g: genre_of[s, g])}---{s}"] += 1 / len(kinds) / len(work) / len(works)
		tiers[tier] += 1
		# The first this version came out, on whatever release.
		years = [one[-1] for one in found[at] if one[3] and one[-1] > 1900]
		offs = [one[4] for one in by_tier[tier] if one[4] is not None]
		lines.append({
			"path": tunes.paths[at], "artist": collections.Counter(one[-2] for one in by_tier[tier]).most_common(1)[0][0], "by": tier, "works": len(works), "year": min(years, default=None), "releases": [one[0] for one in by_tier[tier]][:5],
			"seconds_off": min(offs) if offs else None, "album": any(one[5] for one in by_tier[tier]),
			"genres": {k: round(v, 3) for k, v in genres.most_common()}, "styles": {k: round(v, 3) for k, v in styles.most_common()},
		})
	name_them(lines)
	with open(given.labels, "w") as out:
		out.writelines(json.dumps(one, ensure_ascii=False) + "\n" for one in lines)
	print(f"{len(tunes.paths)} tunes, {sum(tiers.values())} found: {dict(tiers)}; {seen} releases in {time.time() - began:.0f} s")


def main():
	parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	does = parser.add_subparsers(required=True)
	one = does.add_parser("read")
	one.add_argument("releases")
	one.add_argument("out")
	one.add_argument("--workers", type=int, default=8)
	one.set_defaults(does=read)
	one = does.add_parser("match")
	one.add_argument("out")
	one.add_argument("store")
	one.add_argument("labels")
	one.add_argument("--workers", type=int, default=8)
	one.set_defaults(does=match)
	given = parser.parse_args()
	given.does(given)


if __name__ == "__main__":
	main()
