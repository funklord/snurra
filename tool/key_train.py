#!/usr/bin/env python3
"""Teach the network that hears the key (src/key_net.cpp, project.md #key-net).

	key_train.py hear LIST DIR [--seconds N] [--jobs N]
	key_train.py judge TAGGED DIR UNTAGGED DIR [--tested LIST DIR]
	key_train.py teach TAGGED DIR UNTAGGED DIR --out src/key_weights.inc [--tested LIST DIR]

A LIST is lines of "name<TAB>path<TAB>key<TAB>group": the key 0 to 23, C to
B major then minor, -1 where none is known; the group what must not stand on
both sides of a judgement, an artist or an album. `hear` puts each tune's
spectrum into DIR/name.npy, as key_net.cpp hears it; --seconds takes that
many from its middle.

Three teachings, one of the next: eight networks by the tags alone; they
answer for the untagged tunes, and four new ones learn those answers with
the tags and with made pieces (chords rendered here, whose key is known)
among them; and once more, taught by those four. Every tune is turned to
every key as it is drawn, though the network, whose weights slide along the
notes, needs that only for its edges and its octaves. `judge` does it all
five times over, each with a fifth of the groups held back, and says how
those were answered.

Needs numpy, PyTorch with a graphics card, and ffmpeg.
"""

import argparse
import math
import os
import subprocess
import threading
from concurrent.futures import ThreadPoolExecutor

import numpy as np
import torch
import torch.nn as nn
import torch.nn.functional as F

RATE, WINDOW, STEP, BINS, LOWEST = 12000, 8192, 4096, 216, 28
HEARS, THINKS = 24, 32
FRAMES = 176   # a minute, what a tune is drawn at
CARD = "cuda"


# --- hearing -----------------------------------------------------------------

def bands():
	"""Triangles a third of a semitone apart, no narrower than a bin."""
	bin_ = RATE / WINDOW
	at = np.arange(WINDOW // 2 + 1) * bin_
	middle = 440 * 2 ** ((LOWEST + np.arange(-1, BINS + 1) / 3 - 69) / 12)
	out = np.zeros((BINS, len(at)), np.float32)
	for i in range(BINS):
		under, here, over = middle[i : i + 3]
		out[i] = np.maximum(0, 1 - np.abs(at - here) / np.where(at < here, max(here - under, bin_), max(over - here, bin_)))
		out[i] /= out[i].sum() + 1e-9
	return out


class hearing:
	def __init__(self):
		self.bands = torch.from_numpy(bands()).to(CARD)
		self.window = torch.hann_window(WINDOW, device=CARD)
		self.lock = threading.Lock()

	@torch.no_grad()
	def __call__(self, sound):
		"""Frames by BINS, in steps of 1/2.2 dB."""
		with self.lock:
			x = torch.from_numpy(np.array(sound, np.float32)).to(CARD)
			x = F.pad(x, (WINDOW // 2, WINDOW // 2)).unfold(0, WINDOW, STEP)
			heard = [torch.fft.rfft(part * self.window).abs() @ self.bands.T for part in x.split(256)]
			heard = 20 * torch.log10(torch.cat(heard) * 2 / self.window.sum() + 1e-7)
			return ((heard + 100) * 2.2).round().clamp(0, 255).to(torch.uint8).cpu().numpy()


def read_list(name):
	rows = []
	with open(name, encoding="utf-8") as lines:
		for line in lines:
			row = line.rstrip("\n").split("\t") + ["-1", ""]
			rows.append((row[0], row[1], int(row[2]), row[3] or row[0]))
	return rows


def hear(said):
	os.makedirs(said.dir, exist_ok=True)
	ear = hearing()

	def one(row):
		out = os.path.join(said.dir, row[0] + ".npy")
		if os.path.exists(out):
			return True
		cut = ["-t", "900"]
		if said.seconds:
			asked = subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0", row[1]], capture_output=True, text=True, timeout=90)
			try:
				length = float(asked.stdout)
			except ValueError:
				return False
			cut = ["-t", str(said.seconds)]
			before = ["-ss", str(max(0.0, (length - said.seconds) * 0.4))]
		else:
			before = []
		got = subprocess.run(["ffmpeg", "-v", "error", "-nostdin", "-threads", "1", *before, "-i", row[1], "-map", "0:a:0", *cut, "-ac", "1", "-ar", str(RATE), "-f", "f32le", "-"], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, timeout=300)
		sound = np.frombuffer(got.stdout[: len(got.stdout) // 4 * 4], "<f4")
		if len(sound) < 20 * RATE:
			return False
		np.save(out + ".new.npy", ear(np.nan_to_num(sound)))
		os.rename(out + ".new.npy", out)
		return True

	rows = read_list(said.list)
	with ThreadPoolExecutor(said.jobs) as jobs:
		heard = sum(jobs.map(one, rows))
	print("%d of %d heard" % (heard, len(rows)))


# --- made pieces ---------------------------------------------------------------

# Chords by their degree, in semitones above the tonic, and which are minor.
MAJOR = [[0, 5, 7, 0], [0, 7, 9, 5], [0, 9, 5, 7], [0, 5, 0, 7], [0, 4, 5, 7], [0, 2, 7, 0], [2, 7, 0, 0], [0, 0, 5, 7], [0, 5, 9, 7], [0, 7, 5, 5], [0, 0, 0, 5], [0, 10, 5, 0], [0, 5]]
MINOR = [[0, 5, 7, 0], [0, 8, 3, 10], [0, 10, 8, 10], [0, 5, 0, 7], [0, 3, 10, 5], [0, 8, 5, 7], [0, 5, 10, 3], [0, 0, 5, 5], [0, 0, 0, 10], [0, 8, 10, 0], [0, 10], [0, 5], [0, 0, 8, 7], [0, 3, 5, 0]]
MINOR_IN = {False: (2, 4, 9), True: (0, 5, 7)}
# The same loop under two names, the relative's and its own: half each.
EITHER = ([0, 8, 3, 10], [0, 7, 9, 5])


def made_piece(rng, key, seconds=70):
	minor = key >= 12
	loops = MINOR if minor else MAJOR
	loop = loops[rng.integers(len(loops))]
	n = seconds * RATE
	t = torch.arange(n, device=CARD) / RATE
	x = torch.zeros(n, device=CARD)
	each = float(rng.choice([1, 1.5, 2, 2, 3, 4])) * rng.uniform(0.9, 1.1)
	tune = 2 ** (rng.normal(0, 0.08) / 12)
	hz = lambda midi: 440 * 2 ** ((midi - 69) / 12) * tune
	root = 48 + key % 12 + int(rng.choice([0, 0, 12]))
	chord = (t / each).long()
	partials = int(rng.integers(1, 9))
	fall = rng.uniform(0.6, 2)
	loud = [rng.uniform(0.3, 1) / k**fall for k in range(1, partials + 1)]
	beat = 60 / rng.uniform(85, 175)
	decay = float(rng.choice([0, 0, 0.5, 1, 3]))
	env = torch.exp(-decay * (t % beat if rng.random() < 0.4 else t - chord * each))
	sevenths, raised = rng.random() < 0.3, minor and rng.random() < 0.3
	bass, bass_partials = rng.choice([0, 0.5, 1, 1.5]), int(rng.integers(1, 5))
	for place, degree in enumerate(loop):
		on = (chord % len(loop) == place).float()
		is_minor = degree in MINOR_IN[minor] and not (degree == 7 and raised) and not (minor and degree == 5 and rng.random() < 0.25)
		notes = [0, 3 if is_minor else 4, 7] + ([10 if is_minor or degree in (7, 10) else 11] if sevenths else [])
		turned = int(rng.integers(0, 3))
		down = 12 if degree > 6 else 0
		for i, note in enumerate(notes):
			f = hz(root + degree + note + (12 if i < turned else 0) - down)
			for k in range(partials):
				if f * (k + 1) < 5500:
					x += 0.6 * on * env * loud[k] * torch.sin(2 * math.pi * f * (k + 1) * t + k)
		for k in range(1, bass_partials + 1):
			x += bass * on * torch.sin(2 * math.pi * hz(root + degree - 12 - down) * k * t) / k**1.5
	if rng.random() < 0.5:   # a melody over it, its tonic and fifth the most
		scale = [0, 2, 3, 5, 7, 8, 10] if minor else [0, 2, 4, 5, 7, 9, 11]
		often = np.array([3, 1, 2, 1.5, 2.5, 1, 1.2])
		many = int(seconds / (beat / 2)) + 1
		at = (t / (beat / 2)).long()
		notes = torch.tensor([hz(root + 12 + scale[i]) for i in rng.choice(7, many, p=often / often.sum())], device=CARD).float()
		played = torch.tensor(rng.random(many) < 0.6, device=CARD).float()
		x += 0.7 * played[at] * torch.exp(-3 * (t % (beat / 2))) * torch.sin(2 * math.pi * notes[at] * t)
	x /= x.std() + 1e-6
	if rng.random() < 0.7:   # drums
		since = t % beat
		noise = torch.randn(n, device=CARD)
		x += rng.uniform(0.5, 3) * torch.sin(2 * math.pi * (rng.uniform(45, 65) * since + 3 * (1 - torch.exp(-since / 0.02)))) * torch.exp(-since / rng.uniform(0.06, 0.15))
		x += rng.uniform(0.1, 0.8) * noise * torch.exp(-((t + beat / 2) % beat) / 0.02) + rng.uniform(0.1, 1) * noise * torch.exp(-((t + beat) % (2 * beat)) / 0.07)
	x += rng.uniform(0.001, 0.05) * torch.randn(n, device=CARD)
	answer = np.zeros(24, np.float32)
	answer[key] = 1
	if loop in EITHER:
		answer[key] = answer[(key % 12 + 3) % 12 if minor else 12 + (key + 9) % 12] = 0.5
	return (x / x.abs().max() * 0.7).cpu().numpy(), answer


# --- the network ---------------------------------------------------------------

class tunes:
	"""Tunes on the card, as heard: `key` -1 and `answers` None where not known."""

	def __init__(self, heard, keys, groups=None, answers=None, most=880):
		heard = [one[:most] for one in heard]
		self.length = torch.tensor([len(one) for one in heard], device=CARD)
		self.heard = torch.zeros(len(heard), int(self.length.max()), BINS, dtype=torch.uint8)
		for i, one in enumerate(heard):
			self.heard[i, : len(one)] = torch.from_numpy(one)
		self.heard = self.heard.to(CARD)
		self.key = np.array(keys)
		self.groups = groups
		self.answers = answers

	@classmethod
	def of(cls, name, folder, most=880):
		rows = [row for row in read_list(name) if os.path.exists(os.path.join(folder, row[0] + ".npy"))]
		return cls([np.load(os.path.join(folder, row[0] + ".npy")) for row in rows], [row[2] for row in rows], [row[3] for row in rows], None, most)


def levelled(x):
	"""Tunes by frames by BINS, in twenties of dB, to tunes by 3 thirds by 72 notes by frames."""
	x = torch.maximum(x, x.amax(2, keepdim=True) - 3.0)
	x = x - x.mean((1, 2), keepdim=True)
	return x.view(len(x), -1, 72, 3).permute(0, 3, 2, 1)


def turned(answers, by):
	at = (torch.arange(12, device=CARD)[None] - by[:, None]) % 12
	return answers.view(-1, 2, 12).gather(2, at[:, None].expand(-1, 2, 12)).reshape(-1, 24)


def draw(from_, which):
	"""A minute of each from a place at random, turned -5 to 6 semitones, one
	in five a third of one besides: what is heard, and by how much."""
	n, length = len(which), from_.length[which]
	first = (torch.rand(n, device=CARD) * (length - FRAMES + 1).clamp(min=1)).long()
	at = (first[:, None] + torch.arange(FRAMES, device=CARD)) % length[:, None]
	x = from_.heard[which[:, None], at].float() / 44
	by = torch.randint(-5, 7, (n,), device=CARD)
	off = (torch.randint(0, 5, (n,), device=CARD) == 0).long() * (torch.randint(0, 2, (n,), device=CARD) * 2 - 1)
	bins = torch.arange(BINS, device=CARD)[None] - (3 * by + off)[:, None]
	x = torch.where(((bins < 0) | (bins >= BINS))[:, None], x.amin(2, keepdim=True), x.gather(2, bins.clamp(0, BINS - 1)[:, None].expand(n, FRAMES, BINS)))
	return x, by


class nets(nn.Module):
	"""`many` networks side by side in grouped sums, so that folds and seeds
	are taught at once."""

	def __init__(self, many):
		super().__init__()
		self.many = many
		sums = lambda a, b, size, pad=0: nn.Conv2d(a * many, b * many, (size, 1), padding=(pad, 0), groups=many, bias=False)
		self.a, self.a_norm = sums(3, HEARS, 5, 2), nn.BatchNorm2d(HEARS * many)
		self.b, self.b_norm = sums(HEARS, HEARS, 5, 2), nn.BatchNorm2d(HEARS * many)
		self.c, self.c_norm = sums(HEARS, THINKS, 1), nn.BatchNorm2d(THINKS * many)
		self.octave = nn.Parameter(torch.ones(many, THINKS, 6) / 6**0.5)
		self.d, self.d_norm = sums(THINKS, THINKS, 12), nn.BatchNorm2d(THINKS * many)
		self.e, self.e_norm = sums(THINKS, THINKS, 12), nn.BatchNorm2d(THINKS * many)
		self.f = nn.Conv2d(THINKS * many, 3 * many, 1, groups=many)
		self.drop = nn.Dropout2d(0.2)
		for sum_ in (self.a, self.b, self.c, self.d, self.e, self.f):
			nn.init.normal_(sum_.weight, 0, (2 / sum_.weight[0].numel()) ** 0.5)
		with torch.no_grad():
			self.f.weight.mul_(0.1)
			self.f.bias.zero_()

	def forward(self, x):
		"""Tunes by many * 3 by 72 by frames, to tunes by many by 24."""
		mean = lambda v, n: F.avg_pool2d(v, (1, n), ceil_mode=True, count_include_pad=False)
		octave_round = lambda v: torch.cat([v, v[:, :, :11]], 2)
		x = mean(F.relu(self.a_norm(self.a(x))), 2)
		x = mean(F.relu(self.b_norm(self.b(x))), 2)
		x = F.relu(self.c_norm(self.c(x)))
		n, frames = len(x), x.shape[3]
		x = (x.view(n, self.many, THINKS, 6, 12, frames) * self.octave[None, :, :, :, None, None]).sum(3).reshape(n, self.many * THINKS, 12, frames)
		x = mean(F.relu(self.d_norm(self.d(octave_round(self.drop(x))))), 4)
		x = F.relu(self.e_norm(self.e(octave_round(self.drop(x)))))
		x = self.f(x).view(n, self.many, 3, 12, -1)
		tells = torch.softmax(x[:, :, 2:3].mean(3, keepdim=True), -1)
		return torch.roll((x[:, :, :2] * tells).sum(-1), 4, 3).reshape(n, self.many, 24)   # from E to C


def teach(net, steps, seed, tagged, folds, untagged=None, made=None):
	"""Network i learns from the tagged tunes folds[i] names, and where they
	are given from the untagged ones' answers for it and from made pieces."""
	torch.manual_seed(seed)
	net.to(CARD).train()
	many, group = net.many, torch.arange(net.many, device=CARD)
	learn = torch.optim.AdamW(net.parameters(), 2e-3, weight_decay=1e-2, fused=True)
	warm = 0.05 if untagged else 0.1
	rate = torch.optim.lr_scheduler.LambdaLR(learn, lambda step: min(1, (step + 1) / (warm * steps)) * 0.5 * (1 + math.cos(math.pi * step / steps)))
	# Major keys are the fewer among the tags: drawn more often, by the root.
	odds = torch.zeros(many, len(tagged.key), device=CARD)
	for i, fold in enumerate(folds):
		minor = tagged.key[fold] >= 12
		odds[i, torch.tensor(fold, device=CARD)] = torch.tensor(np.where(minor, 1 / max(1, minor.sum()), 1 / max(1, (~minor).sum())) ** 0.5, device=CARD).float()
	keys = torch.tensor(tagged.key, device=CARD)
	values = [v for v in net.state_dict().values() if v.dtype.is_floating_point]
	mean = [v.detach().clone() for v in values]
	from_tags = 8 if untagged else 32
	for step in range(steps):
		which = torch.multinomial(odds, from_tags, True).T.reshape(-1)
		x, by = draw(tagged, which)
		heard, asked = [x], [turned(F.one_hot(keys[which], 24).float(), by) * 0.9 + 0.1 / 24]
		if untagged:
			which = torch.randint(0, len(untagged.key), (20 * many,), device=CARD)
			x, by = draw(untagged, which)
			heard.append(x)
			asked.append(turned(untagged.answers[which, group.repeat(20)], by))
			which = torch.randint(0, len(made.key), (4 * many,), device=CARD)
			x, by = draw(made, which)
			heard.append(x)
			asked.append(turned(made.answers[which], by) * 0.9 + 0.1 / 24)
		x = levelled(torch.cat(heard))
		x = x + F.interpolate(torch.randn(len(x), 1, 9, 1, device=CARD) * 0.25, size=(72, 1), mode="bilinear", align_corners=True)   # another's EQ
		said = net(x.reshape(-1, 3 * many, 72, FRAMES)).reshape(-1, 24).log_softmax(-1)
		loss = -(torch.cat(asked) * said).sum(-1).mean() * many
		learn.zero_grad()
		loss.backward()
		learn.step()
		rate.step()
		keep = min(0.998 if untagged else 0.99, (step + 1) / (step + 10))
		torch._foreach_mul_(mean, keep)
		torch._foreach_add_(mean, [v.detach() for v in values], alpha=1 - keep)
	torch._foreach_copy_(values, mean)
	return net.eval()


@torch.no_grad()
def answers(net, of):
	"""Each tune heard whole: tunes by networks by 24, log odds."""
	out = torch.zeros(len(of.key), net.many, 24, device=CARD)
	for length in torch.unique(of.length).tolist():
		for some in torch.where(of.length == length)[0].split(16):
			out[some] = net(levelled(of.heard[some, :length].float() / 44).repeat(1, net.many, 1, 1)).log_softmax(-1)
	return out


def sharpened(log_odds):
	return (log_odds / 0.7).softmax(-1)


def of_several(log_odds, each):
	"""The mean of every `each` networks' answers."""
	n, many = log_odds.shape[:2]
	return log_odds.softmax(-1).view(n, many // each, each, 24).mean(2).clamp(1e-9).log()


# --- judging and writing ---------------------------------------------------------

def worth(found, true):
	"""MIREX's: a fifth off half, the relative 0.3, the parallel 0.2."""
	if found == true:
		return 1.0
	if found // 12 == true // 12:
		return 0.5 if (found - true) % 12 in (5, 7) else 0.0
	major, minor = (found, true) if found < 12 else (true, found)
	return 0.3 if (major + 9) % 12 == minor - 12 else 0.2 if major == minor - 12 else 0.0


def say(what, found, true):
	marks = np.array([worth(int(f), int(t)) for f, t in zip(found, true)])
	exact, n = (marks == 1).mean(), len(marks)
	print("%-28s %4d tunes: exactly %.1f +- %.1f, MIREX %.1f +- %.1f" % (what, n, 100 * exact, 100 * math.sqrt(exact * (1 - exact) / n), 100 * marks.mean(), 100 * marks.std() / math.sqrt(n)), flush=True)


def write(net, out):
	"""Network 0's sums, each answer's weights whole numbers to 127 and one scale; its norms folded in."""
	state = {name: v.detach().float().cpu() for name, v in net.state_dict().items()}
	with open(out, "w", encoding="utf-8") as f:
		f.write("/* The network key_net.cpp asks, as taught (project.md #key-net): made by\n * tool/key_train.py, not written. */\n")
		f.write("constexpr int KEY_NET_HEARS = %d, KEY_NET_THINKS = %d;\n" % (HEARS, THINKS))

		def table(name, kind, values, form):
			f.write("constexpr %s KEY_NET_%s[%d] = {\n" % (kind, name, len(values)))
			for i in range(0, len(values), 24):
				f.write("\t%s,\n" % ",".join(form(v) for v in values[i : i + 24]))
			f.write("};\n")

		number = lambda v: "%.5gf" % v if "." in "%.5g" % v or "e" in "%.5g" % v else "%.5g.0f" % v
		for name in "abcdef":
			weight = state[name + ".weight"]
			weight = weight[: len(weight) // net.many]
			if name == "f":
				offset = state["f.bias"][: len(weight)]
			else:
				n = len(weight)
				spread = (state[name + "_norm.running_var"][:n] + 1e-5).sqrt()
				by = state[name + "_norm.weight"][:n] / spread
				offset = state[name + "_norm.bias"][:n] - state[name + "_norm.running_mean"][:n] * by
				weight = weight * by[:, None, None, None]
			weight = weight.reshape(len(weight), -1)
			scale = weight.abs().amax(1).clamp(min=1e-9) / 127
			table(name.upper(), "int8_t", (weight / scale[:, None]).round().int().flatten().tolist(), str)
			table(name.upper() + "_SCALE", "float", scale.tolist(), number)
			table(name.upper() + "_OFFSET", "float", offset.tolist(), number)
		table("OCTAVE", "float", state["octave"][0].flatten().tolist(), number)


def main():
	ask = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	todo = ask.add_subparsers(dest="todo", required=True)
	one = todo.add_parser("hear")
	one.add_argument("list")
	one.add_argument("dir")
	one.add_argument("--seconds", type=float, default=0)
	one.add_argument("--jobs", type=int, default=4)
	for name in ("judge", "teach"):
		one = todo.add_parser(name)
		for what in ("tagged", "tagged_dir", "untagged", "untagged_dir"):
			one.add_argument(what)
		one.add_argument("--tested", nargs=2, metavar=("LIST", "DIR"))
		one.add_argument("--steps", type=int, default=2000)
		one.add_argument("--made", type=int, default=960)
		if name == "teach":
			one.add_argument("--out", required=True)
	said = ask.parse_args()
	torch.set_num_threads(1)
	if said.todo == "hear":
		return hear(said)
	tagged, untagged = tunes.of(said.tagged, said.tagged_dir), tunes.of(said.untagged, said.untagged_dir, 2 * FRAMES)
	rng, ear = np.random.default_rng(3), hearing()
	pieces = [made_piece(rng, i % 24) for i in range(said.made)]
	made = tunes([ear(sound) for sound, _ in pieces], [i % 24 for i in range(said.made)], None, torch.tensor(np.stack([answer for _, answer in pieces]), device=CARD))
	print("%d tagged, %d not, %d made" % (len(tagged.key), len(untagged.key), said.made), flush=True)
	def taught(folds, teachers, students):
		"""`students` networks for each fold, the last taught by those before."""
		several = lambda n: [fold for fold in folds for _ in range(n)]
		net = teach(nets(len(folds) * teachers), 400, 0, tagged, several(teachers))
		untagged.answers = sharpened(of_several(answers(net, untagged), teachers)).repeat_interleave(students, 1)
		for again in range(2):
			net = teach(nets(len(folds) * students), said.steps, 77 + again, tagged, several(students), untagged, made)
			if again == 0:
				untagged.answers = sharpened(of_several(answers(net, untagged), students)).repeat_interleave(students, 1)
		return net

	if said.todo == "judge":
		for split in range(2):
			groups = sorted(set(tagged.groups))
			np.random.default_rng(split).shuffle(groups)
			fold = np.array([groups.index(one) % 5 for one in tagged.groups])
			net = taught([np.where(fold != i)[0] for i in range(5)], 3, 1)
			got = answers(net, tagged).argmax(-1).cpu().numpy()
			say("held back, split %d" % split, got[np.arange(len(fold)), fold], tagged.key)
		return
	net = taught([np.arange(len(tagged.key))], 8, 4)
	write(net, said.out)
	if said.tested:
		tested = tunes.of(*said.tested)
		say("the tested, network 0", answers(net, tested)[:, 0].argmax(-1).cpu().numpy(), tested.key)


if __name__ == "__main__":
	main()
