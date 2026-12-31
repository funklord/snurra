/*
 * What the followers' patterns do to a tune, as the catchiness meter has
 * it (project.md #patterns-judged; the holder, 2026-12-31: "We need to
 * make the existing ones work better before we add more, possibly by using
 * the catchiness evaluator to eliminate poor patterns").
 */
#include <QTest>
#include <QFileInfo>

#include <cmath>
#include <cstdio>
#include <memory>

#include "snurra/balance.h"
#include "snurra/bass_follower.h"
#include "snurra/beats.h"
#include "snurra/chord_follower.h"
#include "snurra/drum_follower.h"
#include "snurra/guitar_follower.h"
#include "snurra/source.h"
#include "snurra/year.h"

namespace {
constexpr int RATE = 48000;

/* How loud a part is put under the tune: as a follower's fader has it when
 * it is heard and does not cover it. */
constexpr double UNDER_DB = -9;

/* Sound held in memory, read as a source. */
class held_source : public snurra_source {
public:
	explicit held_source(const std::vector<float> &sound) : m_sound(sound) {}
	int read(float *out, int frames) override {
		const int64_t here = std::min<int64_t>(frames, length() - m_at);
		std::copy_n(m_sound.data() + 2 * m_at, 2 * here, out);
		m_at += here;
		return int(here);
	}
	bool at_end() const override { return m_at >= length(); }
	void seek(int64_t frame) override { m_at = std::clamp<int64_t>(frame, 0, length()); }
	int64_t position() const override { return m_at; }
	int64_t length() const override { return int64_t(m_sound.size() / 2); }

private:
	const std::vector<float> &m_sound;
	int64_t m_at = 0;
};

struct judged_t {
	int catchy = -1;
	snurra_catchy_parts parts;
	float fault = 0;
};
judged_t judged(const std::vector<float> &sound) {
	judged_t got;
	held_source source(sound);
	const snurra_beat_grid grid = snurra_find_beats(source, RATE);
	snurra_band_ear ear(RATE, 1000);
	std::vector<float> mono(sound.size() / 2);
	for (size_t i = 0; i < mono.size(); ++i) mono[i] = (sound[2 * i] + sound[2 * i + 1]) / 2;
	ear.put(mono.data(), mono.size());
	const snurra_balance balance = snurra_balance_of(ear.heard());
	got.fault = balance.fault;
	got.catchy = snurra_catchiness(grid, -1, &got.parts, -1, -1, -1, snurra_balance_part(balance));
	return got;
}

/* A knob by its name; false where this follower has none of it. */
#define KNOB(name) \
	template<typename params_t> auto knob_##name(params_t &p, float to, int) -> decltype(p.name = to, bool()) { \
		p.name = to; \
		return true; \
	} \
	template<typename params_t> bool knob_##name(params_t &, float, long) { return false; }
KNOB(follow) KNOB(density) KNOB(memory) KNOB(space) KNOB(push) KNOB(motion) KNOB(tension) KNOB(mute) KNOB(length) KNOB(colour) KNOB(position)
KNOB(tone) KNOB(wah) KNOB(attack) KNOB(ghost) KNOB(fill) KNOB(broken) KNOB(hat) KNOB(snare) KNOB(kick) KNOB(clap) KNOB(spread) KNOB(smooth)
#undef KNOB
template<typename params_t> bool set_knob(params_t &p, const QString &name, float to) {
#define KNOB(one) if (name == QLatin1String(#one)) return knob_##one(p, to, 0);
	KNOB(follow) KNOB(density) KNOB(memory) KNOB(space) KNOB(push) KNOB(motion) KNOB(tension) KNOB(mute) KNOB(length) KNOB(colour) KNOB(position)
	KNOB(tone) KNOB(wah) KNOB(attack) KNOB(ghost) KNOB(fill) KNOB(broken) KNOB(hat) KNOB(snare) KNOB(kick) KNOB(clap) KNOB(spread) KNOB(smooth)
#undef KNOB
	return false;
}

/* What the composers draw from: another number, other riffs ("seed=3"). */
uint32_t draws_from = 7;

/* The follower heard under `lead`'s tune from `from`, `late` frames late,
 * `semitones` off the tune's key. */
template<typename follower_t, typename params_t> std::vector<float> played(const params_t &params, snurra_follower::lead_t lead, int64_t from, size_t frames, int64_t late, int semitones) {
	follower_t follower(draws_from);
	follower.set_params(params);
	follower.set_on(true);
	lead.semitones = semitones;
	std::vector<float> out(2 * frames, 0.0f);
	constexpr int BLOCK = 480;
	for (size_t at = 0; at + BLOCK <= frames; at += BLOCK) {
		lead.at_us = int64_t(at) * 1000000 / RATE;
		lead.frame = from + int64_t(at) - late;
		follower.conduct(lead);
		follower.render_add(out.data() + 2 * at, BLOCK, RATE, lead.at_us);
	}
	return out;
}
}

class pattern_test : public QObject {
	Q_OBJECT
private slots:
	void the_patterns_of_files_named();
};

/*
 * By hand: SNURRA_PATTERN_FILES a file listing tunes. A minute of each
 * from its middle with every pattern of every follower under it, one at a
 * time, and what the meter says of it against the tune alone: as it comes,
 * and with the settings of $SNURRA_PATTERN_TRY, else its riff never let
 * go; only those of $SNURRA_PATTERN_ONLY where that is given. With SNURRA_PATTERN_WRONG wrong
 * on purpose instead: a sixteenth and a half late, and a semitone off -- a
 * meter that cannot tell those cannot judge a pattern.
 */
void pattern_test::the_patterns_of_files_named() {
	const QString list = qEnvironmentVariable("SNURRA_PATTERN_FILES");
	if (list.isEmpty()) QSKIP("no $SNURRA_PATTERN_FILES");
	/* Some of them alone, as they come: "guitar,drums:7". */
	const QStringList only = qEnvironmentVariable("SNURRA_PATTERN_ONLY").split(QLatin1Char(','), Qt::SkipEmptyParts);
	/* And the settings each is tried with besides: "memory=1;density=0.2,mute=0". */
	const QStringList tries = qEnvironmentVariable("SNURRA_PATTERN_TRY", QStringLiteral("memory=1")).split(QLatin1Char(';'), Qt::SkipEmptyParts);
	QFile names(list);
	QVERIFY(names.open(QIODevice::ReadOnly));
	for (const QByteArray &line : names.readAll().split('\n')) {
		const QString path = QString::fromUtf8(line).trimmed();
		if (path.isEmpty()) continue;
		std::unique_ptr<snurra_source> source = snurra_open_source(path, RATE, 0);
		if (!source || source->stand_in()) continue;
		snurra_follower::lead_t lead;
		lead.source = path;
		lead.grid = snurra_find_beats(*source, RATE);
		lead.rate = RATE;
		lead.playing = true;
		if (!lead.has_beats()) continue;
		const size_t frames = size_t(60 * RATE);
		const int64_t from = std::max<int64_t>(0, (source->length() - int64_t(frames)) / 2);
		std::vector<float> tune(2 * frames, 0.0f);
		source->seek(from);
		for (size_t at = 0; at < frames;) {
			const int got = source->read(tune.data() + 2 * at, int(std::min<size_t>(4096, frames - at)));
			if (got <= 0) break;
			at += size_t(got);
		}
		const judged_t alone = judged(tune);
		const bool wrong = qEnvironmentVariableIsSet("SNURRA_PATTERN_WRONG");
		const int64_t late = int64_t(1.5 * lead.grid.period / 4);
		const QByteArray name = QFileInfo(path).completeBaseName().left(24).toUtf8();
		auto say = [&](const char *kind, int pattern, const char *how, const std::vector<float> &part) {
			std::vector<float> both = tune;
			double added = 0, own = 0;
			for (size_t i = 0; i < both.size(); ++i) {
				own += double(tune[i]) * tune[i];
				added += double(part[i]) * part[i];
			}
			/* Each as loud against the tune, so a pattern is not judged by
			 * how much of it there is. */
			const float gain = added > 0 ? float(std::sqrt(own / added) * std::pow(10.0, UNDER_DB / 20)) : 0.0f;
			for (size_t i = 0; i < both.size(); ++i) both[i] += gain * part[i];
			const judged_t now = judged(both);
			std::printf("P\t%s\t%s\t%d\t%s\t%d\t%d\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.2f\t%.2f\t%.1f\n", name.constData(), kind, pattern, how, alone.catchy, now.catchy,
			            double(now.parts.repeat - alone.parts.repeat), double(now.parts.hook - alone.parts.hook), double(now.parts.pulse - alone.parts.pulse),
			            double(now.parts.tonal - alone.parts.tonal), double(now.parts.groove - alone.parts.groove), double(alone.fault), double(now.fault),
			            10 * std::log10((added + 1e-9) / (own + 1e-9)));
			std::fflush(stdout);
		};
		auto each = [&](const char *kind, int count, auto params, auto play) {
			for (int pattern = 0; pattern < count; ++pattern) {
				if (!only.isEmpty() && !only.contains(QString::fromLatin1(kind)) && !only.contains(QStringLiteral("%1:%2").arg(QLatin1String(kind)).arg(pattern))) continue;
				params.pattern = pattern;
				say(kind, pattern, "right", play(params, 0, 0));
				if (wrong) {
					say(kind, pattern, "late", play(params, late, 0));
					if (qstrcmp(kind, "drums") != 0) say(kind, pattern, "off", play(params, 0, 1));
					continue;
				}
				for (const QString &how : tries) {
					auto other = params;
					bool all = true;
					draws_from = 7;
					for (const QString &one : how.split(QLatin1Char(','))) {
						const QString name = one.section(QLatin1Char('='), 0, 0), to = one.section(QLatin1Char('='), 1);
						if (name == QLatin1String("seed")) draws_from = to.toUInt();
						else all = set_knob(other, name, to.toFloat()) && all;
					}
					if (all) say(kind, pattern, qUtf8Printable(how), play(other, 0, 0));
					draws_from = 7;
				}
			}
		};
		each("bass", SNURRA_BASS_PATTERNS, snurra_bass_params(), [&](const snurra_bass_params &p, int64_t l, int s) { return played<snurra_bass_follower>(p, lead, from, frames, l, s); });
		each("drums", SNURRA_DRUM_PATTERNS, snurra_drum_params(), [&](const snurra_drum_params &p, int64_t l, int s) { return played<snurra_drum_follower>(p, lead, from, frames, l, s); });
		each("chords", SNURRA_CHORD_PATTERNS, snurra_chord_params(), [&](const snurra_chord_params &p, int64_t l, int s) { return played<snurra_chord_follower>(p, lead, from, frames, l, s); });
		each("guitar", SNURRA_GUITAR_PATTERNS, snurra_guitar_params(), [&](const snurra_guitar_params &p, int64_t l, int s) { return played<snurra_guitar_follower>(p, lead, from, frames, l, s); });
	}
}

int run_pattern_tests(int argc, char **argv) {
	pattern_test tests;
	return QTest::qExec(&tests, argc, argv);
}

#include "pattern_test.moc"
