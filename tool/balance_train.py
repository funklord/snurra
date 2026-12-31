#!/usr/bin/env python3
"""Teach the network that hears a spectrum's faults (balance.h, project.md
#balance).

    balance_train.py FEATURES.bin... --out src/balance_weights.inc

FEATURES.bin are genre_features.py's: 16 bytes of recording id and the 135
Bark-band numbers each, of released recordings. Half of what each step sees
is spoiled by one or two wide bells, up to 12 dB either way, a third left
whole; what is asked is what was done to it. An EQ moves a band's level and
nothing else of the 135, so the spoiling is adding to 25 of them.
"""
import argparse
import os

# Before numpy is loaded, which reads it then: its threads cost more than
# they do on matrices this small, five times the time on a busy machine.
os.environ.setdefault("OPENBLAS_NUM_THREADS", "1")
import numpy as np

BARK, BANDS, HIDDEN = 27, 25, 48
DB = 10 / np.log(10)
EDGE = np.array([0, 50, 100, 150, 200, 300, 400, 510, 630, 770, 920, 1080, 1270, 1480, 1720, 2000, 2320, 2700, 3150, 3700, 4400, 5300, 6400, 7700, 9500, 12000.0])
OCTAVE = np.log2(np.sqrt(np.maximum(EDGE[:-1], 25) * EDGE[1:])).astype(np.float32)
RATIOS = [b + k * BARK for k in range(1, 5) for b in range(BANDS)]


def bells(rng, n, most, share):
	"""n faults, `share` of them none."""
	gain = rng.uniform(1, most, n) * rng.choice([-1, 1], n) * (rng.random(n) > share)
	at = rng.uniform(np.log2(40), np.log2(12000), n)
	wide = rng.uniform(0.4, 1.5, n)
	return (gain[:, None] * np.exp(-0.5 * ((OCTAVE[None] - at[:, None]) / wide[:, None]) ** 2)).astype(np.float32)


def centred(m):
	return m - m.mean(1, keepdims=True)


def heard(x, fault):
	return np.concatenate([centred(x[:, :BANDS] * DB + fault), x[:, RATIOS] * DB], 1)


def table(name, values):
	values = np.asarray(values)
	shape = "".join("[%d]" % n for n in values.shape)
	row = lambda v: "{ " + ", ".join("%.4gf" % x if "." in "%.4g" % x or "e" in "%.4g" % x else "%.4g.0f" % x for x in v) + " }"
	if values.ndim == 1:
		return "constexpr float %s%s = %s;\n" % (name, shape, row(values))
	return "constexpr float %s%s = {\n" % (name, shape) + "".join("\t%s,\n" % row(v) for v in values) + "};\n"


def write(out, weights, mean, scale):
	with open(out, "w") as f:
		f.write("/* The network balance.cpp asks, as taught (project.md #balance): made by\n * tool/balance_train.py, not written. */\n")
		f.write("constexpr int BALANCE_IN = %d, BALANCE_HIDDEN = %d;\n" % (len(mean), HIDDEN))
		f.write(table("BALANCE_MEAN", mean) + table("BALANCE_SCALE", scale))
		for name, w in zip(("W1", "B1", "W2", "B2", "W3", "B3"), weights):
			f.write(table("BALANCE_" + name, w))


def main():
	ask = argparse.ArgumentParser()
	ask.add_argument("features", nargs="+")
	ask.add_argument("--out", required=True)
	ask.add_argument("--steps", type=int, default=20000)
	said = ask.parse_args()
	record = np.dtype([("id", "V16"), ("x", "<f4", 5 * BARK)])
	data = np.concatenate([np.fromfile(name, record)["x"] for name in said.features])
	data = data[np.isfinite(data).all(1)]
	data = data[(data[:, :BANDS] > -16).all(1)]   # a band with nothing in it: a sample rate's cut, or noise
	rng = np.random.default_rng(1)
	at = rng.permutation(len(data))
	held, data = data[at[:4000]], data[at[4000:]]
	some = heard(data[:50000], 0)
	mean, scale = some.mean(0), some.std(0)
	inputs = len(mean)
	start = lambda a, b, by=1.0: (rng.normal(0, by / np.sqrt(a), (a, b))).astype(np.float32)
	w = [start(inputs, HIDDEN), np.zeros(HIDDEN, np.float32), start(HIDDEN, HIDDEN), np.zeros(HIDDEN, np.float32), start(HIDDEN, BANDS, 0.1), np.zeros(BANDS, np.float32)]
	first, second = [np.zeros_like(v) for v in w], [np.zeros_like(v) for v in w]
	size = 1024

	def run(z):
		a = z @ w[0] + w[1]
		h = np.maximum(a, 0)
		b = h @ w[2] + w[3]
		g = np.maximum(b, 0)
		return a, h, b, g, g @ w[4] + w[5]

	for step in range(1, said.steps + 1):
		x = data[rng.integers(0, len(data), size)]
		fault = bells(rng, size, 12, 0.35) + bells(rng, size, 8, 0.75)
		z = ((heard(x, fault) - mean) / scale).astype(np.float32)
		a, h, b, g, out = run(z)
		back = ((out - centred(fault)) / size).astype(np.float32)
		to_g = (back @ w[4].T) * (b > 0)
		to_h = (to_g @ w[2].T) * (a > 0)
		slope = [z.T @ to_h, to_h.sum(0), h.T @ to_g, to_g.sum(0), g.T @ back, back.sum(0)]
		rate = 0.75e-3 * (1 + np.cos(np.pi * step / said.steps))
		for i in range(6):
			first[i] = 0.9 * first[i] + 0.1 * slope[i]
			second[i] = 0.999 * second[i] + 0.001 * slope[i] ** 2
			w[i] -= rate * (first[i] / (1 - 0.9**step)) / (np.sqrt(second[i] / (1 - 0.999**step)) + 1e-8)

	size_of = lambda v: np.sqrt((v**2).mean(1))
	asked = lambda fault: run(((heard(held, fault) - mean) / scale).astype(np.float32))[-1]
	clean = size_of(asked(0))
	print("%d taught; whole ones read %.2f in the middle, nine in ten under %.2f" % (len(data), np.median(clean), np.quantile(clean, 0.9)))
	rng = np.random.default_rng(5)
	for db in (3, 6, 9, 12):
		gain = db * rng.choice([-1, 1], len(held))
		fault = gain[:, None] * np.exp(-0.5 * ((OCTAVE[None] - rng.uniform(np.log2(50), np.log2(10000), len(held))[:, None]) / rng.uniform(0.5, 1.5, len(held))[:, None]) ** 2)
		found = asked(fault)
		print("%2d dB: read worse than whole %.2f; told from another tune %.2f; left where taken off %.2f" % (
			db, (size_of(found) > clean).mean(), (size_of(found)[:, None] > clean[None]).mean(), np.median(size_of(centred(fault) - found) / size_of(centred(fault)))))
	write(said.out, w, mean, scale)


if __name__ == "__main__":
	main()
