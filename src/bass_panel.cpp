#include "snurra/bass_panel.h"

#include <algorithm>
#include <cmath>

namespace {
/* Each knob: its name for settings and controllers, its words, its
 * range in hundredths (the lowest note in semitones), and what the
 * parameter defaults to. */
struct about_t {
	const char *name;
	const char *caption;
	const char *says;
	int least, most;
	bool sound;
};
const about_t ABOUT[] = {
	{ "follow", QT_TRANSLATE_NOOP("snurra_bass_panel", "follow"), QT_TRANSLATE_NOOP("snurra_bass_panel", "Follow: left, the key's root throughout, a drone; right, each beat's own chord"), 0, 100, false },
	{ "density", QT_TRANSLATE_NOOP("snurra_bass_panel", "busy"), QT_TRANSLATE_NOOP("snurra_bass_panel", "How busy: left, one note a bar; right, every sixteenth"), 0, 100, false },
	{ "push", QT_TRANSLATE_NOOP("snurra_bass_panel", "push"), QT_TRANSLATE_NOOP("snurra_bass_panel", "Push: left, between the kicks (an off-beat bass); middle, anywhere; right, on them"), -100, 100, false },
	{ "motion", QT_TRANSLATE_NOOP("snurra_bass_panel", "motion"), QT_TRANSLATE_NOOP("snurra_bass_panel", "Motion: left, the root only; then octaves and fifths; right, the third and the scale"), 0, 100, false },
	{ "tension", QT_TRANSLATE_NOOP("snurra_bass_panel", "tension"), QT_TRANSLATE_NOOP("snurra_bass_panel", "Tension: left, notes of the chord; then of the scale; right, notes leading into the next chord"), 0, 100, false },
	{ "memory", QT_TRANSLATE_NOOP("snurra_bass_panel", "memory"), QT_TRANSLATE_NOOP("snurra_bass_panel", "Memory: left, a new phrase each time one ends; right, one phrase kept and carried through the chords"), 0, 100, false },
	{ "phrase", QT_TRANSLATE_NOOP("snurra_bass_panel", "phrase"), QT_TRANSLATE_NOOP("snurra_bass_panel", "Phrase: one bar, two or four; each bar after the first answers it"), 0, 2, false },
	{ "space", QT_TRANSLATE_NOOP("snurra_bass_panel", "space"), QT_TRANSLATE_NOOP("snurra_bass_panel", "Space: left, over the track's own bass; right, only where it is quiet, an answer"), 0, 100, false },
	{ "length", QT_TRANSLATE_NOOP("snurra_bass_panel", "length"), QT_TRANSLATE_NOOP("snurra_bass_panel", "Length: left, short notes; right, held, tied and glided"), 0, 100, false },
	{ "lowest", QT_TRANSLATE_NOOP("snurra_bass_panel", "low"), QT_TRANSLATE_NOOP("snurra_bass_panel", "How low: the lowest the root sits, E1 to A2"), 28, 45, true },
	{ "tone", QT_TRANSLATE_NOOP("snurra_bass_panel", "tone"), QT_TRANSLATE_NOOP("snurra_bass_panel", "Tone: left, dark and round; right, bright and buzzing"), 0, 100, true },
	{ "bite", QT_TRANSLATE_NOOP("snurra_bass_panel", "bite"), QT_TRANSLATE_NOOP("snurra_bass_panel", "Bite: how hard each note's filter opens and how much it rings"), 0, 100, true },
	{ "glide", QT_TRANSLATE_NOOP("snurra_bass_panel", "glide"), QT_TRANSLATE_NOOP("snurra_bass_panel", "Glide: how slowly a tied note slides into the next"), 0, 100, true },
	{ "sub", QT_TRANSLATE_NOOP("snurra_bass_panel", "sub"), QT_TRANSLATE_NOOP("snurra_bass_panel", "Sub: a sine an octave down"), 0, 100, true },
	{ "level", QT_TRANSLATE_NOOP("snurra_bass_panel", "level"), QT_TRANSLATE_NOOP("snurra_bass_panel", "Level"), 0, 100, true },
};

/* A parameter's value as a knob's, and back. */
int knob_of(const snurra_bass_params &p, const char *name) {
	const QByteArray n(name);
	if (n == "lowest") return p.lowest;
	if (n == "phrase") return p.phrase >= 4 ? 2 : p.phrase >= 2 ? 1 : 0;
	const float v = n == "follow"    ? p.follow
	                : n == "density" ? p.density
	                : n == "push"    ? p.push
	                : n == "motion"  ? p.motion
	                : n == "tension" ? p.tension
	                : n == "memory"  ? p.memory
	                : n == "space"   ? p.space
	                : n == "length"  ? p.length
	                : n == "tone"    ? p.tone
	                : n == "bite"    ? p.bite
	                : n == "glide"   ? p.glide
	                : n == "sub"     ? p.sub
	                                 : p.level;
	return int(std::lround(v * 100));
}

void set_from_knob(snurra_bass_params &p, const char *name, int value) {
	const QByteArray n(name);
	const float v = float(value) / 100.0f;
	if (n == "lowest") p.lowest = value;
	else if (n == "phrase") p.phrase = 1 << std::clamp(value, 0, 2);
	else if (n == "follow") p.follow = v;
	else if (n == "density") p.density = v;
	else if (n == "push") p.push = v;
	else if (n == "motion") p.motion = v;
	else if (n == "tension") p.tension = v;
	else if (n == "memory") p.memory = v;
	else if (n == "space") p.space = v;
	else if (n == "length") p.length = v;
	else if (n == "tone") p.tone = v;
	else if (n == "bite") p.bite = v;
	else if (n == "glide") p.glide = v;
	else if (n == "sub") p.sub = v;
	else if (n == "level") p.level = v;
}


std::vector<snurra_follower_panel::knob_spec> specs() {
	const snurra_bass_params made;
	std::vector<snurra_follower_panel::knob_spec> all;
	for (const about_t &about : ABOUT)
		all.push_back({ about.name, snurra_bass_panel::tr(about.caption), snurra_bass_panel::tr(about.says), about.least, about.most,
		                knob_of(made, about.name), about.sound });
	return all;
}

snurra_follower_panel::words_t words() {
	return { snurra_bass_panel::tr("bass follower"), snurra_bass_panel::tr("Bass follower on"),
		     snurra_bass_panel::tr("A bass line played under the deck heard most, in its tempo and its chords"),
		     snurra_bass_panel::tr("Pressed on a bar's first beat: the bass's bars and phrases start there"),
		     snurra_bass_panel::tr("line"), snurra_bass_panel::tr("sound") };
}

/* In the order of snurra_bass_instrument. */
snurra_follower_panel::choice_spec instruments() {
	return { "voice", snurra_bass_panel::tr("Instrument: what plays the line; tone and bite shape each its own way"),
		     { { "synth", snurra_bass_panel::tr("synth") },
		       { "808", snurra_bass_panel::tr("808") },
		       { "finger", snurra_bass_panel::tr("finger") },
		       { "reese", snurra_bass_panel::tr("reese") },
		       { "acid", snurra_bass_panel::tr("acid") } } };
}
}

snurra_bass_panel::snurra_bass_panel(std::function<snurra_bass_follower *()> follower, QWidget *parent)
        : snurra_follower_panel("bass", words(), specs(), [follower] { return follower ? static_cast<snurra_follower *>(follower()) : nullptr; }, parent,
                                instruments()) {}

snurra_bass_params snurra_bass_panel::params() const {
	snurra_bass_params p;
	for (const about_t &about : ABOUT) set_from_knob(p, about.name, value(about.name));
	p.voice = choice();
	return p;
}

void snurra_bass_panel::apply(snurra_follower *follower) {
	static_cast<snurra_bass_follower *>(follower)->set_params(params());
}
