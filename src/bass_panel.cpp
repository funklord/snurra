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
	{ "octaves", QT_TRANSLATE_NOOP("snurra_bass_panel", "octaves"), QT_TRANSLATE_NOOP("snurra_bass_panel", "Octaves: right, the off-beat eighths an octave over the beat's root -- disco's bounce"), 0, 100, false },
	{ "ghosts", QT_TRANSLATE_NOOP("snurra_bass_panel", "ghosts"), QT_TRANSLATE_NOOP("snurra_bass_panel", "Ghosts: right, muted notes, quiet and short, between the others"), 0, 100, false },
	{ "first", QT_TRANSLATE_NOOP("snurra_bass_panel", "the one"), QT_TRANSLATE_NOOP("snurra_bass_panel", "The one: right, the bar's first beat sure, on the root, and heavier"), 0, 100, false },
	{ "early", QT_TRANSLATE_NOOP("snurra_bass_panel", "early"), QT_TRANSLATE_NOOP("snurra_bass_panel", "Early: right, a beat's note a sixteenth before it, with that beat's chord -- funk's anticipation"), 0, 100, false },
	{ "swing", QT_TRANSLATE_NOOP("snurra_bass_panel", "swing"), QT_TRANSLATE_NOOP("snurra_bass_panel", "Swing: right, the off sixteenths late, up to a triplet's shuffle"), 0, 100, false },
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
	                : n == "octaves" ? p.octaves
	                : n == "ghosts"  ? p.ghosts
	                : n == "first"   ? p.first
	                : n == "early"   ? p.early
	                : n == "swing"   ? p.swing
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
	else if (n == "octaves") p.octaves = v;
	else if (n == "ghosts") p.ghosts = v;
	else if (n == "first") p.first = v;
	else if (n == "early") p.early = v;
	else if (n == "swing") p.swing = v;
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
		       { "acid", snurra_bass_panel::tr("acid") },
		       { "slap", snurra_bass_panel::tr("slap") } } };
}

/* In the order of snurra_bass_pattern; the first the follower's own. */
snurra_follower_panel::choice_spec patterns() {
	return { "pattern", snurra_bass_panel::tr("Pattern: which family of lines the knobs shape; the first the follower's own riff"),
		     { { "own", snurra_bass_panel::tr("own riff") },
		       { "walking", snurra_bass_panel::tr("walking") },
		       { "disco", snurra_bass_panel::tr("disco octaves") },
		       { "rolling", snurra_bass_panel::tr("rolling") },
		       { "one_drop", snurra_bass_panel::tr("reggae one drop") },
		       { "acid", snurra_bass_panel::tr("acid") },
		       { "dub", snurra_bass_panel::tr("dub") } } };
}

/* Styles, the presets: a pattern and knobs set together, each then the
 * person's to move. Knobs in hundredths; "voice" the instrument's place
 * in the list, "pattern" the pattern's. */
std::vector<snurra_follower_panel::style_spec> styles() {
	using S = snurra_follower_panel::style_spec;
	return {
		S{ snurra_bass_panel::tr("house"), { { "push", -50 }, { "density", 40 }, { "motion", 30 }, { "length", 60 }, { "octaves", 0 }, { "ghosts", 0 }, { "first", 0 }, { "early", 0 }, { "swing", 0 }, { "voice", SNURRA_BASS_SYNTH } } },
		S{ snurra_bass_panel::tr("deep house"), { { "push", -70 }, { "density", 30 }, { "motion", 40 }, { "tension", 30 }, { "length", 75 }, { "octaves", 0 }, { "ghosts", 20 }, { "first", 0 }, { "early", 20 }, { "swing", 20 }, { "voice", SNURRA_BASS_FINGER } } },
		S{ snurra_bass_panel::tr("disco"), { { "pattern", SNURRA_BASS_DISCO }, { "push", 0 }, { "density", 60 }, { "motion", 30 }, { "tension", 20 }, { "length", 45 }, { "octaves", 100 }, { "ghosts", 10 }, { "first", 30 }, { "early", 0 }, { "swing", 0 }, { "voice", SNURRA_BASS_FINGER } } },
		S{ snurra_bass_panel::tr("techno"), { { "pattern", SNURRA_BASS_ROLLING }, { "follow", 40 }, { "density", 40 }, { "length", 50 }, { "octaves", 0 }, { "ghosts", 0 }, { "first", 0 }, { "early", 0 }, { "swing", 0 }, { "voice", SNURRA_BASS_REESE } } },
		S{ snurra_bass_panel::tr("acid"), { { "pattern", SNURRA_BASS_ACID_LINE }, { "follow", 30 }, { "density", 45 }, { "length", 50 }, { "octaves", 0 }, { "ghosts", 0 }, { "first", 0 }, { "early", 0 }, { "swing", 10 }, { "voice", SNURRA_BASS_ACID } } },
		S{ snurra_bass_panel::tr("walking jazz"), { { "pattern", SNURRA_BASS_WALKING }, { "follow", 100 }, { "density", 40 }, { "length", 85 }, { "octaves", 0 }, { "ghosts", 20 }, { "first", 0 }, { "early", 0 }, { "swing", 50 }, { "voice", SNURRA_BASS_FINGER } } },
		S{ snurra_bass_panel::tr("reggae"), { { "pattern", SNURRA_BASS_ONE_DROP }, { "follow", 80 }, { "density", 45 }, { "length", 80 }, { "octaves", 0 }, { "ghosts", 0 }, { "first", 0 }, { "early", 0 }, { "swing", 20 }, { "voice", SNURRA_BASS_FINGER } } },
		S{ snurra_bass_panel::tr("funk"), { { "push", 30 }, { "density", 65 }, { "motion", 60 }, { "tension", 50 }, { "length", 35 }, { "octaves", 20 }, { "ghosts", 60 }, { "first", 100 }, { "early", 50 }, { "swing", 30 }, { "voice", SNURRA_BASS_SLAP } } },
		S{ snurra_bass_panel::tr("hip hop"), { { "push", 60 }, { "density", 25 }, { "motion", 20 }, { "length", 80 }, { "octaves", 0 }, { "ghosts", 0 }, { "first", 70 }, { "early", 20 }, { "swing", 40 }, { "voice", SNURRA_BASS_808 } } },
		S{ snurra_bass_panel::tr("dub"), { { "pattern", SNURRA_BASS_DUB }, { "push", -20 }, { "density", 50 }, { "follow", 30 }, { "motion", 20 }, { "length", 90 }, { "octaves", 0 }, { "ghosts", 0 }, { "first", 0 }, { "early", 0 }, { "swing", 15 }, { "voice", SNURRA_BASS_SYNTH } } },
	};
}
}

snurra_bass_panel::snurra_bass_panel(std::function<snurra_bass_follower *()> follower, QWidget *parent, int number)
        : snurra_follower_panel("bass", number, words(), specs(), [follower] { return follower ? static_cast<snurra_follower *>(follower()) : nullptr; }, parent,
                                instruments(), styles(), patterns()) {}

snurra_bass_params snurra_bass_panel::params() const {
	snurra_bass_params p;
	for (const about_t &about : ABOUT) set_from_knob(p, about.name, value(about.name));
	p.voice = choice();
	p.pattern = pattern();
	return p;
}

void snurra_bass_panel::apply(snurra_follower *follower) {
	static_cast<snurra_bass_follower *>(follower)->set_params(params());
}
