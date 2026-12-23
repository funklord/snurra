#include "snurra/organ_panel.h"

#include <cmath>

namespace {
struct about_t {
	const char *name;
	const char *caption;
	const char *says;
	int least, most;
	bool sound;
};
const about_t ABOUT[] = {
	{ "follow", QT_TRANSLATE_NOOP("snurra_organ_panel", "follow"), QT_TRANSLATE_NOOP("snurra_organ_panel", "Follow: left, the key's own chord throughout; right, each beat's own chord"), 0, 100, false },
	{ "density", QT_TRANSLATE_NOOP("snurra_organ_panel", "busy"), QT_TRANSLATE_NOOP("snurra_organ_panel", "How busy: left, a chord each time the harmony moves, held; right, a stab on every sixteenth"), 0, 100, false },
	{ "push", QT_TRANSLATE_NOOP("snurra_organ_panel", "push"), QT_TRANSLATE_NOOP("snurra_organ_panel", "Push: left, between the beats -- house's off-beat stabs; middle, anywhere; right, on the beats"), -100, 100, false },
	{ "colour", QT_TRANSLATE_NOOP("snurra_organ_panel", "colour"), QT_TRANSLATE_NOOP("snurra_organ_panel", "Colour: left, triads; then sevenths; right, ninths"), 0, 100, false },
	{ "spread", QT_TRANSLATE_NOOP("snurra_organ_panel", "spread"), QT_TRANSLATE_NOOP("snurra_organ_panel", "Spread: left, close; right, open, every other note an octave up"), 0, 100, false },
	{ "smooth", QT_TRANSLATE_NOOP("snurra_organ_panel", "smooth"), QT_TRANSLATE_NOOP("snurra_organ_panel", "Smooth: left, each chord from its root; right, each nearest the one before"), 0, 100, false },
	{ "space", QT_TRANSLATE_NOOP("snurra_organ_panel", "space"), QT_TRANSLATE_NOOP("snurra_organ_panel", "Space: left, over the track's own harmony; right, only where it is quiet"), 0, 100, false },
	{ "length", QT_TRANSLATE_NOOP("snurra_organ_panel", "length"), QT_TRANSLATE_NOOP("snurra_organ_panel", "Length: left, stabs; right, held into the next chord"), 0, 100, false },
	{ "memory", QT_TRANSLATE_NOOP("snurra_organ_panel", "memory"), QT_TRANSLATE_NOOP("snurra_organ_panel", "Memory: left, a new rhythm each bar; right, one kept"), 0, 100, false },
	{ "lowest", QT_TRANSLATE_NOOP("snurra_organ_panel", "low"), QT_TRANSLATE_NOOP("snurra_organ_panel", "How low: the chords' lowest note, C3 to C5"), 48, 72, true },
	{ "rotor", QT_TRANSLATE_NOOP("snurra_organ_panel", "rotor"), QT_TRANSLATE_NOOP("snurra_organ_panel", "Rotor: left, the speaker still; then slow; right, fast"), 0, 100, true },
	{ "percussion", QT_TRANSLATE_NOOP("snurra_organ_panel", "perc"), QT_TRANSLATE_NOOP("snurra_organ_panel", "Percussion: the third harmonic struck with each note, dying"), 0, 100, true },
	{ "click", QT_TRANSLATE_NOOP("snurra_organ_panel", "click"), QT_TRANSLATE_NOOP("snurra_organ_panel", "Click: the key's own click as it falls"), 0, 100, true },
	{ "drive", QT_TRANSLATE_NOOP("snurra_organ_panel", "drive"), QT_TRANSLATE_NOOP("snurra_organ_panel", "Drive: left, clean; right, the amplifier pushed"), 0, 100, true },
	{ "level", QT_TRANSLATE_NOOP("snurra_organ_panel", "level"), QT_TRANSLATE_NOOP("snurra_organ_panel", "Level"), 0, 100, true },
};

float *field(snurra_organ_params &p, const QByteArray &n) {
	snurra_chord_params &c = p.chords;
	return n == "follow"       ? &c.follow
	       : n == "density"    ? &c.density
	       : n == "push"       ? &c.push
	       : n == "colour"     ? &c.colour
	       : n == "spread"     ? &c.spread
	       : n == "smooth"     ? &c.smooth
	       : n == "space"      ? &c.space
	       : n == "length"     ? &c.length
	       : n == "memory"     ? &c.memory
	       : n == "rotor"      ? &p.rotor
	       : n == "percussion" ? &p.percussion
	       : n == "click"      ? &p.click
	       : n == "drive"      ? &p.drive
	       : n == "level"      ? &p.level
	                           : nullptr;
}

int knob_of(snurra_organ_params &p, const char *name) {
	if (QByteArray(name) == "lowest") return p.chords.lowest;
	return int(std::lround(*field(p, name) * 100));
}

std::vector<snurra_follower_panel::knob_spec> specs() {
	snurra_organ_params made;
	std::vector<snurra_follower_panel::knob_spec> all;
	for (const about_t &about : ABOUT)
		all.push_back({ about.name, snurra_organ_panel::tr(about.caption), snurra_organ_panel::tr(about.says), about.least, about.most,
		                knob_of(made, about.name), about.sound });
	return all;
}

snurra_follower_panel::words_t words() {
	return { snurra_organ_panel::tr("organ follower"), snurra_organ_panel::tr("Organ follower on"),
		     snurra_organ_panel::tr("An organ playing the chords of the deck heard most, in its tempo: held, or house's stabs"),
		     snurra_organ_panel::tr("Pressed on a bar's first beat: the organ's bars start there"),
		     snurra_organ_panel::tr("chords"), snurra_organ_panel::tr("sound") };
}

/* In the order of snurra_organ_kind. */
snurra_follower_panel::choice_spec organs() {
	return { "organ", snurra_organ_panel::tr("Organ: which drawbars are out, and how a note sounds"),
		     { { "gospel", snurra_organ_panel::tr("gospel") },
		       { "jazz", snurra_organ_panel::tr("jazz") },
		       { "house", snurra_organ_panel::tr("house stab") },
		       { "full", snurra_organ_panel::tr("full") } } };
}


/* In the order of snurra_chord_pattern; the first the follower's own. */
snurra_follower_panel::choice_spec patterns() {
	return { "pattern", snurra_organ_panel::tr("Pattern: which family of rhythms the knobs shape; the first the follower's own, placed by \"push\""),
		     { { "own", snurra_organ_panel::tr("own rhythm") },
		       { "stabs", snurra_organ_panel::tr("off-beat stabs") },
		       { "skank", snurra_organ_panel::tr("reggae skank") },
		       { "pads", snurra_organ_panel::tr("held pads") },
		       { "comping", snurra_organ_panel::tr("comping") },
		       { "arpeggio", snurra_organ_panel::tr("arpeggio") },
		       { "pump", snurra_organ_panel::tr("pumping eighths") } } };
}

std::vector<snurra_follower_panel::style_spec> styles() {
	using S = snurra_follower_panel::style_spec;
	return {
		S{ snurra_organ_panel::tr("gospel, held"), { { "density", 10 }, { "push", 0 }, { "colour", 50 }, { "spread", 30 }, { "length", 95 }, { "rotor", 40 }, { "percussion", 40 }, { "organ", SNURRA_ORGAN_GOSPEL } } },
		S{ snurra_organ_panel::tr("house stabs"), { { "density", 25 }, { "push", -100 }, { "colour", 60 }, { "spread", 20 }, { "length", 30 }, { "rotor", 0 }, { "percussion", 20 }, { "organ", SNURRA_ORGAN_HOUSE } } },
		S{ snurra_organ_panel::tr("jazz comping"), { { "density", 35 }, { "push", 30 }, { "colour", 90 }, { "spread", 40 }, { "length", 50 }, { "rotor", 20 }, { "percussion", 80 }, { "organ", SNURRA_ORGAN_JAZZ } } },
		S{ snurra_organ_panel::tr("reggae bubble"), { { "pattern", SNURRA_CHORD_SKANK }, { "density", 40 }, { "colour", 20 }, { "spread", 0 }, { "length", 30 }, { "rotor", 10 }, { "percussion", 60 }, { "organ", SNURRA_ORGAN_JAZZ } } },
		S{ snurra_organ_panel::tr("soul, Charleston"), { { "pattern", SNURRA_CHORD_COMPING }, { "density", 20 }, { "colour", 70 }, { "spread", 30 }, { "length", 60 }, { "rotor", 50 }, { "percussion", 50 }, { "organ", SNURRA_ORGAN_GOSPEL } } },
		S{ snurra_organ_panel::tr("rave stabs"), { { "pattern", SNURRA_CHORD_STABS }, { "density", 20 }, { "colour", 60 }, { "spread", 30 }, { "length", 30 }, { "rotor", 0 }, { "percussion", 30 }, { "drive", 60 }, { "organ", SNURRA_ORGAN_HOUSE } } },
		S{ snurra_organ_panel::tr("church pads"), { { "pattern", SNURRA_CHORD_PADS }, { "colour", 40 }, { "spread", 60 }, { "smooth", 100 }, { "rotor", 30 }, { "percussion", 0 }, { "click", 0 }, { "organ", SNURRA_ORGAN_FULL } } },
	};
}
}

snurra_organ_panel::snurra_organ_panel(std::function<snurra_organ_follower *()> follower, QWidget *parent, int number)
        : snurra_follower_panel("organ", number, words(), specs(), [follower] { return follower ? static_cast<snurra_follower *>(follower()) : nullptr; },
                                parent, organs(), styles(), patterns()) {}

snurra_organ_params snurra_organ_panel::params() const {
	snurra_organ_params p;
	for (const about_t &about : ABOUT) {
		if (QByteArray(about.name) == "lowest") p.chords.lowest = value(about.name);
		else *field(p, about.name) = float(value(about.name)) / 100.0f;
	}
	p.organ = choice();
	p.chords.pattern = pattern();
	return p;
}

void snurra_organ_panel::apply(snurra_follower *follower) {
	static_cast<snurra_organ_follower *>(follower)->set_params(params());
}
