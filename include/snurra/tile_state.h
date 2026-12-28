#ifndef SNURRA_TILE_STATE_H
#define SNURRA_TILE_STATE_H

#include <QDataStream>

#include <algorithm>
#include <cmath>
#include <QIODevice>
#include <QList>
#include <QPair>
#include <QString>

#include <vector>

#include "snurra/clock.h"
#include "snurra/eq.h"

/*
 * What a tile is playing, as it moves between processes (project.md
 * sec 3b): enough for the process taking it to go on from the same
 * place. The position is a sample, stamped with the time on the shared
 * clock (clock.h) at which that position is heard, so the taker
 * extrapolates across the handover rather than restarting from where the
 * giver was when it began to send. Microseconds, because a taker that
 * should sound in step with the giver to within a frame needs better
 * than a millisecond.
 */
/* How deep players may nest in a state read off the wire. */
constexpr int SNURRA_PLAYER_DEPTH = 16;

/* What a lane's automation draws (project.md sec 3b, "Automation"): the
 * EQ's three parts and the filter; the lane's strip -- its level, its pan,
 * its mute -- and the knob's colour effect, as snurra_deck::automation_t
 * numbers them. New curves go at the end: the set's file names them, the
 * chooser's entries are numbered by them. */
enum snurra_automation_curve {
	SNURRA_AUTO_LOW,
	SNURRA_AUTO_MID,
	SNURRA_AUTO_HIGH,
	SNURRA_AUTO_FILTER,
	SNURRA_AUTO_LANE_LEVEL,
	SNURRA_AUTO_PAN,
	SNURRA_AUTO_MUTE,
	SNURRA_AUTO_COLOUR,
	SNURRA_AUTOMATIONS
};

/* A curve's value where it changes nothing: a lane level's whole, else 0
 * (no dB, the middle, heard). */
inline float snurra_automation_neutral(int curve) {
	return curve == SNURRA_AUTO_LANE_LEVEL ? 1.0f : 0.0f;
}
/* Whether a curve steps from point to point rather than running a line
 * between them: the mute, a switch. */
inline bool snurra_automation_steps(int curve) {
	return curve == SNURRA_AUTO_MUTE;
}
/* A value kept in its curve's bounds: an EQ part's -24 to +6 dB or a
 * kill; the filter's, the pan's and the colour's -1 to 1; the lane
 * level's share of the strip's, 0 to 1; the mute's 1 muted or 0. */
inline float snurra_automation_bounded(int curve, float value) {
	if (!std::isfinite(value)) return snurra_automation_neutral(curve);
	switch (curve) {
	case SNURRA_AUTO_LOW:
	case SNURRA_AUTO_MID:
	case SNURRA_AUTO_HIGH: return value <= -24.5f ? SNURRA_EQ_KILL : std::clamp(value, -24.0f, 6.0f);
	case SNURRA_AUTO_LANE_LEVEL: return std::clamp(value, 0.0f, 1.0f);
	case SNURRA_AUTO_MUTE: return value >= 0.5f ? 1.0f : 0.0f;
	default: return std::clamp(value, -1.0f, 1.0f);
	}
}
/* Whether a curve's points are in the EQ's dB, where a kill is a value. */
inline bool snurra_automation_in_db(int curve) {
	return curve >= SNURRA_AUTO_LOW && curve <= SNURRA_AUTO_HIGH;
}

struct snurra_tile_state {
	QString source;            /* a path, or a name source.h knows */
	qint64 duration_us = 0;
	qint64 position_us = 0;    /* heard at sampled_at_us */
	qint64 sampled_at_us = 0;  /* snurra_clock_us() */
	bool playing = false;
	int level = 100;           /* per cent */
	int row = 0;               /* the place in a group: row is a lane (stack), */
	int column = 0;            /* column the sequence (train) */

	/*
	 * Whether its controls are out (project.md sec 3c): the first tile
	 * opens with them and plays; the rest open as a waveform alone,
	 * paused, until their controls are pulled out.
	 */
	bool controls = true;

	/*
	 * Its envelope (project.md sec 3b, step 5): points of (microseconds
	 * into the track, gain 0 to 1), in order; none is 1 throughout. In the
	 * track's own time, so it goes with the track wherever it plays.
	 */
	QList<QPair<qint64, float>> envelope;

	/*
	 * Its automation (project.md sec 3b, "Automation"): for each of
	 * SNURRA_AUTOMATIONS, points of (microseconds into the track, value),
	 * in order -- an EQ part's dB added to its knob, -24 to +6 or
	 * SNURRA_EQ_KILL; the filter's position added to its knob's, -1 to 1;
	 * the lane level's share of the strip's level, 0 to 1; the pan's added
	 * to the strip's; the mute's 1 muted from that point on, 0 heard; the
	 * colour's added to the knob's colour effect (snurra_automation_bounded).
	 * None: the knob or the strip alone. In the track's own time, as the
	 * envelope.
	 */
	QList<QPair<qint64, float>> automation[SNURRA_AUTOMATIONS];
	bool automated() const {
		for (const auto &curve : automation)
			if (!curve.isEmpty()) return true;
		return false;
	}

	/* How far the track is ahead of its lane's time, in microseconds: a
	 * nudge's, so a lane lined up by ear stays lined up (sec 4). */
	qint64 offset_us = 0;

	/* Track frames a frame out, and whether the pitch stays as it moves
	 * (key lock): the deck's (sec 4). */
	float tempo = 1;
	/* On by default (the holder, 2026-11-25: "when speed is changed we
	 * leave the pitch/tone unaltered by default, not needing to press the
	 * key button first"): a tempo change keeps the pitch. */
	bool key_lock = true;

	/* Which of the file's sound tracks plays, as source.h numbers them: a
	 * stem's lane (project.md sec 3e), or a film's language; -1 the file's
	 * own choice. */
	int audio_track = -1;

	/* On a lane's first tile: where the lane begins on the group's
	 * timeline, in microseconds -- a lane may start later than the
	 * timeline does (project.md sec 3b). */
	qint64 lane_start_us = 0;

	/* On a lane's first tile, as its begin: the lane's strip (project.md
	 * sec 3b, "A strip at each lane's left") -- its level in per cent over
	 * every track's own, muted, soloed. Solo silences every lane not
	 * soloed; a lane muted is silent whatever. */
	int lane_level = 100;
	bool lane_muted = false;
	bool lane_solo = false;
	/* And where the lane stands between the sides, -100 left to 100
	 * right, 0 as it is (snurra_deck::set_pan). */
	int lane_pan = 0;

	/* The cue point, a DJ's (project.md sec 4): microseconds into the
	 * track, -1 for none. */
	qint64 cue_us = -1;

	/* The EQ: its bands and each one's dB, -24 to +6 or SNURRA_EQ_KILL
	 * (eq.h); a DJ's three unless split. */
	snurra_eq eq;

	/* The key moved on its own, in semitones (deck.h). */
	int key_shift = 0;

	/* Its stems as heard, drums, bass, other, vocals: 1 up, 0 off
	 * (deck.h's stem levels). Empty, or shorter, all up: what a deck
	 * gives the track as its stems come, and gives back. */
	QList<float> stem_levels;

	/* On a train's later tile: how long it crosses the one before, in
	 * microseconds out, where it was dragged to come in (project.md sec
	 * 3b); -1 the train's own, 5 s on the bars (snurra_train_overlap). */
	qint64 overlap_us = -1;

	/* On a train's later tile: it and the one before cross as a hand did
	 * it on their faders, which both envelopes hold, so the train does not
	 * fade them over again (sec 3f, step 5). */
	bool hand_faded = false;

	/* Where it ends, microseconds into the track, where that is before the
	 * track's own end: a hand faded it out there, the next one sounding.
	 * `duration_us` is then this too. -1: the track's own end. */
	qint64 end_us = -1;

	/* A part of the file taken as a track, one tune of a mix (project.md
	 * #auto-dj-parts): where it begins and ends in the file. Its place in
	 * a train is its beginning's, where `offset_us` moves it on from; and
	 * `to_us`, -1 for the file's end, is the end it has again when one
	 * stepped to early is taken back. */
	qint64 from_us = 0;
	qint64 to_us = -1;

	/* Where the sound comes from, where it is not `source` itself: a film
	 * whose picture and sound are two streams, as a site serves them
	 * (mplayer's -audiofile, mpv's --audio-file). Empty: the source's. */
	QString sound;
	const QString &sound_source() const { return sound.isEmpty() ? source : sound; }

	/* A tracklist given from outside, as (microseconds in, title), in
	 * order: mpv's --chapters-file, as hydra hands a streamed set's. Held
	 * here, not as the file's name, since the file is the giver's to
	 * overwrite. Empty: the source's own chapters, where it has any. */
	QList<QPair<qint64, QString>> chapters;

	/* A player inside this tile (project.md sec 3f): where not empty, the
	 * tile plays these tiles' output, the sum of all their decks, as its
	 * track -- a channel with a prepared mix in it. A tree: a player is
	 * moved into a tile, never shared, so it cannot contain itself.
	 * std::vector, which takes the element type before it is complete. */
	std::vector<snurra_tile_state> player;

	/* Where it is at `now`, carried along from the sample -- either way,
	 * since a sample's time can be just ahead, when it is heard -- at its
	 * tempo: the track's time goes that much faster than the clock's, so
	 * a handover at +8 % landed 44 ms off, and a mirror drifted. */
	qint64 position_now(qint64 now = snurra_clock_us()) const {
		if (!playing) return position_us;
		const double gone = double(now - sampled_at_us) * double(tempo > 0 ? tempo : 1);
		return qBound<qint64>(0, position_us + qint64(std::llround(gone)), qMax<qint64>(0, duration_us));
	}
};

/* What a lane's strip lets through of its tracks, from its first tile's
 * state: nothing muted, nothing while another lane is soloed and it is
 * not, else its level. The window's decks and a render alike. */
inline float snurra_lane_gain(const snurra_tile_state &first, bool any_solo) {
	if (first.lane_muted || (any_solo && !first.lane_solo)) return 0.0f;
	return float(std::clamp(first.lane_level, 0, 100)) / 100.0f;
}

/* Each track's share by its lane's strip, for states in timeline order --
 * rows, each in column order, as a player unfolded across the decks keeps
 * them: a lane's first track says it for the lane (snurra_lane_gain). */
inline std::vector<float> snurra_lane_gains(const std::vector<snurra_tile_state> &in_order) {
	bool any_solo = false;
	for (size_t i = 0; i < in_order.size(); ++i)
		if (i == 0 || in_order[i].row != in_order[i - 1].row) any_solo = any_solo || in_order[i].lane_solo;
	std::vector<float> gains(in_order.size(), 1.0f);
	const snurra_tile_state *first = nullptr;
	for (size_t i = 0; i < in_order.size(); ++i) {
		if (!first || first->row != in_order[i].row) first = &in_order[i];
		gains[i] = snurra_lane_gain(*first, any_solo);
	}
	return gains;
}

inline QDataStream &operator<<(QDataStream &out, const snurra_tile_state &state) {
	out << state.source << state.duration_us << state.position_us << state.sampled_at_us << state.playing
	           << qint32(state.level) << qint32(state.row) << qint32(state.column) << state.controls << state.envelope << state.offset_us << state.tempo << state.key_lock << qint32(state.audio_track) << state.lane_start_us << state.cue_us << state.eq.splits;
	for (float db : state.eq.db) out << db;
	for (float db : state.eq.part) out << db;
	out << qint32(state.key_shift) << state.overlap_us << state.sound << state.chapters << state.hand_faded << state.end_us
	    << state.from_us << state.to_us << state.stem_levels << qint32(state.lane_level)
	    << state.lane_muted << state.lane_solo << qint32(state.lane_pan);
	for (const auto &curve : state.automation) out << curve;
	out << quint32(state.player.size());
	for (const snurra_tile_state &inner : state.player) out << inner;
	return out;
}

/*
 * A list read with its count checked first. Qt's own reader reserves the
 * count a stream gives before it reads an element, so bytes that are not
 * a list -- a stranger on a socket, a frame cut short -- asked for 140 GB
 * (found by fuzzing the wire, 2026-11-24): refused by the machine and
 * passed over by Qt in a plain build, but an out-of-memory under ASan,
 * where it stopped the fuzzer from going further. No list
 * here holds more elements than its stream has bytes left, so a count past
 * that marks the stream corrupt instead. Written by Qt's own writer: a
 * 32-bit count, then the elements.
 */
template <typename T>
inline QDataStream &snurra_read_list(QDataStream &in, QList<T> &list) {
	list.clear();
	quint32 count = 0;
	in >> count;
	if (in.status() != QDataStream::Ok) return in;
	const qint64 left = in.device() ? in.device()->bytesAvailable() : 0;
	if (qint64(count) > left) {
		in.setStatus(QDataStream::ReadCorruptData);
		return in;
	}
	for (quint32 i = 0; i < count && in.status() == QDataStream::Ok; ++i) {
		T one;
		in >> one;
		if (in.status() == QDataStream::Ok) list.append(std::move(one));
	}
	return in;
}

inline QDataStream &operator>>(QDataStream &in, snurra_tile_state &state) {
	qint32 level = 0;
	qint32 row = 0;
	qint32 column = 0;
	qint32 audio_track = -1;
	qint32 key_shift = 0;
	in >> state.source >> state.duration_us >> state.position_us >> state.sampled_at_us >> state.playing >> level
	   >> row >> column >> state.controls;
	snurra_read_list(in, state.envelope);
	in >> state.offset_us >> state.tempo >> state.key_lock >> audio_track >> state.lane_start_us >> state.cue_us >> state.eq.splits;
	for (float &db : state.eq.db) in >> db;
	for (float &db : state.eq.part) in >> db;
	state.eq.splits = quint16((state.eq.splits | snurra_eq::THREE) & snurra_eq::TWELVE);
	in >> key_shift >> state.overlap_us >> state.sound;
	snurra_read_list(in, state.chapters);
	in >> state.hand_faded >> state.end_us >> state.from_us >> state.to_us;
	snurra_read_list(in, state.stem_levels);
	qint32 lane_level = 100;
	qint32 lane_pan = 0;
	in >> lane_level >> state.lane_muted >> state.lane_solo >> lane_pan;
	state.lane_level = std::clamp(int(lane_level), 0, 100);
	state.lane_pan = std::clamp(int(lane_pan), -100, 100);
	for (auto &curve : state.automation) snurra_read_list(in, curve);
	quint32 inner = 0;
	in >> inner;
	/* No more than a stream can hold: a count read from bytes that are not
	 * a state must not reserve a gigabyte. */
	state.player.clear();
	/* And no deeper than a person nests players: each level is a call. */
	static thread_local int depth = 0;
	if (inner > 0 && depth >= SNURRA_PLAYER_DEPTH) {
		in.setStatus(QDataStream::ReadCorruptData);
		return in;
	}
	++depth;
	for (quint32 i = 0; i < inner && in.status() == QDataStream::Ok && !in.atEnd(); ++i) {
		snurra_tile_state one;
		in >> one;
		state.player.push_back(std::move(one));
	}
	--depth;
	state.key_shift = key_shift;
	state.level = level;
	state.row = row;
	state.column = column;
	state.audio_track = audio_track;
	return in;
}

#endif
