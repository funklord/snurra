#include "snurra/guitar_panel.h"

#include <cmath>

namespace {
/* Each knob: its name for settings and controllers, its words, its range
 * in hundredths, and whether it is the sound's. */
struct about_t {
	const char *name;
	const char *caption;
	const char *says;
	int least, most;
	bool sound;
};
const about_t ABOUT[] = {
	{ "follow", QT_TRANSLATE_NOOP("snurra_guitar_panel", "follow"), QT_TRANSLATE_NOOP("snurra_guitar_panel", "Follow: left, the key's own chord throughout; right, each beat's own chord"), 0, 100, false },
	{ "density", QT_TRANSLATE_NOOP("snurra_guitar_panel", "busy"), QT_TRANSLATE_NOOP("snurra_guitar_panel", "How busy: left, a stroke a bar; right, every sixteenth -- the hand never stops"), 0, 100, false },
	{ "push", QT_TRANSLATE_NOOP("snurra_guitar_panel", "push"), QT_TRANSLATE_NOOP("snurra_guitar_panel", "Push: left, the accents between the beats (off-beat chops); middle, even; right, on the beats"), -100, 100, false },
	{ "mute", QT_TRANSLATE_NOOP("snurra_guitar_panel", "mute"), QT_TRANSLATE_NOOP("snurra_guitar_panel", "Mute: right, the strokes off the accents muted to a scratch -- disco's chicken scratch"), 0, 100, false },
	{ "colour", QT_TRANSLATE_NOOP("snurra_guitar_panel", "colour"), QT_TRANSLATE_NOOP("snurra_guitar_panel", "Colour: left, triads; then sevenths; right, ninths"), 0, 100, false },
	{ "position", QT_TRANSLATE_NOOP("snurra_guitar_panel", "high"), QT_TRANSLATE_NOOP("snurra_guitar_panel", "High: left, low on the neck; right, small bright chords high up"), 0, 100, false },
	{ "pick", QT_TRANSLATE_NOOP("snurra_guitar_panel", "pick"), QT_TRANSLATE_NOOP("snurra_guitar_panel", "Pick: left, strummed chords; right, a note a stroke, up and down -- an arpeggio"), 0, 100, false },
	{ "length", QT_TRANSLATE_NOOP("snurra_guitar_panel", "length"), QT_TRANSLATE_NOOP("snurra_guitar_panel", "Length: left, chopped short; right, ringing into the next stroke"), 0, 100, false },
	{ "swing", QT_TRANSLATE_NOOP("snurra_guitar_panel", "swing"), QT_TRANSLATE_NOOP("snurra_guitar_panel", "Swing: right, the off sixteenths late, up to a triplet's shuffle"), 0, 100, false },
	{ "space", QT_TRANSLATE_NOOP("snurra_guitar_panel", "space"), QT_TRANSLATE_NOOP("snurra_guitar_panel", "Space: left, over the track's own harmony; right, only where it is quiet"), 0, 100, false },
	{ "memory", QT_TRANSLATE_NOOP("snurra_guitar_panel", "memory"), QT_TRANSLATE_NOOP("snurra_guitar_panel", "Memory: left, a new pattern each bar; right, one kept"), 0, 100, false },
	{ "tone", QT_TRANSLATE_NOOP("snurra_guitar_panel", "tone"), QT_TRANSLATE_NOOP("snurra_guitar_panel", "Tone: left, dark and round; right, bright and long ringing"), 0, 100, true },
	{ "wah", QT_TRANSLATE_NOOP("snurra_guitar_panel", "wah"), QT_TRANSLATE_NOOP("snurra_guitar_panel", "Wah: how far a filter sweeps up with each stroke"), 0, 100, true },
	{ "attack", QT_TRANSLATE_NOOP("snurra_guitar_panel", "attack"), QT_TRANSLATE_NOOP("snurra_guitar_panel", "Attack: left, a thumb's soft touch; right, a pick's hard edge"), 0, 100, true },
	{ "level", QT_TRANSLATE_NOOP("snurra_guitar_panel", "level"), QT_TRANSLATE_NOOP("snurra_guitar_panel", "Level"), 0, 100, true },
};

float *field(snurra_guitar_params &p, const QByteArray &n) {
	return n == "follow"     ? &p.follow
	       : n == "density"  ? &p.density
	       : n == "push"     ? &p.push
	       : n == "mute"     ? &p.mute
	       : n == "colour"   ? &p.colour
	       : n == "position" ? &p.position
	       : n == "pick"     ? &p.pick
	       : n == "length"   ? &p.length
	       : n == "swing"    ? &p.swing
	       : n == "space"    ? &p.space
	       : n == "memory"   ? &p.memory
	       : n == "tone"     ? &p.tone
	       : n == "wah"      ? &p.wah
	       : n == "attack"   ? &p.attack
	       : n == "level"    ? &p.level
	                         : nullptr;
}

std::vector<snurra_follower_panel::knob_spec> specs() {
	snurra_guitar_params made;
	std::vector<snurra_follower_panel::knob_spec> all;
	for (const about_t &about : ABOUT)
		all.push_back({ about.name, snurra_guitar_panel::tr(about.caption), snurra_guitar_panel::tr(about.says), about.least, about.most,
		                int(std::lround(*field(made, about.name) * 100)), about.sound });
	return all;
}

snurra_follower_panel::words_t words() {
	return { snurra_guitar_panel::tr("guitar follower"), snurra_guitar_panel::tr("Guitar follower on"),
		     snurra_guitar_panel::tr("A guitar playing the chords of the deck heard most, in its tempo: disco's scratch, chops, stabs or arpeggios"),
		     snurra_guitar_panel::tr("Pressed on a bar's first beat: the guitar's bars start there"),
		     snurra_guitar_panel::tr("playing"), snurra_guitar_panel::tr("sound") };
}

/* In the order of snurra_guitar_pattern; the first the follower's own. */
snurra_follower_panel::choice_spec patterns() {
	return { "pattern", snurra_guitar_panel::tr("Pattern: which family of strokes the knobs shape; the first the hand's own, accented by \"push\""),
		     { { "own", snurra_guitar_panel::tr("own strokes") },
		       { "skank", snurra_guitar_panel::tr("reggae skank") },
		       { "strum", snurra_guitar_panel::tr("strummed eighths") },
		       { "power", snurra_guitar_panel::tr("power chords") },
		       { "funk", snurra_guitar_panel::tr("funk sixteenths") },
		       { "arpeggio", snurra_guitar_panel::tr("arpeggio") } } };
}

/* Styles, the presets: a pattern and knobs set together, each then the
 * person's to move; "pattern" its place in the list. */
std::vector<snurra_follower_panel::style_spec> styles() {
	using S = snurra_follower_panel::style_spec;
	return {
		/* Nile Rodgers' sixteenths: the hand never stops, most strokes a
		 * scratch, the off-beats ringing, small chords high up. */
		S{ snurra_guitar_panel::tr("disco scratch"), { { "density", 100 }, { "push", -40 }, { "mute", 75 }, { "colour", 70 }, { "position", 80 }, { "pick", 0 }, { "length", 20 }, { "swing", 0 }, { "wah", 20 } } },
		S{ snurra_guitar_panel::tr("funk chops"), { { "density", 60 }, { "push", 20 }, { "mute", 50 }, { "colour", 80 }, { "position", 60 }, { "pick", 0 }, { "length", 15 }, { "swing", 30 }, { "wah", 60 } } },
		S{ snurra_guitar_panel::tr("house stabs"), { { "density", 20 }, { "push", -100 }, { "mute", 0 }, { "colour", 70 }, { "position", 60 }, { "pick", 0 }, { "length", 35 }, { "swing", 0 }, { "wah", 10 } } },
		S{ snurra_guitar_panel::tr("arpeggio"), { { "density", 75 }, { "push", 0 }, { "mute", 0 }, { "colour", 50 }, { "position", 40 }, { "pick", 100 }, { "length", 90 }, { "swing", 0 }, { "wah", 0 } } },
		S{ snurra_guitar_panel::tr("reggae"), { { "pattern", SNURRA_GUITAR_SKANK }, { "density", 40 }, { "mute", 40 }, { "colour", 20 }, { "position", 80 }, { "pick", 0 }, { "length", 30 }, { "swing", 15 }, { "wah", 0 } } },
		S{ snurra_guitar_panel::tr("pop strum"), { { "pattern", SNURRA_GUITAR_STRUM }, { "density", 60 }, { "mute", 20 }, { "colour", 30 }, { "position", 20 }, { "pick", 0 }, { "length", 80 }, { "swing", 0 }, { "wah", 0 } } },
		S{ snurra_guitar_panel::tr("rock"), { { "pattern", SNURRA_GUITAR_POWER }, { "density", 50 }, { "mute", 0 }, { "colour", 0 }, { "position", 0 }, { "pick", 0 }, { "length", 60 }, { "swing", 0 }, { "wah", 0 }, { "tone", 70 } } },
		S{ snurra_guitar_panel::tr("funk, sixteenths"), { { "pattern", SNURRA_GUITAR_FUNK }, { "density", 90 }, { "mute", 85 }, { "colour", 80 }, { "position", 70 }, { "pick", 0 }, { "length", 20 }, { "swing", 25 }, { "wah", 70 } } },
		S{ snurra_guitar_panel::tr("folk picking"), { { "pattern", SNURRA_GUITAR_ARPEGGIO }, { "density", 50 }, { "mute", 0 }, { "colour", 40 }, { "position", 10 }, { "length", 95 }, { "swing", 0 }, { "wah", 0 } } },
	};
}
}

snurra_guitar_panel::snurra_guitar_panel(std::function<snurra_guitar_follower *()> follower, QWidget *parent, int number)
        : snurra_follower_panel("guitar", number, words(), specs(), [follower] { return follower ? static_cast<snurra_follower *>(follower()) : nullptr; },
                                parent, {}, styles(), patterns()) {}

snurra_guitar_params snurra_guitar_panel::params() const {
	snurra_guitar_params p;
	for (const about_t &about : ABOUT) *field(p, about.name) = float(value(about.name)) / 100.0f;
	p.pattern = pattern();
	return p;
}

void snurra_guitar_panel::apply(snurra_follower *follower) {
	static_cast<snurra_guitar_follower *>(follower)->set_params(params());
}
