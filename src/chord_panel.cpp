#include "snurra/chord_panel.h"

#include <cmath>

namespace {
/* Each knob: its name for settings and controllers, its words, its range
 * in hundredths (the lowest note in semitones). */
struct about_t {
	const char *name;
	const char *caption;
	const char *says;
	int least, most;
	bool sound;
};
const about_t ABOUT[] = {
	{ "follow", QT_TRANSLATE_NOOP("snurra_chord_panel", "follow"), QT_TRANSLATE_NOOP("snurra_chord_panel", "Follow: left, the key's own chord throughout; right, each beat's own chord"), 0, 100, false },
	{ "density", QT_TRANSLATE_NOOP("snurra_chord_panel", "busy"), QT_TRANSLATE_NOOP("snurra_chord_panel", "How busy: left, a chord each time the harmony moves, held; right, a stab on every sixteenth"), 0, 100, false },
	{ "push", QT_TRANSLATE_NOOP("snurra_chord_panel", "push"), QT_TRANSLATE_NOOP("snurra_chord_panel", "Push: left, between the beats (off-beat stabs); middle, anywhere; right, on the beats"), -100, 100, false },
	{ "colour", QT_TRANSLATE_NOOP("snurra_chord_panel", "colour"), QT_TRANSLATE_NOOP("snurra_chord_panel", "Colour: left, triads; then sevenths; right, ninths"), 0, 100, false },
	{ "spread", QT_TRANSLATE_NOOP("snurra_chord_panel", "spread"), QT_TRANSLATE_NOOP("snurra_chord_panel", "Spread: left, close, within an octave; right, open, every other note an octave up"), 0, 100, false },
	{ "smooth", QT_TRANSLATE_NOOP("snurra_chord_panel", "smooth"), QT_TRANSLATE_NOOP("snurra_chord_panel", "Smooth: left, each chord from its root, moving as a block; right, each nearest the one before"), 0, 100, false },
	{ "space", QT_TRANSLATE_NOOP("snurra_chord_panel", "space"), QT_TRANSLATE_NOOP("snurra_chord_panel", "Space: left, over the track's own harmony; right, only where it is quiet, an answer"), 0, 100, false },
	{ "length", QT_TRANSLATE_NOOP("snurra_chord_panel", "length"), QT_TRANSLATE_NOOP("snurra_chord_panel", "Length: left, stabs; right, held into the next chord"), 0, 100, false },
	{ "memory", QT_TRANSLATE_NOOP("snurra_chord_panel", "memory"), QT_TRANSLATE_NOOP("snurra_chord_panel", "Memory: left, a new rhythm each bar; right, one kept"), 0, 100, false },
	{ "lowest", QT_TRANSLATE_NOOP("snurra_chord_panel", "low"), QT_TRANSLATE_NOOP("snurra_chord_panel", "How low: the chords' lowest note, C3 to C5"), 48, 72, true },
	{ "attack", QT_TRANSLATE_NOOP("snurra_chord_panel", "attack"), QT_TRANSLATE_NOOP("snurra_chord_panel", "Attack: left, struck; right, a swell of two seconds"), 0, 100, true },
	{ "release", QT_TRANSLATE_NOOP("snurra_chord_panel", "release"), QT_TRANSLATE_NOOP("snurra_chord_panel", "Release: how long a chord rings when let go"), 0, 100, true },
	{ "bright", QT_TRANSLATE_NOOP("snurra_chord_panel", "bright"), QT_TRANSLATE_NOOP("snurra_chord_panel", "Bright: left, dark; right, open"), 0, 100, true },
	{ "width", QT_TRANSLATE_NOOP("snurra_chord_panel", "width"), QT_TRANSLATE_NOOP("snurra_chord_panel", "Width: left, one voice in the middle; right, detuned and wide"), 0, 100, true },
	{ "level", QT_TRANSLATE_NOOP("snurra_chord_panel", "level"), QT_TRANSLATE_NOOP("snurra_chord_panel", "Level"), 0, 100, true },
};

/* A parameter's value as a knob's, and back. */
int knob_of(const snurra_chord_params &p, const char *name) {
	const QByteArray n(name);
	if (n == "lowest") return p.lowest;
	const float v = n == "follow"    ? p.follow
	                : n == "density" ? p.density
	                : n == "push"    ? p.push
	                : n == "colour"  ? p.colour
	                : n == "spread"  ? p.spread
	                : n == "smooth"  ? p.smooth
	                : n == "space"   ? p.space
	                : n == "length"  ? p.length
	                : n == "memory"  ? p.memory
	                : n == "attack"  ? p.attack
	                : n == "release" ? p.release
	                : n == "bright"  ? p.bright
	                : n == "width"   ? p.width
	                                 : p.level;
	return int(std::lround(v * 100));
}

void set_from_knob(snurra_chord_params &p, const char *name, int value) {
	const QByteArray n(name);
	const float v = float(value) / 100.0f;
	if (n == "lowest") p.lowest = value;
	else if (n == "follow") p.follow = v;
	else if (n == "density") p.density = v;
	else if (n == "push") p.push = v;
	else if (n == "colour") p.colour = v;
	else if (n == "spread") p.spread = v;
	else if (n == "smooth") p.smooth = v;
	else if (n == "space") p.space = v;
	else if (n == "length") p.length = v;
	else if (n == "memory") p.memory = v;
	else if (n == "attack") p.attack = v;
	else if (n == "release") p.release = v;
	else if (n == "bright") p.bright = v;
	else if (n == "width") p.width = v;
	else if (n == "level") p.level = v;
}

std::vector<snurra_follower_panel::knob_spec> specs() {
	const snurra_chord_params made;
	std::vector<snurra_follower_panel::knob_spec> all;
	for (const about_t &about : ABOUT)
		all.push_back({ about.name, snurra_chord_panel::tr(about.caption), snurra_chord_panel::tr(about.says), about.least, about.most,
		                knob_of(made, about.name), about.sound });
	return all;
}

snurra_follower_panel::words_t words() {
	return { snurra_chord_panel::tr("synth pad follower"), snurra_chord_panel::tr("Synth pad follower on"),
		     snurra_chord_panel::tr("A synth pad playing the chords of the deck heard most, in its tempo, held or in stabs"),
		     snurra_chord_panel::tr("Pressed on a bar's first beat: the pad's bars start there"),
		     snurra_chord_panel::tr("chords"), snurra_chord_panel::tr("sound") };
}
}

snurra_chord_panel::snurra_chord_panel(std::function<snurra_chord_follower *()> follower, QWidget *parent, int number)
        : snurra_follower_panel("chord", number, words(), specs(), [follower] { return follower ? static_cast<snurra_follower *>(follower()) : nullptr; }, parent) {}

snurra_chord_params snurra_chord_panel::params() const {
	snurra_chord_params p;
	for (const about_t &about : ABOUT) set_from_knob(p, about.name, value(about.name));
	return p;
}

void snurra_chord_panel::apply(snurra_follower *follower) {
	static_cast<snurra_chord_follower *>(follower)->set_params(params());
}
