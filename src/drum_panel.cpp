#include "snurra/drum_panel.h"

#ifdef CONFIG_SNURRA_FX
#include "snurra/drum_sounds.h"
#endif

#include <algorithm>
#include <cmath>

namespace {
/* Each knob: its name for settings and controllers, its words, its range
 * in hundredths (the tone in hundredths of an octave either way). */
struct about_t {
	const char *name;
	const char *caption;
	const char *says;
	int least, most;
	bool sound;
};
const about_t ABOUT[] = {
	{ "follow", QT_TRANSLATE_NOOP("snurra_drum_panel", "follow"), QT_TRANSLATE_NOOP("snurra_drum_panel", "Follow: left, a groove of its own; right, the track's own drums' pattern, doubled"), 0, 100, false },
	{ "density", QT_TRANSLATE_NOOP("snurra_drum_panel", "busy"), QT_TRANSLATE_NOOP("snurra_drum_panel", "How busy: left, a kick and a snare a bar; right, every sixteenth's hat and a busy kick and snare"), 0, 100, false },
	{ "broken", QT_TRANSLATE_NOOP("snurra_drum_panel", "broken"), QT_TRANSLATE_NOOP("snurra_drum_panel", "Broken: left, four on the floor; right, a broken beat, its kicks off the beat"), 0, 100, false },
	{ "swing", QT_TRANSLATE_NOOP("snurra_drum_panel", "swing"), QT_TRANSLATE_NOOP("snurra_drum_panel", "Swing: left, straight; right, the off sixteenths late, a triplet's shuffle"), 0, 100, false },
	{ "space", QT_TRANSLATE_NOOP("snurra_drum_panel", "space"), QT_TRANSLATE_NOOP("snurra_drum_panel", "Space: left, over the track's own drums; right, only where they are quiet, an answer"), 0, 100, false },
	{ "ghost", QT_TRANSLATE_NOOP("snurra_drum_panel", "ghost"), QT_TRANSLATE_NOOP("snurra_drum_panel", "Ghost: quiet snare notes between the main ones"), 0, 100, false },
	{ "fill", QT_TRANSLATE_NOOP("snurra_drum_panel", "fill"), QT_TRANSLATE_NOOP("snurra_drum_panel", "Fill: left, none; right, the phrase's last half bar a snare roll"), 0, 100, false },
	{ "memory", QT_TRANSLATE_NOOP("snurra_drum_panel", "memory"), QT_TRANSLATE_NOOP("snurra_drum_panel", "Memory: left, a new pattern each phrase and bars varied; right, one pattern kept"), 0, 100, false },
	{ "phrase", QT_TRANSLATE_NOOP("snurra_drum_panel", "phrase"), QT_TRANSLATE_NOOP("snurra_drum_panel", "Phrase: one bar, two or four; a fill ends each"), 0, 2, false },
	{ "tone", QT_TRANSLATE_NOOP("snurra_drum_panel", "tone"), QT_TRANSLATE_NOOP("snurra_drum_panel", "Tone: the drums' pitch, an octave down to an octave up"), -100, 100, true },
	{ "clap", QT_TRANSLATE_NOOP("snurra_drum_panel", "clap"), QT_TRANSLATE_NOOP("snurra_drum_panel", "Clap: left, a snare; right, a clap"), 0, 100, true },
	{ "kick", QT_TRANSLATE_NOOP("snurra_drum_panel", "kick"), QT_TRANSLATE_NOOP("snurra_drum_panel", "The kick's level"), 0, 100, true },
	{ "snare", QT_TRANSLATE_NOOP("snurra_drum_panel", "snare"), QT_TRANSLATE_NOOP("snurra_drum_panel", "The snare's level"), 0, 100, true },
	{ "hat", QT_TRANSLATE_NOOP("snurra_drum_panel", "hat"), QT_TRANSLATE_NOOP("snurra_drum_panel", "The hats' level"), 0, 100, true },
	{ "level", QT_TRANSLATE_NOOP("snurra_drum_panel", "level"), QT_TRANSLATE_NOOP("snurra_drum_panel", "Level"), 0, 100, true },
};

/* A parameter's value as a knob's, and back. */
int knob_of(const snurra_drum_params &p, const char *name) {
	const QByteArray n(name);
	if (n == "phrase") return p.phrase >= 4 ? 2 : p.phrase >= 2 ? 1 : 0;
	if (n == "tone") return int(std::lround(std::log2(std::clamp(p.tone, 0.5f, 2.0f)) * 100));
	const float v = n == "follow"    ? p.follow
	                : n == "density" ? p.density
	                : n == "broken"  ? p.broken
	                : n == "swing"   ? p.swing
	                : n == "space"   ? p.space
	                : n == "ghost"   ? p.ghost
	                : n == "fill"    ? p.fill
	                : n == "memory"  ? p.memory
	                : n == "clap"    ? p.clap
	                : n == "kick"    ? p.kick
	                : n == "snare"   ? p.snare
	                : n == "hat"     ? p.hat
	                                 : p.level;
	return int(std::lround(v * 100));
}

void set_from_knob(snurra_drum_params &p, const char *name, int value) {
	const QByteArray n(name);
	const float v = float(value) / 100.0f;
	if (n == "phrase") p.phrase = 1 << std::clamp(value, 0, 2);
	else if (n == "tone") p.tone = std::pow(2.0f, v);
	else if (n == "follow") p.follow = v;
	else if (n == "density") p.density = v;
	else if (n == "broken") p.broken = v;
	else if (n == "swing") p.swing = v;
	else if (n == "space") p.space = v;
	else if (n == "ghost") p.ghost = v;
	else if (n == "fill") p.fill = v;
	else if (n == "memory") p.memory = v;
	else if (n == "clap") p.clap = v;
	else if (n == "kick") p.kick = v;
	else if (n == "snare") p.snare = v;
	else if (n == "hat") p.hat = v;
	else if (n == "level") p.level = v;
}

std::vector<snurra_follower_panel::knob_spec> specs() {
	const snurra_drum_params made;
	std::vector<snurra_follower_panel::knob_spec> all;
	for (const about_t &about : ABOUT)
		all.push_back({ about.name, snurra_drum_panel::tr(about.caption), snurra_drum_panel::tr(about.says), about.least, about.most,
		                knob_of(made, about.name), about.sound });
	return all;
}

snurra_follower_panel::words_t words() {
	return { snurra_drum_panel::tr("drum follower"), snurra_drum_panel::tr("Drum follower on"),
		     snurra_drum_panel::tr("Drums played with the deck heard most, in its tempo, doubling or answering its own"),
		     snurra_drum_panel::tr("Pressed on a bar's first beat: the drums' bars and phrases start there"),
		     snurra_drum_panel::tr("pattern"), snurra_drum_panel::tr("sound") };
}

/* In the order of snurra_drum_kit. */
snurra_follower_panel::choice_spec kits() {
	return { "kit", snurra_drum_panel::tr("Kit: which drums play; a sound of your own for a drum pad plays in every kit"),
		     { { "electro", snurra_drum_panel::tr("electro") },
		       { "808", snurra_drum_panel::tr("808") },
		       { "909", snurra_drum_panel::tr("909") },
		       { "boom_bap", snurra_drum_panel::tr("boom bap") } } };
}

/* In the order of snurra_drum_pattern; the first the follower's own. */
snurra_follower_panel::choice_spec patterns() {
	return { "pattern", snurra_drum_panel::tr("Pattern: which family of grooves the knobs shape; the first the follower's own, four on the floor broken by \"broken\""),
		     { { "own", snurra_drum_panel::tr("own groove") },
		       { "house", snurra_drum_panel::tr("house") },
		       { "breakbeat", snurra_drum_panel::tr("breakbeat") },
		       { "garage", snurra_drum_panel::tr("two-step garage") },
		       { "half_time", snurra_drum_panel::tr("half time") },
		       { "trap", snurra_drum_panel::tr("trap") },
		       { "clave", snurra_drum_panel::tr("son clave 3-2") },
		       { "dembow", snurra_drum_panel::tr("dembow") },
		       { "dnb", snurra_drum_panel::tr("drum and bass") },
		       { "rock", snurra_drum_panel::tr("rock backbeat") } } };
}

/* Presets: a pattern and the knobs that make it, each then the person's
 * to move. Knobs in hundredths; "kit" and "pattern" places in their
 * lists. */
std::vector<snurra_follower_panel::style_spec> styles() {
	using S = snurra_follower_panel::style_spec;
	return {
		S{ snurra_drum_panel::tr("deep house"), { { "pattern", SNURRA_DRUM_HOUSE }, { "follow", 20 }, { "density", 40 }, { "broken", 0 }, { "swing", 15 }, { "ghost", 10 }, { "fill", 20 }, { "memory", 90 }, { "kit", SNURRA_DRUM_KIT_909 } } },
		S{ snurra_drum_panel::tr("techno"), { { "pattern", SNURRA_DRUM_HOUSE }, { "follow", 10 }, { "density", 60 }, { "broken", 0 }, { "swing", 0 }, { "ghost", 0 }, { "fill", 10 }, { "memory", 100 }, { "kit", SNURRA_DRUM_KIT_909 } } },
		S{ snurra_drum_panel::tr("disco"), { { "pattern", SNURRA_DRUM_HOUSE }, { "follow", 30 }, { "density", 90 }, { "broken", 0 }, { "swing", 10 }, { "ghost", 20 }, { "fill", 40 }, { "memory", 80 }, { "kit", SNURRA_DRUM_KIT_ELECTRO } } },
		S{ snurra_drum_panel::tr("funk"), { { "pattern", SNURRA_DRUM_OWN }, { "follow", 40 }, { "density", 65 }, { "broken", 60 }, { "swing", 35 }, { "ghost", 70 }, { "fill", 40 }, { "memory", 70 }, { "kit", SNURRA_DRUM_KIT_BOOM_BAP } } },
		S{ snurra_drum_panel::tr("breaks"), { { "pattern", SNURRA_DRUM_BREAKBEAT }, { "follow", 20 }, { "density", 45 }, { "broken", 0 }, { "swing", 20 }, { "ghost", 40 }, { "fill", 30 }, { "memory", 80 }, { "kit", SNURRA_DRUM_KIT_BOOM_BAP } } },
		S{ snurra_drum_panel::tr("hip hop"), { { "pattern", SNURRA_DRUM_OWN }, { "follow", 30 }, { "density", 35 }, { "broken", 80 }, { "swing", 55 }, { "ghost", 30 }, { "fill", 20 }, { "memory", 90 }, { "kit", SNURRA_DRUM_KIT_BOOM_BAP } } },
		S{ snurra_drum_panel::tr("garage"), { { "pattern", SNURRA_DRUM_GARAGE }, { "follow", 20 }, { "density", 50 }, { "broken", 0 }, { "swing", 60 }, { "ghost", 30 }, { "fill", 30 }, { "memory", 80 }, { "kit", SNURRA_DRUM_KIT_909 } } },
		S{ snurra_drum_panel::tr("dub"), { { "pattern", SNURRA_DRUM_HALF_TIME }, { "follow", 10 }, { "density", 30 }, { "broken", 0 }, { "swing", 25 }, { "ghost", 20 }, { "fill", 15 }, { "memory", 100 }, { "kit", SNURRA_DRUM_KIT_BOOM_BAP } } },
		S{ snurra_drum_panel::tr("trap"), { { "pattern", SNURRA_DRUM_TRAP }, { "follow", 10 }, { "density", 50 }, { "broken", 0 }, { "swing", 0 }, { "ghost", 0 }, { "fill", 20 }, { "memory", 70 }, { "kit", SNURRA_DRUM_KIT_808 } } },
		S{ snurra_drum_panel::tr("latin"), { { "pattern", SNURRA_DRUM_CLAVE }, { "follow", 20 }, { "density", 45 }, { "broken", 0 }, { "swing", 0 }, { "ghost", 10 }, { "fill", 20 }, { "memory", 100 }, { "kit", SNURRA_DRUM_KIT_ELECTRO } } },
		S{ snurra_drum_panel::tr("reggaeton"), { { "pattern", SNURRA_DRUM_DEMBOW }, { "follow", 10 }, { "density", 40 }, { "broken", 0 }, { "swing", 0 }, { "ghost", 0 }, { "fill", 20 }, { "memory", 100 }, { "kit", SNURRA_DRUM_KIT_808 } } },
		S{ snurra_drum_panel::tr("drum and bass"), { { "pattern", SNURRA_DRUM_DNB }, { "follow", 20 }, { "density", 55 }, { "broken", 0 }, { "swing", 0 }, { "ghost", 50 }, { "fill", 30 }, { "memory", 80 }, { "kit", SNURRA_DRUM_KIT_BOOM_BAP } } },
		S{ snurra_drum_panel::tr("rock"), { { "pattern", SNURRA_DRUM_ROCK }, { "follow", 20 }, { "density", 45 }, { "broken", 0 }, { "swing", 0 }, { "ghost", 20 }, { "fill", 50 }, { "memory", 90 }, { "kit", SNURRA_DRUM_KIT_BOOM_BAP } } },
	};
}
}

snurra_drum_panel::snurra_drum_panel(std::function<snurra_drum_follower *()> follower, QWidget *parent, int number)
        : snurra_follower_panel("drum", number, words(), specs(), [follower] { return follower ? static_cast<snurra_follower *>(follower()) : nullptr; }, parent,
                                kits(), styles(), patterns()) {}

snurra_drum_params snurra_drum_panel::params() const {
	snurra_drum_params p;
	for (const about_t &about : ABOUT) set_from_knob(p, about.name, value(about.name));
	p.kit = choice();
	p.pattern = pattern();
	return p;
}

void snurra_drum_take_pad_sounds(snurra_drum_follower *drums, QObject *context) {
	if (!drums) return;
#ifndef CONFIG_SNURRA_FX
	/* Built without effects: no pads, no sounds of one's own. */
	(void)context;
#else
	auto give = [drums] {
		const snurra_drum_sounds &all = snurra_drum_sounds::all();
		drums->set_sample(SNURRA_DRUM_KICK, all.sound(snurra_fx::kick));
		drums->set_sample(SNURRA_DRUM_SNARE, all.sound(snurra_fx::snare));
		drums->set_sample(SNURRA_DRUM_HAT, all.sound(snurra_fx::hat));
	};
	give();
	QObject::connect(&snurra_drum_sounds::all(), &snurra_drum_sounds::changed, context, give);
#endif
}

void snurra_drum_panel::apply(snurra_follower *follower) {
	static_cast<snurra_drum_follower *>(follower)->set_params(params());
}
