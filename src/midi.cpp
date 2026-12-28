/*
 * Controllers (midi.h, project.md sec 3f step 6): MIDI in through ALSA's
 * sequencer, learning which control the hand moves, and the bindings.
 */
#include "snurra/midi.h"
#include "snurra/in_window.h"

#include <QLoggingCategory>
#include <QCursor>
#include <QMouseEvent>
#include <QSettings>
#include <QTimer>
#include <QToolTip>
#include <QRegularExpression>
#include <QXmlStreamReader>
#include <QWidget>
#include <QSocketNotifier>

#include <cmath>

#include <algorithm>

#include "snurra/clock.h"
#include "snurra/eq.h"
#include "snurra/motion.h"

#if SNURRA_ALSA
#include <alsa/asoundlib.h>
#endif
#ifdef Q_OS_ANDROID
#include <QCoreApplication>
#include <QJniEnvironment>
#include <QJniObject>
#endif

/* What controllers are found and asked, as it happens. */
Q_LOGGING_CATEGORY(midi_log, "snurra.midi", QtInfoMsg)

QString snurra_midi_event::control() const {
	const QString head = port + QStringLiteral("/ch%1/").arg(channel);
	switch (kind) {
	case note_on:
	case note_off:
		return head + QStringLiteral("note%1").arg(number);
	case bend:
		return head + QStringLiteral("bend");
	case cc:
	default:
		return head + QStringLiteral("cc%1").arg(number);
	}
}

/* ---- learning ---------------------------------------------------------- */

namespace {

constexpr qint64 BEFORE_US = 1000000;   /* what moved this long before the hand is chatter */
constexpr int PLAIN_MESSAGES = 4;       /* a knob turned on purpose sends a run of them */
constexpr int PLAIN_RANGE = 12;         /* of 127: more than a pot's jitter */

}   // namespace

void snurra_midi_learn::add(moved &into, const snurra_midi_event &event) {
	++into.messages;
	into.kind = event.kind;
	if (event.kind == snurra_midi_event::note_on || event.kind == snurra_midi_event::note_off) {
		into.note = true;
		return;
	}
	into.low = std::min(into.low, event.value);
	into.high = std::max(into.high, event.value);
	const bool middle = event.value >= 61 && event.value <= 67;
	const bool step = event.value == 1 || event.value == 127;
	if (event.kind != snurra_midi_event::cc || !(middle || step)) into.near_middle = false;
}

bool snurra_midi_learn::plain(const moved &m) {
	if (m.note) return true;
	if (m.messages < PLAIN_MESSAGES) return false;
	/* A relative encoder never leaves the middle, so its run of steps is
	 * its movement; anything else must cover some of its range. */
	if (m.near_middle) return true;
	const int range = m.kind == snurra_midi_event::bend ? (m.high - m.low) / 128 : m.high - m.low;
	return range >= PLAIN_RANGE;
}

void snurra_midi_learn::see(const snurra_midi_event &event) {
	if (m_learning) {
		add(m_during[event.control()], event);
		return;
	}
	m_recent << event;
	while (!m_recent.isEmpty() && m_recent.first().at_us < event.at_us - BEFORE_US) m_recent.removeFirst();
}

void snurra_midi_learn::start(qint64 now_us) {
	m_before.clear();
	m_during.clear();
	for (const snurra_midi_event &event : m_recent)
		if (event.at_us >= now_us - BEFORE_US) add(m_before[event.control()], event);
	m_recent.clear();
	m_learning = true;
}

void snurra_midi_learn::stop() {
	m_learning = false;
	m_during.clear();
	m_before.clear();
}

snurra_midi_learn::verdict snurra_midi_learn::decide(bool final) const {
	verdict found;
	QStringList plainly;
	for (auto it = m_during.constBegin(); it != m_during.constEnd(); ++it) {
		if (!plain(it.value())) continue;
		/* Chatter set aside, unless it now moves far more than it did. */
		const auto was = m_before.constFind(it.key());
		if (was != m_before.constEnd() && !it.value().note
		    && it.value().messages < 4 * std::max(1, was->messages)
		    && (it.value().high - it.value().low) <= 2 * (was->high - was->low) + PLAIN_RANGE)
			continue;
		plainly << it.key();
	}
	/* A 14-bit control is a controller and its partner 32 above moving
	 * together: one control, named by the coarse half. */
	if (plainly.size() == 2) {
		const QString a = plainly[0], b = plainly[1];
		const QString stem_a = a.section(QLatin1String("/cc"), 0, 0), stem_b = b.section(QLatin1String("/cc"), 0, 0);
		if (a.contains(QLatin1String("/cc")) && b.contains(QLatin1String("/cc")) && stem_a == stem_b) {
			const int na = a.section(QLatin1String("/cc"), 1).toInt(), nb = b.section(QLatin1String("/cc"), 1).toInt();
			if (std::abs(na - nb) == 32) {
				found.state = verdict::clear;
				found.control = na < nb ? a : b;
				found.kind = snurra_control_kind::fine;
				return found;
			}
		}
	}
	if (plainly.size() == 1) {
		const moved &m = m_during.value(plainly.first());
		found.state = verdict::clear;
		found.control = plainly.first();
		if (m.note) found.kind = snurra_control_kind::button;
		else if (m.kind == snurra_midi_event::bend) found.kind = snurra_control_kind::bend;
		else if (m.near_middle) found.kind = snurra_control_kind::relative;
		else if (m.low == 0 && m.high == 127 && m.messages <= 6) found.kind = snurra_control_kind::button;
		else found.kind = snurra_control_kind::absolute;
		return found;
	}
	if (!final) return found;
	found.state = verdict::unsure;
	found.why = plainly.isEmpty() ? QObject::tr("No control moved clearly. Hold on and move one.")
	                              : QObject::tr("%1 controls moved at once. Move just one.").arg(plainly.size());
	return found;
}

/* ---- the bindings ------------------------------------------------------ */

QString snurra_control_kind_name(snurra_control_kind kind) {
	switch (kind) {
	case snurra_control_kind::button: return QStringLiteral("button");
	case snurra_control_kind::relative: return QStringLiteral("relative");
	case snurra_control_kind::fine: return QStringLiteral("fine");
	case snurra_control_kind::bend: return QStringLiteral("bend");
	case snurra_control_kind::absolute:
	default: return QStringLiteral("absolute");
	}
}

snurra_control_kind snurra_control_kind_from(const QString &name) {
	for (snurra_control_kind kind : { snurra_control_kind::button, snurra_control_kind::relative, snurra_control_kind::fine,
	                                  snurra_control_kind::bend })
		if (snurra_control_kind_name(kind) == name) return kind;
	return snurra_control_kind::absolute;
}

int snurra_relative_step(int value) {
	if (value < 32) return value;
	if (value < 96) return value - 64;
	return value - 128;
}

void snurra_bindings::bind(const QString &index, const QString &control, snurra_control_kind kind) {
	/* One hardware control moves one of snurra's; a control moved by one
	 * hardware control at a time, as a learn replaces what it had. */
	for (auto it = m_bound.begin(); it != m_bound.end();) {
		if (it.value().control == control) it = m_bound.erase(it);
		else ++it;
	}
	m_bound.insert(index, bound{ control, kind });
}

void snurra_bindings::unbind(const QString &index) {
	m_bound.remove(index);
}

QString snurra_bindings::control_for(const QString &index, snurra_control_kind *kind, bool *inverted, int *turn) const {
	auto it = m_bound.constFind(index);
	/* Bound by its port first, then from any (an imported mapping). */
	if (it == m_bound.constEnd()) it = m_bound.constFind(QStringLiteral("*/") + index.section(QLatin1Char('/'), -2));
	if (it == m_bound.constEnd()) return {};
	if (kind) *kind = it->kind;
	if (inverted) *inverted = it->inverted;
	if (turn) *turn = it->turn;
	return it->control;
}

void snurra_bindings::set_alias(const QString &index, const QString &name) {
	if (name.isEmpty()) m_alias.remove(index);
	else m_alias.insert(index, name);
}

QString snurra_bindings::name_of(const QString &index) const {
	return m_alias.value(index, index);
}

void snurra_bindings::set_control_name(const QString &control, const QString &name) {
	if (name.isEmpty() || name == control) m_names.remove(control);
	else m_names.insert(control, name);
}

QString snurra_bindings::control_name(const QString &control) const {
	return m_names.value(control, control);
}

QStringList snurra_bindings::lines() const {
	QStringList made;
	for (auto it = m_bound.constBegin(); it != m_bound.constEnd(); ++it)
		made << QStringLiteral("%1 -> %2 (%3%4%5)")
		            .arg(name_of(it.key()), control_name(it->control), snurra_control_kind_name(it->kind),
		                 it->inverted ? QStringLiteral(", inverted") : QString(),
		                 it->turn > 0 ? QStringLiteral(", %1").arg(it->turn) : QString());
	return made;
}

bool snurra_bindings::parse(const QString &line, QString *index, bound *made) const {
	const int arrow = int(line.indexOf(QLatin1String(" -> ")));
	if (arrow <= 0) return false;
	QString from = line.left(arrow).trimmed();
	QString to = line.mid(arrow + 4).trimmed();
	bound got;
	if (to.endsWith(QLatin1Char(')')) && to.contains(QLatin1String(" ("))) {
		/* "(kind)", then ", inverted" or ", <steps a turn>" in any order. */
		const QStringList how = to.section(QLatin1String(" ("), 1).chopped(1).split(QLatin1Char(','), Qt::SkipEmptyParts);
		for (int i = 0; i < how.size(); ++i) {
			const QString word = how.at(i).trimmed();
			bool number = false;
			const int steps = word.toInt(&number);
			if (i == 0) {
				if (word != snurra_control_kind_name(snurra_control_kind_from(word))) return false;
				got.kind = snurra_control_kind_from(word);
			} else if (word == QLatin1String("inverted")) {
				got.inverted = true;
			} else if (number && steps > 0) {
				got.turn = steps;
			} else {
				return false;
			}
		}
		to = to.section(QLatin1String(" ("), 0, 0);
	}
	if (from.isEmpty() || to.isEmpty()) return false;
	/* A name the person gave: back to the index it stands for, and to
	 * the control. */
	for (auto it = m_alias.constBegin(); it != m_alias.constEnd(); ++it)
		if (it.value() == from) from = it.key();
	for (auto it = m_names.constBegin(); it != m_names.constEnd(); ++it)
		if (it.value() == to) to = it.key();
	got.control = to;
	*index = from;
	*made = got;
	return true;
}

bool snurra_bindings::read(const QStringList &lines) {
	QMap<QString, bound> got;
	for (const QString &line : lines) {
		if (line.trimmed().isEmpty()) continue;
		QString index;
		bound one;
		if (!parse(line, &index, &one)) return false;
		got.insert(index, one);
	}
	m_bound = got;
	return true;
}

/* "ch_1_play -> ch1/note59 127 0 0.5 1": the control, the message, on,
 * off, and the range of the value lit. */
bool snurra_bindings::parse_light(const QString &line, light *made) {
	static const QRegularExpression where(QStringLiteral("^ch(\\d+)/(note|cc)(\\d+)$"));
	const int arrow = int(line.indexOf(QLatin1String(" -> ")));
	const QStringList words = line.mid(arrow + 4).split(QLatin1Char(' '), Qt::SkipEmptyParts);
	if (arrow <= 0 || words.size() != 5) return false;
	const QRegularExpressionMatch match = where.match(words.at(0));
	if (!match.hasMatch()) return false;
	light one;
	bool ok[5] = {};
	one.control = line.left(arrow).trimmed();
	one.channel = match.captured(1).toInt(&ok[0]);
	one.note = match.captured(2) == QLatin1String("note");
	one.number = match.captured(3).toInt();
	one.on = words.at(1).toInt(&ok[1]);
	one.off = words.at(2).toInt(&ok[2]);
	one.minimum = words.at(3).toDouble(&ok[3]);
	one.maximum = words.at(4).toDouble(&ok[4]);
	for (bool each : ok)
		if (!each) return false;
	if (one.control.isEmpty() || one.channel < 1 || one.channel > 16 || one.number > 127 || one.on > 127 || one.off > 127) return false;
	*made = one;
	return true;
}

int snurra_bindings::import_lines(const QStringList &lines, QStringList *skipped) {
	QStringList passed;
	int taken = 0;
	bool any = false;
	for (const QString &written : lines) {
		const QString line = written.section(QLatin1Char('#'), 0, 0).trimmed();
		if (line.isEmpty()) continue;
		light shown;
		QString index;
		bound one;
		if (parse_light(line, &shown)) {
			any = true;
			/* One light a message: the new one in the old one's place. */
			for (int i = 0; i < m_lights.size(); ++i)
				if (m_lights.at(i).channel == shown.channel && m_lights.at(i).note == shown.note && m_lights.at(i).number == shown.number) m_lights.removeAt(i--);
			m_lights << shown;
			++taken;
		} else if (parse(line, &index, &one)) {
			any = true;
			/* An index as an event names it: a port, or a star for any. */
			if (index.count(QLatin1Char('/')) < 2) {
				passed << QStringLiteral("%1: %2").arg(line, QStringLiteral("not a control's index (\"*/ch1/note127\", or a port's in place of the star)"));
				continue;
			}
			if (one.turn > 0 && one.kind != snurra_control_kind::relative) {
				passed << QStringLiteral("%1: %2").arg(line, QStringLiteral("steps a turn, which only a relative control has"));
				continue;
			}
			m_bound.insert(index, one);
			++taken;
		} else {
			passed << QStringLiteral("%1: %2").arg(line, QStringLiteral("neither a binding nor a light"));
		}
	}
	if (skipped) *skipped = passed;
	return any ? taken : -1;
}

/*
 * Mixxx's controls to snurra's (project.md sec 3f): a deck's [ChannelN]
 * keys to ch_N_..., its EQ rack's three parameters to its EQ, the
 * crossfader, and the library's knob and buttons to the browser. Read
 * from the mappings Mixxx 2.5 installs: these are the plain bindings they
 * hold most, after the scripts.
 */
static QString mixxx_control(const QString &group, const QString &key) {
	static const QRegularExpression channel(QStringLiteral("^\\[Channel(\\d)\\]$"));
	static const QRegularExpression equalizer(QStringLiteral("^\\[EqualizerRack1_\\[Channel(\\d)\\]_Effect1\\]$"));
	QRegularExpressionMatch match = channel.match(group);
	if (match.hasMatch()) {
		static const QMap<QString, QString> deck = {
			{ QStringLiteral("volume"), QStringLiteral("level") },
			{ QStringLiteral("play"), QStringLiteral("play") },
			{ QStringLiteral("cue_default"), QStringLiteral("cue") },
			{ QStringLiteral("pfl"), QStringLiteral("listen") },
			{ QStringLiteral("rate"), QStringLiteral("tempo") },
			{ QStringLiteral("LoadSelectedTrack"), QStringLiteral("load") },
			{ QStringLiteral("beatsync"), QStringLiteral("sync") },
			{ QStringLiteral("sync_enabled"), QStringLiteral("sync") },
			{ QStringLiteral("keylock"), QStringLiteral("key_lock") },
			{ QStringLiteral("slip_enabled"), QStringLiteral("slip") },
			/* Held, the sound backwards while the track runs on beneath:
			 * the deck effect's reverse (snurra plays a track forward
			 * only, so Mixxx's reverse that stays where it led is this). */
			{ QStringLiteral("reverse"), QStringLiteral("fx_reverse") },
			{ QStringLiteral("reverseroll"), QStringLiteral("fx_reverse") },
			/* The grid moved by hand (tile.h): Mixxx's 10 ms a press. */
			{ QStringLiteral("beats_translate_curpos"), QStringLiteral("beat_here") },
			{ QStringLiteral("beats_translate_earlier"), QStringLiteral("grid_earlier") },
			{ QStringLiteral("beats_translate_later"), QStringLiteral("grid_later") },
			{ QStringLiteral("beats_set_double"), QStringLiteral("bpm_double") },
			{ QStringLiteral("beats_set_halve"), QStringLiteral("bpm_halve") },
			/* A plain jog (five of Mixxx 2.5's mappings): its nudge and
			 * its move of a paused deck; a scratch needs the touch. */
			{ QStringLiteral("jog"), QStringLiteral("jog") },
			{ QStringLiteral("filterLow"), QStringLiteral("eq_low") },
			{ QStringLiteral("filterMid"), QStringLiteral("eq_mid") },
			{ QStringLiteral("filterHigh"), QStringLiteral("eq_high") },
			{ QStringLiteral("filterLowKill"), QStringLiteral("eq_low_kill") },
			{ QStringLiteral("filterMidKill"), QStringLiteral("eq_mid_kill") },
			{ QStringLiteral("filterHighKill"), QStringLiteral("eq_high_kill") },
			/* The knob most left untaken until it was here: 157 of them. */
			{ QStringLiteral("pregain"), QStringLiteral("gain") },
			/* Held, the deck a little faster or slower: a beat drawn into
			 * step by a hand. */
			{ QStringLiteral("rate_temp_up"), QStringLiteral("bend_up") },
			{ QStringLiteral("rate_temp_up_small"), QStringLiteral("bend_up") },
			{ QStringLiteral("rate_temp_down"), QStringLiteral("bend_down") },
			{ QStringLiteral("rate_temp_down_small"), QStringLiteral("bend_down") },
			/* The loop, of its size (beatloop_N_ below for one by length),
			 * its size halved and doubled, and one by hand. */
			{ QStringLiteral("reloop_exit"), QStringLiteral("loop") },
			{ QStringLiteral("reloop_toggle"), QStringLiteral("loop") },
			{ QStringLiteral("beatloop_activate"), QStringLiteral("loop") },
			{ QStringLiteral("loop_enabled"), QStringLiteral("loop") },
			{ QStringLiteral("loop_halve"), QStringLiteral("loop_halve") },
			{ QStringLiteral("loop_double"), QStringLiteral("loop_double") },
			{ QStringLiteral("loop_in"), QStringLiteral("loop_in") },
			{ QStringLiteral("loop_out"), QStringLiteral("loop_out") },
			/* The jump by its size, which halves and doubles; by so many
			 * beats below. */
			{ QStringLiteral("beatjump_forward"), QStringLiteral("jump_forward") },
			{ QStringLiteral("beatjump_backward"), QStringLiteral("jump_back") },
			{ QStringLiteral("beatjump_size_halve"), QStringLiteral("jump_halve") },
			{ QStringLiteral("beatjump_size_double"), QStringLiteral("jump_double") },
		};
		QString what = deck.value(key);
		/* A jump of so many beats, 1 to 64, by a pad of its own:
		 * jump_back_K, jump_forward_K, K the power of two. */
		static const QRegularExpression jumped(QStringLiteral("^beatjump_([0-9.]+)_(forward|backward)$"));
		if (const QRegularExpressionMatch jump = jumped.match(key); jump.hasMatch()) {
			const double beats = jump.captured(1).toDouble();
			const int size = beats > 0 ? int(std::lround(std::log2(beats))) : 99;
			if (size >= 0 && size <= 6 && std::abs(std::ldexp(1.0, size) - beats) < 0.001)
				what = QStringLiteral("jump_%1_%2").arg(jump.captured(2) == QLatin1String("forward") ? QStringLiteral("forward") : QStringLiteral("back")).arg(size);
		}
		/* A loop of so many beats, 1/32 to 32, by a pad of its own:
		 * loop_size_N, N the power of two, -5 to 5 (tile.h). */
		static const QRegularExpression sized(QStringLiteral("^beatloop_([0-9.]+)_(toggle|activate)$"));
		if (const QRegularExpressionMatch loop = sized.match(key); loop.hasMatch()) {
			const double beats = loop.captured(1).toDouble();
			const int size = beats > 0 ? int(std::lround(std::log2(beats))) : 99;
			if (size >= -5 && size <= 5 && std::abs(std::ldexp(1.0, size) - beats) < 0.001) what = QStringLiteral("loop_size_%1").arg(size);
		}
		/* Hot cues, eight: set or go to, and clear. */
		static const QRegularExpression hot(QStringLiteral("^hotcue_([1-8])_(activate|clear)$"));
		if (const QRegularExpressionMatch cue = hot.match(key); cue.hasMatch())
			what = QStringLiteral("hotcue_") + cue.captured(1) + (cue.captured(2) == QLatin1String("clear") ? QStringLiteral("_clear") : QString());
		return what.isEmpty() ? QString() : QStringLiteral("ch_%1_").arg(match.captured(1)) + what;
	}
	/* The quick effect's knob, a mapping's per-channel filter (27 of
	 * Mixxx 2.5's 132): snurra's filter. */
	static const QRegularExpression quick(QStringLiteral("^\\[QuickEffectRack1_\\[Channel(\\d)\\]\\]$"));
	match = quick.match(group);
	if (match.hasMatch()) return key == QLatin1String("super1") ? QStringLiteral("ch_%1_filter").arg(match.captured(1)) : QString();
	match = equalizer.match(group);
	if (match.hasMatch()) {
		const QString band = key == QLatin1String("parameter1") ? QStringLiteral("eq_low")
		                   : key == QLatin1String("parameter2") ? QStringLiteral("eq_mid")
		                   : key == QLatin1String("parameter3") ? QStringLiteral("eq_high")
		                   : key == QLatin1String("button_parameter1") ? QStringLiteral("eq_low_kill")
		                   : key == QLatin1String("button_parameter2") ? QStringLiteral("eq_mid_kill")
		                   : key == QLatin1String("button_parameter3") ? QStringLiteral("eq_high_kill") : QString();
		return band.isEmpty() ? QString() : QStringLiteral("ch_%1_").arg(match.captured(1)) + band;
	}
	if ((group == QLatin1String("[Master]") || group == QLatin1String("[Mixer]")) && key == QLatin1String("crossfader"))
		return QStringLiteral("crossfader");
	/* The headphones: the chosen listener's blend of its plug and the
	 * room, and its level (snurra_dj's phones_mix, phones_level). */
	if ((group == QLatin1String("[Master]") || group == QLatin1String("[Mixer]")) && key == QLatin1String("headMix")) return QStringLiteral("phones_mix");
	if ((group == QLatin1String("[Master]") || group == QLatin1String("[Mixer]")) && (key == QLatin1String("headVolume") || key == QLatin1String("headGain")))
		return QStringLiteral("phones_level");
	/* The microphone: sound coming in (input_panel.h), heard or not. */
	if (group == QLatin1String("[Microphone]") || group == QLatin1String("[Microphone1]")) {
		if (key == QLatin1String("talkover")) return QStringLiteral("input_on");
		if (key == QLatin1String("volume")) return QStringLiteral("input_level");
		if (key == QLatin1String("pregain")) return QStringLiteral("input_gain");
		return {};
	}
	/* A deck's effect unit, Mixxx's unit N as deck N's. */
	static const QRegularExpression unit(QStringLiteral("^\\[EffectRack1_EffectUnit(\\d)(_Effect1)?\\]$"));
	match = unit.match(group);
	if (match.hasMatch()) {
		const QString what = key == QLatin1String("mix") && match.captured(2).isEmpty() ? QStringLiteral("fx_amount")
		                   : key == QLatin1String("enabled") ? QStringLiteral("fx_on")
		                   : key == QLatin1String("effect_selector") ? QStringLiteral("fx_select") : QString();
		return what.isEmpty() ? QString() : QStringLiteral("ch_%1_").arg(match.captured(1)) + what;
	}
	if (group == QLatin1String("[Master]") && key == QLatin1String("volume")) return QStringLiteral("master_level");
	if (group == QLatin1String("[Recording]") && key == QLatin1String("toggle_recording")) return QStringLiteral("record");
	/* The browser's preview (snurra_dj::preview): Mixxx's preview deck. */
	if (group.startsWith(QLatin1String("[PreviewDeck")) && (key == QLatin1String("LoadSelectedTrackAndPlay") || key == QLatin1String("play")))
		return QStringLiteral("preview");
	if (group == QLatin1String("[Playlist]") || group == QLatin1String("[Library]")) {
		if (key == QLatin1String("SelectTrackKnob") || key == QLatin1String("MoveVertical")) return QStringLiteral("browse");
		if (key == QLatin1String("SelectNextTrack") || key == QLatin1String("MoveDown")) return QStringLiteral("browse_next");
		if (key == QLatin1String("SelectPrevTrack") || key == QLatin1String("MoveUp")) return QStringLiteral("browse_prev");
		/* Its push: a folder entered or a tune loaded, as Enter; and out
		 * again. */
		if (key == QLatin1String("GoToItem")) return QStringLiteral("browse_open");
		if (key == QLatin1String("MoveFocusBackward")) return QStringLiteral("browse_back");
	}
	return {};
}

/* A control pressed rather than moved. */
static bool pressed_control(const QString &control) {
	for (const char *end : { "_play", "_cue", "_listen", "_sync", "_load", "_key_lock", "_loop", "_kill", "_bend_up", "_bend_down", "_jump_back", "_jump_forward", "_slip", "_beat_here", "_grid_earlier", "_grid_later", "_bpm_double", "_bpm_halve",
	                         "_loop_halve", "_loop_double", "_loop_in", "_loop_out", "_continuous", "_fx_reverse", "_fx_on", "_tempo_range", "_crossfader_assign" })
		if (control.endsWith(QLatin1String(end))) return true;
	if (control.contains(QLatin1String("_loop_size_")) || control.contains(QLatin1String("_jump_"))) return true;
	if (control.startsWith(QLatin1String("sound_pad_"))) return true;
	return control == QLatin1String("record") || control == QLatin1String("fill") || control == QLatin1String("browse_open") || control == QLatin1String("browse_back") || control == QLatin1String("input_on") || control == QLatin1String("phones_master") || control == QLatin1String("view") || control == QLatin1String("bass_on") || control == QLatin1String("bass_one") || control == QLatin1String("drum_on") || control == QLatin1String("drum_one") || control == QLatin1String("preview") || control == QLatin1String("browse_next") || control == QLatin1String("browse_prev") || control.contains(QLatin1String("_hotcue_"));
}

bool snurra_bindings::has_light(const QString &control) {
	for (const char *end : { "_play", "_cue", "_sync", "_slip", "_listen", "_key_lock", "_loop", "_kill", "_fx_on", "_crossfader_assign" })
		if (control.endsWith(QLatin1String(end))) return true;
	return control == QLatin1String("record") || control == QLatin1String("input_on") || control == QLatin1String("phones_master");
}

int snurra_bindings::import_mixxx(const QByteArray &xml, QStringList *skipped) {
	QXmlStreamReader reader(xml);
	if (!reader.readNextStartElement()
	    || (reader.name() != QLatin1String("MixxxControllerPreset") && reader.name() != QLatin1String("MixxxMIDIPreset")))
		return -1;
	struct control_t {
		QString group, key;
		int status = -1, number = -1;
		QStringList options;
		int on = 0x7f, off = 0;
		double minimum = 0.5, maximum = 1;
	};
	QList<control_t> found, shown;
	bool in_controls = false, in_outputs = false;
	control_t *at = nullptr;
	while (!reader.atEnd()) {
		reader.readNext();
		if (reader.isStartElement()) {
			const QStringView name = reader.name();
			if (name == QLatin1String("controls")) in_controls = true;
			else if (name == QLatin1String("outputs")) in_outputs = true;
			else if (in_controls && name == QLatin1String("control")) {
				found.append(control_t{});
				at = &found.last();
			} else if (in_outputs && name == QLatin1String("output")) {
				shown.append(control_t{});
				at = &shown.last();
			} else if (at && (name == QLatin1String("on") || name == QLatin1String("off"))) {
				bool ok = false;
				const int value = reader.readElementText().trimmed().toInt(&ok, 0);
				/* An off of 0xFF sends nothing (Mixxx's mapping format). */
				if (ok) (name == QLatin1String("on") ? at->on : at->off) = value == 0xff ? -1 : std::clamp(value, 0, 127);
			} else if (at && (name == QLatin1String("minimum") || name == QLatin1String("maximum"))) {
				bool ok = false;
				const double value = reader.readElementText().trimmed().toDouble(&ok);
				if (ok) (name == QLatin1String("minimum") ? at->minimum : at->maximum) = value;
			} else if (at && name == QLatin1String("options")) {
				while (reader.readNextStartElement()) {
					at->options << reader.name().toString().toLower();
					reader.skipCurrentElement();
				}
			} else if (at && (name == QLatin1String("group") || name == QLatin1String("key") || name == QLatin1String("status")
			                  || name == QLatin1String("midino"))) {
				const QString text = reader.readElementText().trimmed();
				bool ok = false;
				if (name == QLatin1String("group")) at->group = text;
				else if (name == QLatin1String("key")) at->key = text;
				else if (name == QLatin1String("status")) at->status = text.toInt(&ok, 0);
				else at->number = text.toInt(&ok, 0);
				if (!ok && (name == QLatin1String("status") || name == QLatin1String("midino"))) at->status = -1;
			}
		} else if (reader.isEndElement()) {
			if (reader.name() == QLatin1String("controls")) in_controls = false;
			else if (reader.name() == QLatin1String("outputs")) in_outputs = false;
			else if (reader.name() == QLatin1String("control") || reader.name() == QLatin1String("output")) at = nullptr;
		}
	}
	if (reader.hasError()) return -1;
	/* What an earlier import bound goes; what was learned stays. */
	for (auto it = m_bound.begin(); it != m_bound.end();) {
		if (it.key().startsWith(QLatin1String("*/"))) it = m_bound.erase(it);
		else ++it;
	}
	QStringList passed;
	auto skip = [&passed](const control_t &c, const QString &why) {
		const QString line = QStringLiteral("%1 %2: %3").arg(c.group, c.key, why);
		if (!passed.contains(line)) passed << line;
	};
	int bound_count = 0;
	for (const control_t &c : found) {
		const auto has = [&c](const char *option) { return c.options.contains(QLatin1String(option)); };
		if (has("script-binding")) {
			skip(c, QStringLiteral("a script's"));
			continue;
		}
		const QString control = mixxx_control(c.group, c.key);
		if (control.isEmpty()) {
			skip(c, QStringLiteral("snurra has no such control"));
			continue;
		}
		if (c.status < 0 || c.number < 0 || c.number > 127) {
			skip(c, QStringLiteral("no message to bind"));
			continue;
		}
		if (has("fourteen-bit-lsb")) continue;   /* the finer half, taken with its coarse one */
		if (has("rot64inv")) {
			skip(c, QStringLiteral("an encoder turned the other way, which a binding here is not"));
			continue;
		}
		const bool relative = has("selectknob") || has("diff") || has("rot64") || has("rot64fast") || has("spread64")
		                   || has("hercjog") || has("hercjogfast");
		const bool pressed = pressed_control(control);
		const int message = c.status & 0xf0, channel = (c.status & 0x0f) + 1;
		QString index = QStringLiteral("*/ch%1/").arg(channel);
		snurra_control_kind kind = snurra_control_kind::absolute;
		if (message == 0x80 || message == 0x90) {
			if (!pressed) {
				skip(c, QStringLiteral("a note on a control that moves"));
				continue;
			}
			index += QStringLiteral("note%1").arg(c.number);
			kind = snurra_control_kind::button;
		} else if (message == 0xb0) {
			index += QStringLiteral("cc%1").arg(c.number);
			if (relative && pressed) {
				skip(c, QStringLiteral("an encoder on a button"));
				continue;
			}
			/* A 14-bit control is its coarse half and the one 32 above,
			 * as snurra pairs them. */
			kind = pressed ? snurra_control_kind::button
			     : relative ? snurra_control_kind::relative
			     : has("fourteen-bit-msb") && c.number < 32 ? snurra_control_kind::fine
			     : snurra_control_kind::absolute;
		} else if (message == 0xe0 && !pressed) {
			index += QStringLiteral("bend");
			kind = snurra_control_kind::bend;
		} else {
			skip(c, QStringLiteral("a message snurra does not bind"));
			continue;
		}
		/* Several hardware controls may move one of snurra's, as in
		 * Mixxx; a note's on and off are one. */
		const bool inverted = has("invert");
		if (inverted && kind != snurra_control_kind::absolute && kind != snurra_control_kind::fine && kind != snurra_control_kind::bend) {
			skip(c, QStringLiteral("inverted, which only a fader or knob can be here"));
			continue;
		}
		if (!m_bound.contains(index)) ++bound_count;
		m_bound.insert(index, bound{ control, kind, inverted });
	}
	/* The lights: a deck's play, its plug, its key lock and its hot cues
	 * set, the states snurra has to show. */
	m_lights.clear();
	static const QRegularExpression enabled(QStringLiteral("^hotcue_([1-8])_enabled$"));
	static const QRegularExpression hot_light(QStringLiteral("_hotcue_[1-8]$"));
	for (const control_t &c : shown) {
		const QRegularExpressionMatch cue = enabled.match(c.key);
		const QString control = mixxx_control(c.group, c.key == QLatin1String("play_indicator") ? QStringLiteral("play")
		                                               : c.key == QLatin1String("cue_indicator") ? QStringLiteral("cue_default")
		                                               : c.group == QLatin1String("[Recording]") && c.key == QLatin1String("status") ? QStringLiteral("toggle_recording")
		                                               : cue.hasMatch() ? QStringLiteral("hotcue_%1_activate").arg(cue.captured(1))
		                                                                : c.key);
		const int message = c.status & 0xf0;
		if (!snurra_bindings::has_light(control) && !hot_light.match(control).hasMatch()) {
			skip(c, QStringLiteral("a light snurra has no state for"));
			continue;
		}
		if (c.status < 0 || c.number < 0 || c.number > 127 || (message != 0x90 && message != 0xb0)) {
			skip(c, QStringLiteral("a light by a message snurra does not send"));
			continue;
		}
		light one;
		one.control = control;
		one.channel = (c.status & 0x0f) + 1;
		one.note = message == 0x90;
		one.number = c.number;
		one.on = c.on;
		one.off = c.off;
		one.minimum = c.minimum;
		one.maximum = c.maximum;
		m_lights << one;
	}
	if (skipped) *skipped = passed;
	return bound_count;
}

void snurra_bindings::load() {
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	m_alias.clear();
	const QStringList aliases = settings.value(QStringLiteral("controllers/aliases")).toStringList();
	for (const QString &line : aliases) {
		const int eq = int(line.indexOf(QLatin1String(" = ")));
		if (eq > 0) m_alias.insert(line.mid(eq + 3).trimmed(), line.left(eq).trimmed());
	}
	m_names.clear();
	for (const QString &line : settings.value(QStringLiteral("controllers/names")).toStringList()) {
		const int eq = int(line.indexOf(QLatin1String(" = ")));
		if (eq > 0) m_names.insert(line.mid(eq + 3).trimmed(), line.left(eq).trimmed());
	}
	read(settings.value(QStringLiteral("controllers/bindings")).toStringList());
	m_lights.clear();
	for (const QString &line : settings.value(QStringLiteral("controllers/lights")).toStringList()) {
		light one;
		if (parse_light(line, &one)) m_lights << one;
	}
}

void snurra_bindings::save() const {
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	QStringList aliases;
	for (auto it = m_alias.constBegin(); it != m_alias.constEnd(); ++it) aliases << it.value() + QStringLiteral(" = ") + it.key();
	/* Only what was chosen: nothing bound and named writes no key. */
	if (aliases.isEmpty()) settings.remove(QStringLiteral("controllers/aliases"));
	else settings.setValue(QStringLiteral("controllers/aliases"), aliases);
	QStringList names;
	for (auto it = m_names.constBegin(); it != m_names.constEnd(); ++it) names << it.value() + QStringLiteral(" = ") + it.key();
	if (names.isEmpty()) settings.remove(QStringLiteral("controllers/names"));
	else settings.setValue(QStringLiteral("controllers/names"), names);
	if (m_bound.isEmpty()) settings.remove(QStringLiteral("controllers/bindings"));
	else settings.setValue(QStringLiteral("controllers/bindings"), lines());
	QStringList lit;
	for (const light &one : m_lights)
		lit << QStringLiteral("%1 -> ch%2/%3%4 %5 %6 %7 %8")
		           .arg(one.control)
		           .arg(one.channel)
		           .arg(one.note ? QStringLiteral("note") : QStringLiteral("cc"))
		           .arg(one.number)
		           .arg(one.on)
		           .arg(one.off)
		           .arg(one.minimum)
		           .arg(one.maximum);
	if (lit.isEmpty()) settings.remove(QStringLiteral("controllers/lights"));
	else settings.setValue(QStringLiteral("controllers/lights"), lit);
}

/* ---- MIDI in ----------------------------------------------------------- */

bool snurra_midi_bytes::next(uint8_t byte, snurra_midi_event *event) {
	if (byte >= 0xf8) return false;   /* clock, active sensing: between any two bytes */
	if (byte >= 0x80) {
		/* A system message ends the running status, its data no one's. */
		m_status = byte < 0xf0 ? byte : 0;
		m_have_first = false;
		return false;
	}
	if (m_status == 0) return false;
	const uint8_t kind = m_status & 0xf0;
	if (kind == 0xc0 || kind == 0xd0) return false;   /* a program, a channel's pressure: one byte, no control */
	if (!m_have_first) {
		m_first = byte;
		m_have_first = true;
		return false;
	}
	m_have_first = false;
	event->channel = (m_status & 0x0f) + 1;
	event->number = m_first;
	event->value = byte;
	switch (kind) {
	case 0x80:
		event->kind = snurra_midi_event::note_off;
		event->value = 0;
		return true;
	case 0x90:
		event->kind = byte > 0 ? snurra_midi_event::note_on : snurra_midi_event::note_off;
		return true;
	case 0xb0: event->kind = snurra_midi_event::cc; return true;
	case 0xe0:
		event->kind = snurra_midi_event::bend;
		event->number = 0;
		event->value = byte * 128 + m_first;
		return true;
	default: return false;   /* a key's pressure */
	}
}

#ifdef Q_OS_ANDROID
namespace {
const char *const JAVA = "se/vibes/snurra/snurra_midi";

/* Those open, the GUI thread's, and each port's bytes so far. */
QList<snurra_midi_in *> &opened() {
	static QList<snurra_midi_in *> all;
	return all;
}

/* A port's thread: the bytes to the GUI's, in their order. */
void java_received(JNIEnv *env, jclass, jstring port, jbyteArray data) {
	const qint64 now = snurra_clock_us();
	const QString name = QJniObject(port).toString();
	QByteArray bytes(env->GetArrayLength(data), Qt::Uninitialized);
	env->GetByteArrayRegion(data, 0, jsize(bytes.size()), reinterpret_cast<jbyte *>(bytes.data()));
	QMetaObject::invokeMethod(
	        QCoreApplication::instance(),
	        [now, name, bytes] {
		        static QMap<QString, snurra_midi_bytes> ports;
		        if (bytes.isEmpty()) {
			        /* Plugged in: nothing of what it was in the middle of. */
			        ports.remove(name);
			        for (snurra_midi_in *one : QList<snurra_midi_in *>(opened()))
				        if (opened().contains(one)) emit one->controller_seen();
			        return;
		        }
		        snurra_midi_bytes &port = ports[name];
		        for (const char byte : bytes) {
			        snurra_midi_event event;
			        if (!port.next(uint8_t(byte), &event)) continue;
			        event.port = name;
			        event.at_us = now;
			        for (snurra_midi_in *one : QList<snurra_midi_in *>(opened()))
				        if (opened().contains(one)) emit one->received(event);
		        }
	        },
	        Qt::QueuedConnection);
}

/* The class, its native method given; false in a package without it. */
bool java_ready() {
	static const bool ready = [] {
		QJniEnvironment env;
		if (!QJniObject::isClassAvailable(JAVA)) return false;
		const JNINativeMethod method = { "received", "(Ljava/lang/String;[B)V", reinterpret_cast<void *>(java_received) };
		return env.registerNativeMethods(JAVA, { method });
	}();
	return ready;
}
}
#endif

class snurra_midi_in::impl {
public:
#if SNURRA_ALSA
	snd_seq_t *seq = nullptr;
	int port = -1;
	int lights_port = -1;
	QList<QSocketNotifier *> notifiers;
	/* Controllers heard from that take messages back: their lights. */
	QList<snd_seq_addr_t> lit;

	/* A sender newly heard: kept where it takes messages. */
	bool heard_from(const snd_seq_addr_t &from) {
		for (const snd_seq_addr_t &one : lit)
			if (one.client == from.client && one.port == from.port) return false;
		snd_seq_port_info_t *info;
		snd_seq_port_info_alloca(&info);
		if (snd_seq_get_any_port_info(seq, from.client, from.port, info) < 0) return false;
		if (!(snd_seq_port_info_get_capability(info) & SND_SEQ_PORT_CAP_WRITE)) return false;
		lit << from;
		return true;
	}

	/* "client:port" by name, as it says itself. */
	QString name_of(int client, int port_number) const {
		snd_seq_client_info_t *client_info;
		snd_seq_port_info_t *port_info;
		snd_seq_client_info_alloca(&client_info);
		snd_seq_port_info_alloca(&port_info);
		QString client_name = QString::number(client), port_name = QString::number(port_number);
		if (snd_seq_get_any_client_info(seq, client, client_info) >= 0)
			client_name = QString::fromUtf8(snd_seq_client_info_get_name(client_info));
		if (snd_seq_get_any_port_info(seq, client, port_number, port_info) >= 0)
			port_name = QString::fromUtf8(snd_seq_port_info_get_name(port_info));
		return client_name + QLatin1Char(':') + port_name;
	}

	/* From a port that sends, unless it is the system's or our own. */
	void connect_from(int client, int port_number) {
		if (client == SND_SEQ_CLIENT_SYSTEM || client == snd_seq_client_id(seq)) return;
		snd_seq_port_info_t *info;
		snd_seq_port_info_alloca(&info);
		if (snd_seq_get_any_port_info(seq, client, port_number, info) < 0) return;
		const unsigned capability = snd_seq_port_info_get_capability(info);
		if ((capability & (SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ)) != (SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ))
			return;
		if (capability & SND_SEQ_PORT_CAP_NO_EXPORT) return;
		snd_seq_connect_from(seq, port, client, port_number);
		ask_positions(client, port_number, capability);
	}

	/*
	 * dj-box's surface, the board or its virtual one, cannot know that
	 * snurra has started again while its USB stayed up, and says no fader
	 * or knob until each is moved: asked by controller 127 on the mixer's
	 * channel (3), it says every position again (agreed with dj-box,
	 * 2026-12-25). Asked of nothing else: another controller may read
	 * the same message as one of its own.
	 */
	void ask_positions(int client, int port_number, unsigned capability) {
		if (lights_port < 0 || !(capability & SND_SEQ_PORT_CAP_WRITE)) return;
		const QString name = name_of(client, port_number);
		if (!name.startsWith(QLatin1String("dj-box surface"))) return;
		snd_seq_event_t event;
		snd_seq_ev_clear(&event);
		snd_seq_ev_set_source(&event, lights_port);
		snd_seq_ev_set_dest(&event, client, port_number);
		snd_seq_ev_set_direct(&event);
		snd_seq_ev_set_controller(&event, 2, 127, 0);
		const int sent = snd_seq_event_output_direct(seq, &event);
		qCInfo(midi_log, "%s asked to say its positions again (controller 127, channel 3): %s", qPrintable(name),
		       sent >= 0 ? "sent" : snd_strerror(sent));
	}
#endif
};

snurra_midi_in::snurra_midi_in(QObject *parent) : QObject(parent), d(std::make_unique<impl>()) {}

snurra_midi_in::~snurra_midi_in() {
#if SNURRA_ALSA
	qDeleteAll(d->notifiers);
	if (d->seq) snd_seq_close(d->seq);
#elif defined(Q_OS_ANDROID)
	if (opened().removeAll(this) > 0 && opened().isEmpty()) QJniObject::callStaticMethod<void>(JAVA, "close", "()V");
#endif
}

int snurra_midi_in::client() const {
#if SNURRA_ALSA
	return d->seq ? snd_seq_client_id(d->seq) : -1;
#else
	return -1;
#endif
}

int snurra_midi_in::port() const {
#if SNURRA_ALSA
	return d->port;
#else
	return -1;
#endif
}

bool snurra_midi_in::open() {
#if SNURRA_ALSA
	if (d->seq) return true;
	if (snd_seq_open(&d->seq, "default", SND_SEQ_OPEN_DUPLEX, SND_SEQ_NONBLOCK) < 0) {
		d->seq = nullptr;
		return false;
	}
	/* The kernel's most, for its 200: a fine wheel turned while a window is
	 * busy fills those, and then all that wait are thrown away, a button's
	 * letting go among them. */
	snd_seq_set_client_pool_input(d->seq, 2000);
	snd_seq_set_client_name(d->seq, "snurra");
	d->port = snd_seq_create_simple_port(d->seq, "controllers", SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE,
	                                     SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
	if (d->port < 0) {
		snd_seq_close(d->seq);
		d->seq = nullptr;
		return false;
	}
	/* Sends only to whom it is told -- no subscriber, so no other program
	 * reads it unasked. */
	d->lights_port = snd_seq_create_simple_port(d->seq, "lights", SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_NO_EXPORT,
	                                            SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
	/* Every port that sends now, and each that appears (the system's
	 * announcements). */
	snd_seq_connect_from(d->seq, d->port, SND_SEQ_CLIENT_SYSTEM, SND_SEQ_PORT_SYSTEM_ANNOUNCE);
	snd_seq_client_info_t *client_info;
	snd_seq_port_info_t *port_info;
	snd_seq_client_info_alloca(&client_info);
	snd_seq_port_info_alloca(&port_info);
	snd_seq_client_info_set_client(client_info, -1);
	while (snd_seq_query_next_client(d->seq, client_info) >= 0) {
		const int client = snd_seq_client_info_get_client(client_info);
		snd_seq_port_info_set_client(port_info, client);
		snd_seq_port_info_set_port(port_info, -1);
		while (snd_seq_query_next_port(d->seq, port_info) >= 0) d->connect_from(client, snd_seq_port_info_get_port(port_info));
	}
	const int count = snd_seq_poll_descriptors_count(d->seq, POLLIN);
	std::vector<pollfd> fds(size_t(std::max(0, count)));
	snd_seq_poll_descriptors(d->seq, fds.data(), unsigned(fds.size()), POLLIN);
	for (const pollfd &fd : fds) {
		QSocketNotifier *notifier = new QSocketNotifier(fd.fd, QSocketNotifier::Read);
		d->notifiers << notifier;
		connect(notifier, &QSocketNotifier::activated, this, [this] {
			snd_seq_event_t *in = nullptr;
			while (snd_seq_event_input(d->seq, &in) >= 0 && in) {
				snurra_midi_event event;
				event.at_us = snurra_clock_us();
				event.port = d->name_of(in->source.client, in->source.port);
				switch (in->type) {
				case SND_SEQ_EVENT_PORT_START:
					d->connect_from(in->data.addr.client, in->data.addr.port);
					continue;
				case SND_SEQ_EVENT_NOTEON:
					event.channel = in->data.note.channel + 1;
					event.number = in->data.note.note;
					event.value = in->data.note.velocity;
					/* A note on of velocity 0 is the common note off. */
					event.kind = event.value > 0 ? snurra_midi_event::note_on : snurra_midi_event::note_off;
					break;
				case SND_SEQ_EVENT_NOTEOFF:
					event.channel = in->data.note.channel + 1;
					event.number = in->data.note.note;
					event.kind = snurra_midi_event::note_off;
					break;
				case SND_SEQ_EVENT_CONTROLLER:
					event.channel = in->data.control.channel + 1;
					event.number = int(in->data.control.param);
					event.value = in->data.control.value;
					event.kind = snurra_midi_event::cc;
					break;
				case SND_SEQ_EVENT_PITCHBEND:
					event.channel = in->data.control.channel + 1;
					event.value = in->data.control.value + 8192;
					event.kind = snurra_midi_event::bend;
					break;
				default:
					/* Clock, active sensing, the rest: never a control. */
					continue;
				}
				if (d->heard_from(in->source)) emit controller_seen();
				emit received(event);
			}
		});
	}
	return true;
#elif defined(Q_OS_ANDROID)
	if (opened().contains(this)) return true;
	if (!java_ready()) return false;
	if (opened().isEmpty()) {
		const QJniObject context = QNativeInterface::QAndroidApplication::context();
		if (!QJniObject::callStaticMethod<jboolean>(JAVA, "open", "(Landroid/content/Context;)Z", context.object())) return false;
	}
	opened() << this;
	return true;
#else
	return false;
#endif
}

void snurra_midi_in::send(int channel, bool note, int number, int value) {
#if SNURRA_ALSA
	if (!d->seq || d->lights_port < 0) return;
	for (const snd_seq_addr_t &to : d->lit) {
		snd_seq_event_t event;
		snd_seq_ev_clear(&event);
		snd_seq_ev_set_source(&event, d->lights_port);
		snd_seq_ev_set_dest(&event, to.client, to.port);
		snd_seq_ev_set_direct(&event);
		if (note) snd_seq_ev_set_noteon(&event, channel - 1, number, value);
		else snd_seq_ev_set_controller(&event, channel - 1, number, value);
		snd_seq_event_output_direct(d->seq, &event);
	}
#elif defined(Q_OS_ANDROID)
	if (!opened().contains(this)) return;
	const jbyte bytes[3] = { jbyte((note ? 0x90 : 0xb0) | ((channel - 1) & 0x0f)), jbyte(number & 0x7f), jbyte(value & 0x7f) };
	QJniEnvironment env;
	jbyteArray data = env->NewByteArray(3);
	env->SetByteArrayRegion(data, 0, 3, bytes);
	QJniObject::callStaticMethod<void>(JAVA, "send", "([B)V", data);
	env->DeleteLocalRef(data);
#else
	(void)channel;
	(void)note;
	(void)number;
	(void)value;
#endif
}

/* ---- a player's controllers ------------------------------------------- */

namespace {

class event_hook : public QObject {
public:
	explicit event_hook(std::function<bool(QObject *, QEvent *)> hook, QObject *parent) : QObject(parent), m_hook(std::move(hook)) {}
	bool eventFilter(QObject *watched, QEvent *event) override { return m_hook(watched, event); }

private:
	std::function<bool(QObject *, QEvent *)> m_hook;
};

const char *const CONTROL_PROPERTY = "snurra_control";

}   // namespace

snurra_controller::snurra_controller(const QString &player, apply_t apply, QObject *parent)
    : QObject(parent), m_player(player), m_apply(std::move(apply)) {}

bool snurra_controller::open() {
	if (m_midi) return true;
	m_midi = new snurra_midi_in(this);
	if (!m_midi->open()) {
		delete m_midi;
		m_midi = nullptr;
		return false;
	}
	m_bindings.load();
	m_loaded_us = snurra_clock_us();
	connect(m_midi, &snurra_midi_in::received, this, [this](const snurra_midi_event &event) { received(event); });
	/* A controller come: everything it shows, sent again. */
	connect(m_midi, &snurra_midi_in::controller_seen, this, [this] {
		m_lit.clear();
		send_lights();
	});
	return true;
}

int snurra_controller::import_mapping(const QByteArray &xml, QStringList *skipped) {
	const int bound = m_bindings.import_mixxx(xml, skipped);
	if (bound < 0) return bound;
	m_bindings.save();
	m_lit.clear();
	return bound;
}

int snurra_controller::import_bindings(const QByteArray &text, QStringList *skipped) {
	/* Onto what another process may have learned since. */
	m_bindings.load();
	const int taken = m_bindings.import_lines(QString::fromUtf8(text).split(QLatin1Char('\n')), skipped);
	if (taken < 0) return taken;
	m_bindings.save();
	m_lit.clear();
	return taken;
}

void snurra_controller::show_lights(std::function<double(const QString &control)> value_of) {
	m_value_of = std::move(value_of);
	if (!m_lights_timer) {
		m_lights_timer = new QTimer(this);
		m_lights_timer->setInterval(100);
		connect(m_lights_timer, &QTimer::timeout, this, [this] { send_lights(); });
		m_lights_timer->start();
		/* A light changes with what plays or a press (motion.h). */
		snurra_motion::shared().follow(m_lights_timer);
	}
}

void snurra_controller::send_lights() {
	if (!m_midi || !m_value_of) return;
	const QList<snurra_bindings::light> &lights = m_bindings.lights();
	for (int i = 0; i < lights.size(); ++i) {
		const snurra_bindings::light &one = lights.at(i);
		QString control = one.control;
		/* Another player's light is that player's to send. */
		const int colon = int(control.indexOf(QLatin1Char(':')));
		if ((colon < 0 ? QString() : control.left(colon)) != m_player) continue;
		if (colon >= 0) control = control.mid(colon + 1);
		const double value = m_value_of(control);
		const int sent = value >= one.minimum && value <= one.maximum ? one.on : one.off;
		const auto was = m_lit.constFind(i);
		if (was != m_lit.constEnd() && *was == sent) continue;
		m_lit[i] = sent;
		if (sent >= 0) m_midi->send(one.channel, one.note, one.number, sent);
	}
}

void snurra_controller::name_widget(QWidget *widget, const QString &control) {
	if (!widget) return;
	widget->setProperty(CONTROL_PROPERTY, control);
	if (!m_filter) {
		m_filter = new event_hook(
		        [this](QObject *watched, QEvent *event) {
			        QWidget *widget = qobject_cast<QWidget *>(watched);
			        const QString name = widget ? widget->property(CONTROL_PROPERTY).toString() : QString();
			        if (name.isEmpty() || !m_midi) return false;
			        if (event->type() == QEvent::MouseButtonPress
			            && (m_learn_mode || (static_cast<QMouseEvent *>(event)->modifiers() & Qt::AltModifier))) {
				        QString control = name;
				        /* An EQ is one line over its bands: a DJ's low, mid or
				         * high, by the frequency under the hand (eq.h). */
				        if (control.endsWith(QLatin1String("_eq"))) {
					        const double hz = snurra_eq_hz_at(static_cast<QMouseEvent *>(event)->position().x() / std::max(1, widget->width()));
					        const int part = snurra_eq::part_of(snurra_eq::fine_at(hz));
					        control += part == 0 ? QStringLiteral("_low") : part == 1 ? QStringLiteral("_mid") : QStringLiteral("_high");
				        }
				        /* The touch pad's surface: a way by where the hand is, as
				         * its words say -- up on its upper half, across below. */
				        if (control == QLatin1String("pad"))
					        control += static_cast<QMouseEvent *>(event)->position().y() < widget->height() / 2.0 ? QStringLiteral("_up") : QStringLiteral("_across");
				        start(control);
				        return true;   /* a learn, not a use of the control */
			        }
			        if (event->type() == QEvent::MouseButtonRelease && !m_learning.isEmpty()) {
				        finish(true);
				        return true;
			        }
			        return false;
		        },
		        this);
	}
	widget->installEventFilter(m_filter);
}

void snurra_controller::start(const QString &control) {
	m_learning = control;
	m_learn.start(snurra_clock_us());
	if (!m_timer) {
		m_timer = new QTimer(this);
		m_timer->setInterval(20);
		connect(m_timer, &QTimer::timeout, this, [this] { finish(false); });
	}
	m_timer->start();
	snurra_hint(QCursor::pos(), tr("Move the control for %1").arg(control));
}

void snurra_controller::finish(bool final) {
	if (m_learning.isEmpty()) return;
	const snurra_midi_learn::verdict found = m_learn.decide(final);
	if (found.state == snurra_midi_learn::verdict::waiting) return;
	if (found.state == snurra_midi_learn::verdict::clear) {
		/* Named for this player, unless it is the deck view's. */
		QString control = m_player.isEmpty() ? m_learning : m_player + QLatin1Char(':') + m_learning;
		/* A jog wheel's touch is a button learned on the same record as
		 * its turn, and bound beside it rather than in its place. */
		if (control.endsWith(QLatin1String("_jog")) && found.kind == snurra_control_kind::button)
			control += QStringLiteral("_touch");
		/* A knob learned on the loop is its length, beside the button
		 * that turns it on: a controller's loop encoder, turned and pushed. */
		if (control.endsWith(QLatin1String("_loop")) && found.kind != snurra_control_kind::button) control += QStringLiteral("_size");
		/* A button learned on the touch pad is its touch, either half. */
		if ((control.endsWith(QLatin1String("pad_up")) || control.endsWith(QLatin1String("pad_across"))) && found.kind == snurra_control_kind::button)
			control = control.left(control.lastIndexOf(QLatin1Char('_'))) + QStringLiteral("_touch");
		m_bindings.load();   /* another player may have learned since */
		m_bindings.bind(found.control, control, found.kind);
		m_bindings.save();
		snurra_hint(QCursor::pos(), QStringLiteral("%1 -> %2").arg(m_bindings.name_of(found.control), control));
	} else {
		snurra_hint(QCursor::pos(), found.why);
	}
	m_learning.clear();
	m_learn.stop();
	if (m_timer) m_timer->stop();
}

void snurra_controller::stop_learning() {
	m_learning.clear();
	m_learn.stop();
	if (m_timer) m_timer->stop();
}

void snurra_controller::received(const snurra_midi_event &event) {
	/* A hand on a controller, as on the screen: what shows looks again
	 * (motion.h). */
	snurra_motion::shared().wake("a controller");
	m_learn.see(event);
	if (!m_learning.isEmpty()) return;   /* while learning, nothing moves */
	/* Another process may have learned one since: read again, at most
	 * once a second. */
	if (event.at_us - m_loaded_us > 1000000) {
		const int lights = int(m_bindings.lights().size());
		m_bindings.load();
		m_loaded_us = event.at_us;
		if (m_bindings.lights().size() != lights) m_lit.clear();
	}
	snurra_control_kind kind = snurra_control_kind::absolute;
	bool inverted = false;
	int turn = 0;
	QString control = m_bindings.control_for(event.control(), &kind, &inverted, &turn);
	snurra_midi_event heard = event;
	heard.turn = turn;
	/* A fine control (a controller and its partner 32 above, MIDI's 14
	 * bits): either half moves it, the two read as one value of 0 to
	 * 16383, given on as a bend's -- so a 14-bit fader is not stepped in
	 * 128ths. The finer half is bound by its coarse one. */
	if (event.kind == snurra_midi_event::cc && event.number < 64) {
		QString coarse = event.control();
		snurra_control_kind coarse_kind = kind;
		if (control.isEmpty() && event.number >= 32) {
			snurra_midi_event partner = event;
			partner.number = event.number - 32;
			coarse = partner.control();
			control = m_bindings.control_for(coarse, &coarse_kind, &inverted);
			if (coarse_kind != snurra_control_kind::fine) control.clear();
			else m_finer[coarse] = event.value;
		} else if (kind == snurra_control_kind::fine) {
			m_coarse[coarse] = event.value;
		}
		if (!control.isEmpty() && coarse_kind == snurra_control_kind::fine) {
			kind = snurra_control_kind::fine;
			heard.kind = snurra_midi_event::bend;
			heard.value = m_coarse.value(coarse) * 128 + m_finer.value(coarse);
		}
	}
	if (control.isEmpty()) return;
	/* Upside down: a fader's top its control's bottom. */
	if (inverted && (kind == snurra_control_kind::absolute || kind == snurra_control_kind::fine || kind == snurra_control_kind::bend))
		heard.value = (heard.kind == snurra_midi_event::bend ? 16383 : 127) - heard.value;
	/* Another player's binding is that player's to take. */
	const int colon = int(control.indexOf(QLatin1Char(':')));
	const QString player = colon < 0 ? QString() : control.left(colon);
	if (player != m_player) return;
	if (colon >= 0) control = control.mid(colon + 1);
	m_apply(control, kind, heard);
}
