#ifndef SNURRA_TILE_H
#define SNURRA_TILE_H

#include <QColor>
#include <QElapsedTimer>
#include <QImage>
#include <QPointer>
#include <QStringList>
#include <QWidget>

#include <atomic>
#include <functional>
#include <memory>
#include <thread>
#include <utility>
#include <vector>

#include "snurra/beats.h"
#include "snurra/deck.h"
#include "snurra/scan_steps.h"
#include "snurra/source.h"
#include "snurra/tile_state.h"
#include "snurra/video.h"

class QMenu;
class QGridLayout;
class QHBoxLayout;
class QLabel;
class QTimer;
class QVBoxLayout;
class QSlider;
class QBoxLayout;
class QToolButton;
class snurra_bytes;
struct snurra_beat_map;
class snurra_deck;
class snurra_timeline;
class snurra_engine;
class snurra_peaks;
class snurra_video_view;
class snurra_subtitles;
class snurra_waveform;

/*
 * One tile (project.md sec 3b, 3c): compact, resizeable, a waveform
 * always, and its controls only when pulled out. The first tile opens
 * with them and plays; the others open as a waveform alone, paused, so a
 * screen of tiles is not a screen of control panels. The controls are
 * play and pause, the position and a level, all of them the deck's: the
 * tile shows what the engine is playing rather than keeping a clock of
 * its own. The title is the handle: dragged, it asks its window to move,
 * or, in a group, to be pulled out.
 */
class snurra_tile : public QWidget {
	Q_OBJECT

public:
	/* `deck` is the engine's, and outlives the tile when a handover's
	 * fade is still sounding after the tile has gone. */
	snurra_tile(const snurra_tile_state &state, snurra_deck *deck, QWidget *parent = nullptr);
	~snurra_tile() override;

	/*
	 * A tile in a program of its own (project.md sec 1: BeerSSH's tile,
	 * fuzzypickles' player), playing `bytes` -- from its transport, still
	 * arriving or not -- or, without them, what `state.source` names. It
	 * owns its deck in `engine` and retires it when the tile goes, so a
	 * closed tile never leaves a deck playing. No window of its own, no
	 * socket: a widget to put in the consumer's layout.
	 *
	 * Its waveform needs a second read of the track. With `peak_bytes` --
	 * a second snurra_bytes over the same track, for a consumer to whom
	 * that read is cheap -- it is drawn from them, as far as they are
	 * here; without, it is the stand-in, so a transport that pays per read
	 * (SFTP) never pays twice.
	 */
	/* `taking`: a handover's taker -- its deck silent and in step with the
	 * giver's position until fade() brings it in (snurra_dj). */
	static snurra_tile *embedded(snurra_engine &engine, const snurra_tile_state &state,
	                             std::shared_ptr<snurra_bytes> bytes, QWidget *parent = nullptr,
	                             std::shared_ptr<snurra_bytes> peak_bytes = nullptr, bool taking = false,
	                             const snurra_deck *after = nullptr);
	/* `after`: silent until that deck of the engine's has played out, then
	 * on from its very last frame (snurra_deck::waits_for). */
	/* What a deck for `state` starts with, at `rate`: its sound, where it
	 * stands, its level, its track -- and a player in it, opened as its
	 * source (project.md sec 3f). */
	static snurra_deck::start_t start_for(const snurra_tile_state &state, int rate);
	/* Seconds of what each new tile's deck has played kept for a scratch
	 * (snurra_deck's history): set by the deck view, whose decks are
	 * scratched; 0, the default, for a window's, which are not. */
	static void set_scratch_seconds(double seconds);
	/* A deck made from then on opens its track's stems beside it, where
	 * it has some -- a stem file played as its mix, or a plain track
	 * separated before (separate.h) -- each with a level of its own:
	 * set by the deck view; a window's lanes are stems already. */
	static void set_stems_on_decks(bool on);
	/* A tune marked played added to the night's history crate
	 * (snurra_library::add_to_history): the deck view's. */
	static void set_history_on_decks(bool on);
	/* The file holding `state`'s stems, or empty. */
	static QString stems_for(const snurra_tile_state &state);
	/* An embedded tile's deck retired at `at_us` on the shared clock, not
	 * when the tile goes: a deck handed over sounds on through its fade. */
	void retire_deck_at(int64_t at_us);
	snurra_deck *deck() const { return m_deck; }

	/* As it is now, sampled this moment, for a handover. */
	snurra_tile_state state() const;

	void set_playing(bool playing);
	bool playing() const { return m_state.playing; }

	/*
	 * In a window's group (project.md sec 3b, step 4), play, pause and
	 * seek are the group's: the tile asks (play_requested, seek_requested)
	 * and the group moves every lane at once. Alone, or embedded, the tile
	 * does them itself.
	 */
	void set_grouped(bool grouped);
	void request_playing(bool playing);
	/* Its play button, wherever its controls are (a window takes them
	 * out into a drawer of its own): a controller names it. */
	QWidget *play_button() const;
	/* Plays `frame` from the moment `at_us` on the shared clock, any fade
	 * done with; or holds at `frame`, paused. */
	void play_from(int64_t frame, qint64 at_us);
	void hold_at(int64_t frame);
	/* Frames, at the deck's rate: where it is now, and how long. */
	int64_t frame_now() const;
	int64_t length_frames() const;
	/* Opened and with no length of its own: a live stream, a radio. Its
	 * time counts up with nothing to count to, and it cannot be sought. */
	bool live() const;
	/* A time as a clock says it: m:ss, or h:mm:ss past an hour. */
	static QString clock_text(qint64 us);
	void set_controls(bool out);
	/* A play button in its title row, shown while the controls are in,
	 * and pushing them in no longer stops it: a host's compact player
	 * (embed.h's snurra_media::compact). Off by default. */
	void set_play_in_bar(bool shown);
	/* To `position_us` in its track, as a click on the waveform goes. */
	void seek_to(qint64 position_us) { seek(position_us); }
	/* On a deck beside the mixer: what the deck's head and the mixer's
	 * strip hold -- play, cue, sync, level, EQ -- not shown here too. */
	void set_on_mixer(bool on);
	/* Its play, cue and sync stand elsewhere -- a deck's head -- with no
	 * mixer to hold its level and tempo: a phone's layout. */
	void set_transport_elsewhere(bool elsewhere);
	/* For a finger: what is pressed or pulled TOUCH high, some 7 mm on a
	 * phone -- a fader is pulled from anywhere on it, so its cap may
	 * stay small. */
	static constexpr int TOUCH = 42;
	void set_touch(bool touch, bool wide = false);   /* `wide`: in wide rows, a phone on its side */
	/* Nothing of it can be seen -- its window minimized or behind another:
	 * it draws nothing and pulls no pictures, its logic going on. */
	void set_quiet(bool quiet);
	bool quiet() const { return m_quiet; }
	bool on_mixer() const { return m_on_mixer; }
	/* The drawn EQ, opened by hand where the mixer has the knobs. */
	void set_eq_open(bool open);
	bool eq_open() const { return m_eq_open; }
	/* (sec 3b) Its own title row -- name, controls' handle, close -- or,
	 * in a window whose one bar has them, none: named on its waveform
	 * and dragged by it. Shown by default. */
	void set_bar_shown(bool shown);
	/* Its name, and the chapter playing where it has them. */
	QString title() const;
	bool controls() const { return m_state.controls; }
	int row() const { return m_state.row; }
	int column() const { return m_state.column; }
	void set_place(int row, int column);

	/* For the keys (snurra_node::keyPressEvent): seek by an amount, the
	 * level in per cent, and a mute that comes back to where it was. */
	void seek_by(qint64 delta_us);
	/* Where it is in its beat at `now` on the clock, 0 to 1 (0 on the
	 * beat); NaN with no grid. A phase meter's (deck_head.h). */
	double beat_phase(qint64 now) const;
	/* How far its beat is from another's then, the nearer way round, -0.5 to
	 * 0.5 of a beat, positive ahead; of the faster one's beat where one is
	 * at twice the other's tempo. NaN where either has no grid. */
	double beats_apart(const snurra_tile *other, qint64 now) const;
	int level() const { return m_state.level; }
	void set_level(int level);
	/* A channel's gain, as a DJ mixer's (the holder, 2026-11-24: "for
	 * each channel on the mixer we also have gain"), in dB, -12 to +12:
	 * by hand, on top of the level match's trim, before the fader. */
	void set_gain_db(float db);
	float gain_db() const { return m_gain_db; }
	/* The level match's part of its trim; and kept at another's, for one
	 * recording cut into files, which matched a file at a time would step
	 * at every cut. */
	float match_trim() const { return m_match_trim; }
	void keep_match_trim(float trim);
	/* A DJ mixer's filter, -1 low pass to 1 high pass, 0 none
	 * (snurra_deck::set_filter): the channel's, live, not kept in the
	 * tile's state -- a performance's sweep, as the crossfader's. Or,
	 * with another colour chosen, that effect, either way from the
	 * middle (a DJM's Sound Color FX): its knob is this. */
	void set_filter(float position);
	float filter() const { return m_knob; }
	/* The knob's effect, for every deck (mixer/color_fx, kept only where
	 * chosen): the filter, the default; space, a room, the highs cut to
	 * the left and the lows to the right; dub echo, an echo through a low
	 * pass left and a high pass right; noise, noise swept in; crush, fewer
	 * bits and a lower rate; sweep, a gate left and a band pass right;
	 * pitch, the key down left and up right (snurra_fx::play_colour). */
	enum colour_t { colour_filter, colour_space, colour_dub_echo, colour_noise, colour_crush, colour_sweep, colour_pitch };
	static constexpr int COLOURS = colour_pitch + 1;
	static const char *colour_word(int colour);
	static QString colour_name(int colour);
	/* -1 where none is chosen, which follows the default (the filter). */
	static int chosen_colour();
	static void choose_colour(int colour);
	void set_colour(int colour);
	int colour() const { return m_colour; }
	void toggle_mute();

	/* Jumps (project.md sec 4): back or forward by the track's step --
	 * the jump's size where it has a beat, 4 bars at first, a large one
	 * four times it; else 10 s or 60 s, or 5 % or 20 % from ten minutes
	 * up -- and a 10 ms nudge of this tile alone. */
	void jump(int direction, bool large);
	/* That step, in the track's own time; and a jump by any, a loop going
	 * along. */
	qint64 jump_us(bool large) const;
	void jump_by(qint64 delta_us);
	void nudge(int direction);
	QString jump_step(bool large) const;
	/* The size, 2 to this many beats: 0 to 6, 1 beat to 16 bars, a
	 * CDJ's beat jump's; 4 at first. Halved and doubled by one either
	 * way. */
	static constexpr int JUMP_SMALLEST = 0;
	static constexpr int JUMP_LARGEST = 6;
	void set_jump_size(int size);
	int jump_size() const { return m_jump_size; }
	/* By 2 to `size` beats whatever the size chosen, a controller's pad
	 * of its own; with no beat, the step. */
	void jump_beats(int direction, int size);
	/* Where its hook is first heard (the catchiness meter's, beats.h), in
	 * the track's microseconds; -1 where none is known. to_hook() goes
	 * there, as a seek does; the jump menu offers it. */
	qint64 hook_us() const;
	void to_hook();
	snurra_beat_grid beats() const { return m_grid; }
	/*
	 * The beat where it is heard now, or at `frame` of the deck: the grid,
	 * and on a deck whose track's tempo moves -- people playing -- a straight
	 * one laid along its own beats there (beat_map.h), right at that place
	 * and some beats either side. What is cut, set, met or shown on the beat
	 * goes by it; with no grid at all there can be one still.
	 */
	snurra_beat_grid beats_here() const { return beats_at(frame_now()); }
	snurra_beat_grid beats_at(int64_t frame) const;
	/* The grid moved by hand, as a CDJ's grid adjust and Serato's: a beat
	 * where it is heard now; the whole grid earlier or later by `ms`; its
	 * beats twice as many (2) or half (0.5), an analysis's commonest miss.
	 * Kept in place of the one found, until the file changes (beats.h).
	 * None where no beat is known. */
	void beat_here();
	void move_beats(double ms);
	void scale_beats(double factor);
	/* The grid set by hand from the decks' lanes (deck_waves.h, its grid
	 * edit): its first beat and a beat's length, in seconds of the track
	 * -- a bar's one where the first beat is. Kept as the menu's are. */
	void set_grid_by_hand(double first_seconds, double beat_seconds);
	/*
	 * Its parts (sections.h: intro, drop, breakdown, outro, a song's
	 * verses and choruses), for the decks' lanes to colour: looked for
	 * once wanted, or taken from what was kept, as the cues are; none
	 * until then.
	 */
	void want_parts();
	const std::vector<struct snurra_section> &parts() const;
	/* The colour a part of `kind` is known by, its found cue's and its
	 * band's on a lane (snurra_section_kind). */
	static QColor colour_of_part(int kind);
	/* A player in this tile (a deck's, sec 3f): its tracks in timeline
	 * order, 0 where it holds none. */
	int player_tracks() const { return int(m_player_order.size()); }
	const snurra_tile_state &player_track(int track) const { return m_player_order.at(size_t(track)); }
	/* Where track `track` of that player is when this tile's own deck is
	 * at `frame` (timeline frames): the track's frame -- below its own
	 * start before it comes in -- and its tempo within the player. False
	 * for no such track. */
	bool player_track_at(int track, int64_t frame, double &track_frame, double &tempo) const;
	/* The player's track heard now -- the latest come in of those
	 * sounding, a crossfade's next -- as of the last tick; -1 none. */
	int player_sounding() const { return m_player_track >= 0 && m_player_track < player_tracks() ? m_player_track : -1; }
	/* Its beats in its own frames, where known; invalid where not. */
	snurra_beat_grid player_grid(int track) const {
		return track >= 0 && track < int(m_player_grids.size()) ? m_player_grids[size_t(track)] : snurra_beat_grid{};
	}
	void set_beats(const snurra_beat_grid &grid);
	/* How far this tile's track is ahead of its lane's time: nudges. */
	/* In the file: a part's beginning counted in. */
	qint64 offset_us() const { return m_state.from_us + m_state.offset_us; }
	void set_offset_us(qint64 offset) { m_state.offset_us = offset - m_state.from_us; }
	/* Where its lane begins on the group's timeline, kept by the lane's
	 * first tile (tile_state.h) and said on its waveform. */
	qint64 lane_start_us() const { return m_state.lane_start_us; }
	void set_lane_start_us(qint64 us);
	/* Its lane's strip, kept by the lane's first tile as the begin is
	 * (tile_state.h): the window applies it, through the deck's mix. */
	int lane_level() const { return m_state.lane_level; }
	bool lane_muted() const { return m_state.lane_muted; }
	bool lane_solo() const { return m_state.lane_solo; }
	int lane_pan() const { return m_state.lane_pan; }
	void set_lane_strip(int level, bool muted, bool solo, int pan) {
		m_state.lane_level = level < 0 ? 0 : level > 100 ? 100 : level;
		m_state.lane_muted = muted;
		m_state.lane_solo = solo;
		m_state.lane_pan = pan < -100 ? -100 : pan > 100 ? 100 : pan;
	}

	/* Track frames a frame out (1: as recorded), and key lock (sec 4). */
	void set_tempo(float tempo);
	float tempo() const { return m_state.tempo; }
	/* How far the tempo goes either way, as a fraction: 0.16. */
	/* The tempo's reach either way, a fraction: 0.16 for +-16 %. */
	double tempo_range() const { return m_tempo_range / 1000.0; }
	/* In tenths of a per cent, a CDJ's choices: 60, 100, 160 or 500 (its
	 * WIDE, which the deck's 0.25 to 4 holds); 0 the default, 160. The
	 * tempo stays where it is, the slider clamped to show it. */
	void set_tempo_range(int tenths);
	static constexpr int TEMPO_RANGES[4] = { 60, 100, 160, 500 };
	/* The range chosen for every deck, kept (decks/tempo_range); 0 where
	 * none is, which follows the default. */
	static int chosen_tempo_range();
	static void choose_tempo_range(int tenths);
	void set_key_lock(bool on);
	/* The key moved on its own, in semitones (deck.h); its dial follows. */
	void set_key_shift(int semitones);
	/* A beat loop from the beat just played (a DJ's), of the loop's size,
	 * on its own only -- in a window a seek is the group's; off, it plays
	 * on. Its bounds in track frames while on. */
	void set_loop(bool on);
	bool looping() const { return m_looping; }
	int64_t loop_from() const { return m_loop_from; }
	int64_t loop_to() const { return m_loop_to; }
	/* The size, 2 to this many beats: -5 to 5, 1/32 to 32 beats, a
	 * CDJ-3000's and Serato's; 4 at first, 16 beats, the jump's step.
	 * Without a beat, the jump's step halved or doubled as often. Halved
	 * or doubled while on, the loop running is, from its start -- turned
	 * down while it plays, a loop roll's build-up. Under half a beat only
	 * where the deck keeps the loop itself (deck_loops): the tick's timed
	 * seeks held a half beat (250 ms) at 120 BPM and not a quarter. */
	static constexpr int LOOP_SMALLEST = -5;
	static constexpr int LOOP_SMALLEST_TICKED = -1;
	int loop_smallest() const;
	static constexpr int LOOP_LARGEST = 5;
	void set_loop_size(int size);
	int loop_size() const { return m_loop_size; }
	void change_loop(int direction);
	/* A loop by hand: in marks its start (on the beat nearest, with one),
	 * out its end (a whole number of beats on, with one) and loops; out
	 * while looping with no in marked moves the end to here. */
	void loop_in();
	void loop_out();
	int64_t loop_in_frame() const { return m_loop_in; }
	/* Slip (a CDJ's, Serato's): on, a loop, a hand on the record or a
	 * hot cue held moves what is heard while the track runs on beneath at
	 * the deck's tempo; let go, it plays from where the track has got to.
	 * A tile on its own only, as the loop. */
	void set_slip(bool on);
	bool slip() const { return m_slip; }
	/* Where the track beneath has got to, while slipping; -1 else. */
	int64_t slip_frame();
	/* A hand on the record, the deck held (deck.h): through the tile, so
	 * that slip knows the moment. */
	void hold_by_hand(bool on);
	/* A hot cue's pad down and up: in slip, held, it plays from the cue
	 * and back on its release; else down is hot_cue(). */
	void hot_cue_pressed(int index);
	void hot_cue_released();
	bool key_lock() const { return m_state.key_lock; }

	/* Sync (project.md sec 4): asks the window to match this tile's beat to
	 * another's -- tempo, then phase. */
	void request_sync() { emit sync_requested(this); }
	void request_key_sync() { emit key_sync_requested(this); }
	/* The key as heard (beats.h's numbering), -1 for none: its shift,
	 * and without key lock the tempo's -- of the part playing, where the
	 * key moves within the track (snurra_beat_grid::key_parts). */
	int key_heard() const;
	/* The file's key where it plays now, unshifted. */
	int key_here() const;
	/* What the scan heard it sound like where it plays now: the year and
	 * the genre of its part, where they move within the track
	 * (snurra_sound_parts), else the whole's. Told in the beat label's
	 * tooltip. */
	snurra_sound_parts::year_t year_here() const;
	snurra_sound_parts::genre_t genre_here() const;
	const snurra_sound_parts &sound_parts() const { return m_sound_parts; }
	/* How far that is from the file's, in semitones. */
	int key_shift() const;
	/* Its key shift set so its key is the leader's on the Camelot wheel --
	 * the same number, so relative major and minor count as one -- the
	 * smallest way there. False where either has no key. */
	bool match_key_of(const snurra_tile *leader);
	/* Its tempo matched to the leader's beat, and its phase's distance from
	 * the leader's now, in microseconds, for the caller to bend; 0 where
	 * either has no beat. */
	qint64 match_beat_of(const snurra_tile *leader, bool tempo = true);
	/*
	 * What the sync buttons do, chosen on a right-click (the holder,
	 * 2026-12-19: "only sync bpm, only sync to correct starting point"):
	 * both, the tempo alone, or the place in the beat alone. One choice for
	 * every deck, kept (decks/sync); on the buttons, what is chosen.
	 */
	enum sync_t { sync_all, sync_tempo, sync_place };
	static sync_t chosen_sync();
	static void choose_sync(sync_t sync);
	void sync_menu(QWidget *over, const QPoint &at);
	static QString sync_said(sync_t sync, bool button);
	/* Whether a sync holds until it is pressed again (decks/sync_holds, off
	 * unless chosen) rather than matching once, and whether this deck's
	 * does now: the decks' view keeps it (dj.cpp's keep_synced), the
	 * buttons show it. */
	static bool sync_holds();
	static void set_sync_holds(bool holds);
	bool sync_held() const { return m_sync_held; }
	void set_sync_held(bool held);
	/* Paused, played from where it is, on the leader's beat: at the first
	 * moment its place in the beat is the leader's, `ahead_us` from now at
	 * the soonest -- the output's latency, and the reader's time to be there. */
	void start_on_beat_of(const snurra_tile *leader, qint64 ahead_us);
	/* The same on a beat heard at `at_us`, each `seconds` long. */
	void start_on_beat(int64_t at_us, double seconds, qint64 ahead_us);
	/* The same to a beat that is no tile's -- one coming in (live_input.h)
	 * -- heard at `at_us` and `seconds` long, at the tempo nearest this
	 * one's own of it, its half and its double. The tempo set only where
	 * it is off by more than `near`, a share. */
	qint64 match_beat(int64_t at_us, double seconds, bool tempo = true, double near = 0.0003);
	bool match_key(int key);
	/* The sync button offered outside a window's group too (a DJ player's
	 * decks), wherever this track has a beat. */
	void set_sync_available(bool available);
	/* A listener can be plugged in here (a deck view has one, project.md
	 * sec 3f): its "listen" socket shown; and whether the plug is in. */
	void set_listen_available(bool available);
	/*
	 * What is still being made ready of it (the holder, 2026-12-20: "a
	 * loading bar in each widget that might be loading and correctly set
	 * it at each state"): what, in a few words, and how much of that is
	 * done, 0 to 1, or -1 where nobody can say. Empty once nothing is --
	 * all there, failed, or given up alike.
	 */
	struct loading_t {
		QString doing;
		double share = -1;
	};
	loading_t loading() const;
	/* Its stems being made, by whoever has the tile: 0 to 100; -1 no more. */
	void set_separating(int percent);
	void set_listened(bool listened);
	/* A meter under its level of what is heard of it -- the automation's
	 * fades and envelope on top of the hand's level -- where a player
	 * drives it (sec 3f: the fader seen moving with the automation). */
	void set_show_heard(bool show);
	/* Its film's picture closed when it is found, though the controls are
	 * open (the DJ player's decks); its button opens it. Asked before the
	 * picture is found, as right after the tile is made. */
	void set_picture_closed_at_first(bool closed) { m_picture_closed_at_first = closed; }
	/* Where it comes in on a train, as the crossing with the tile before
	 * it, in microseconds; -1 the train's own (tile_state.h). */
	void set_overlap_us(qint64 us);
	/* Whether a hand crossed the one before into it, and where this one
	 * ends before its track does, -1 with it (tile_state.h). */
	void set_hand_faded(bool faded);
	void set_end_us(qint64 us);

	/* The cue (a CDJ's, Traktor's): paused, it is set where the track
	 * stands; playing, the track goes back to it and stops. */
	void cue();

	/* Hot cues (Traktor's, Mixxx's, a CDJ's): eight places in a track,
	 * kept with it -- in the person's data, not the cache, since they are
	 * made by hand -- by its path and sound track, so it opens with them
	 * anywhere. Pressed where none is set, one is set where the track is
	 * heard, on the nearest beat where it has a grid; pressed where one
	 * is, the track goes there, playing on as it was. */
	static constexpr int HOT_CUES = 8;
	void hot_cue(int index);
	void clear_hot_cue(int index);
	/* A cue's own name and colour, kept with it and gone with it: "drop"
	 * rather than 3, on its pad and at its place in the waveforms. None
	 * chosen: its number, in the one blue. */
	static constexpr QRgb HOT_CUE_COLOUR = 0xff30a0f0;
	QString hot_cue_name(int index) const { return index >= 0 && index < HOT_CUES ? m_hot_names[index] : QString(); }
	QRgb hot_cue_colour(int index) const { return index >= 0 && index < HOT_CUES && m_hot_colours[index] ? m_hot_colours[index] : HOT_CUE_COLOUR; }
	void set_hot_cue_name(int index, const QString &name);
	void set_hot_cue_colour(int index, QRgb colour);   /* 0: the one blue */
	/* Set again where the track is heard now, its name and colour kept. */
	void move_hot_cue(int index);
	qint64 hot_cue_us(int index) const { return index >= 0 && index < HOT_CUES ? m_hot_cues[index] : -1; }
	/* A saved loop's length (rekordbox's memory loop, Serato's saved
	 * loop): a hot cue set while a loop plays keeps it, and goes into it
	 * looping; 0 for a plain cue. */
	qint64 hot_loop_us(int index) const { return index >= 0 && index < HOT_CUES ? m_hot_loops[index] : 0; }
	/* Their pads, a row of eight: a deck's (the deck view sets them). */
	void set_hot_cue_pads(bool shown);
	/* Cues found by themselves (sections.h): on a deck, a track with none
	 * set by hand has its first beat, its drops, breakdowns, hook and
	 * outro on its pads, named so, once its beats are known -- while
	 * cues/auto is not off. They are the analysis's until a hand sets,
	 * names, moves or clears one, and then all of them are the person's,
	 * kept as any set by hand. True while they are the analysis's. */
	bool hot_cues_found() const { return m_cues_found; }
	/* Asked for: the places found put on the pads still empty, but for
	 * those a cue is at already. */
	void find_hot_cues();
	static bool finds_hot_cues();
	static void set_finds_hot_cues(bool on);
	/* Its deck's stems (project.md sec 3e; deck.h), a button each, lit
	 * while heard: shown once the deck has some. A level 0 to 1. */
	int stem_count() const;
	float stem_level(int stem) const;
	void set_stem_level(int stem, float level);
	/* A stem through the deck's effects (snurra_deck::set_stem_fx). */
	bool stem_fx(int stem) const;
	void set_stem_fx(int stem, bool on);
	/* The colour its deck is known by (deck_waves.h), its waveform's in
	 * the plain look (wave_style.h): to come in it, played dimmed. An
	 * invalid one, a window's tile: the palette's own two. */
	void set_waveform_colour(const QColor &colour);
	/* The stretch the deck view's lane shows, `from` to `to` seconds of
	 * the track, boxed on this waveform as on Traktor's stripe; none
	 * where `to` is not past `from`. */
	void set_waveform_window(double from, double to);
	/*
	 * Its rows, each of which a deck whose layout places it apart from
	 * the tile is lent (project.md sec 3f), as a window takes the drawers
	 * out: still the tile's, shown and hidden by it, and gone with it;
	 * given back, a row is where it was. By name, in order: "bar" (its
	 * name, which drags it, the video's button and close), "waveform",
	 * and the controls' "jump" (play, cue, the jumps), "position" (where
	 * it is, the envelope, the loop), "pads" (hot cues), "level", "speed"
	 * (the tempo and the beat heard), "keys" (key lock, shift, key sync,
	 * sync) and "eq".
	 */
	static QStringList row_names();
	/* The beat of the one of `tiles` the room hears most -- playing, its
	 * gain the highest -- as when one fell on the shared clock and how
	 * long it is heard to be; 0 seconds where none has a grid. What the
	 * effects over the whole mix keep to (engine.h). */
	static void leading_beat(const QList<snurra_tile *> &tiles, int64_t &at_us, double &seconds);
	void lend_row(const QString &name, QBoxLayout *to);
	void take_row_back(const QString &name);
	/* Chapters, a mix's tracklist (source.h): how many, the title of the
	 * one playing, and mplayer's ! and @ stepping between them. */
	int chapter_count() const { return int(m_chapters.size()); }
	const std::vector<snurra_chapter> &chapters() const { return m_chapters; }
	QString chapter_title() const;
	void step_chapter(int direction);
	/* The EQ (eq.h): low, mid and high in dB, each layout's bands in
	 * those parts moved together; or any layout and its bands. Its line
	 * follows. */
	void set_eq(float low_db, float mid_db, float high_db);
	void set_eq(const snurra_eq &eq);
	/* A kill switch, low, mid or high: the part gone, its knob kept. */
	void set_kill(int part, bool on);
	/* The EQ set to mend how the tune's spectrum is balanced (balance.h),
	 * by what the scan kept of it; false, and nothing touched, where it is
	 * not known or best left alone. */
	bool mend_balance();
	/* That, and on a deck the choice to do it to each tune as it is loaded
	 * (mends_each), in an EQ's menu. */
	void add_mend_menu(QMenu &menu);
	static bool mends_each();
	/* That, for this one: once, as soon as its scan knows its balance, and
	 * not over an EQ set by hand. And whether the EQ it has is that. */
	void mend_itself();
	bool eq_by_itself() const;
	/* As `before` was mended: the same recording, cut into files. */
	void keep_mend(const snurra_tile &before);
	static void set_mends_each(bool on);
	qint64 cue_us() const { return m_state.cue_us; }

	/* The envelope, as in snurra_tile_state: shown on the waveform, heard
	 * through the deck, and edited on the waveform while the envelope
	 * control (in the controls, sec 3c) is on. */
	void set_envelope(const QList<QPair<qint64, float>> &points);
	/* Its automation's curve `curve` (tile_state.h): points of
	 * (microseconds into the track, value), heard by its deck. */
	void set_automation(int curve, const QList<QPair<qint64, float>> &points);
	QList<QPair<qint64, float>> automation(int curve) const {
		return curve >= 0 && curve < SNURRA_AUTOMATIONS ? m_state.automation[curve] : QList<QPair<qint64, float>>();
	}
	/* What its waveform shows and edits (sec 3b, "Automation"): CURVE_NONE
	 * seeks as ever, CURVE_LEVEL edits the envelope, a curve of
	 * tile_state.h's shows and edits that. The window's, for a lane. */
	static constexpr int CURVE_NONE = -2, CURVE_LEVEL = -1;
	void show_curve(int which);
	int curve_shown() const { return m_curve_shown; }
	/* A curve's name, as a chooser says it: "None", "Level", "Low", ... */
	static QString curve_name(int which);
	/* Where a point of a curve or the envelope is put or moved to, in
	 * microseconds of the track: its window's snap (snurra_node), none
	 * where it is unset. And the pencil, a drag drawing through many
	 * points (sec 3b, "Automation"). */
	void set_point_snap(std::function<qint64(qint64 track_us)> snap) { m_point_snap = std::move(snap); }
	void set_pencil(bool on);
	bool pencil() const;
	/* What the pencil draws: the hand's own way, or a shape from where it
	 * is pressed to where it is let go -- a ramp once; a saw, a sine or a
	 * square a cycle to each step of the snap's grid (set_point_step, in
	 * microseconds of the track; 0, none: one cycle over the whole). */
	enum pencil_shape_t { PENCIL_HAND, PENCIL_RAMP, PENCIL_SAW, PENCIL_SINE, PENCIL_SQUARE, PENCIL_SHAPES };
	void set_pencil_shape(int shape);
	int pencil_shape() const;
	void set_point_step(std::function<qint64()> step) { m_point_step = std::move(step); }
	/* The shapes as a menu in `menu`: `now` says the one that is ticked as
	 * it opens, `chosen` is told of another. */
	static QMenu *add_pencil_shapes(QMenu *menu, std::function<int()> now, std::function<void(int)> chosen);
	/* A curve's value as a height on the waveform, 0 to 1, and back: an
	 * EQ part's -24 to +6 dB over all but its foot, which is a kill; the
	 * filter's -1 to 1 over the whole. */
	static double curve_height(int curve, float value);
	static float curve_value(int curve, double height);
	/* A fade in from silence, or out to it at the end, `length_us` of the
	 * track long (0 none): equal power, as envelope points. */
	void set_fade(bool in, qint64 length_us);
	/* Its fade in's length, 0 for none; and its fade out's. Of what is
	 * shown: from a start trimmed. */
	qint64 fade_in_us() const;
	qint64 fade_out_us() const;
	/* A start trimmed (sec 3b): where in its file it begins, as a part's
	 * (tile_state.h's from_us); the waveform shown from there. */
	void set_from_us(qint64 us);
	qint64 from_us() const { return m_state.from_us; }
	/* Its length from its start shown to its end, in microseconds. */
	qint64 shown_us() const;
	/* Where a press takes its end's trim handle, in the tile's own
	 * coordinates: the handle and its reach; empty where it shows none.
	 * So the window keeps its size grip off it (sec 3b). */
	QRect end_trim_reach() const;
	/* Its lane's look (sec 3b, "Lanes' heights"): the waveform `height`
	 * px high, 0 as usual, or folded to a strip. The window's to set, on
	 * every track of a lane; not the track's state, which plays. */
	void set_lane_look(int height, bool folded);
	int lane_height() const { return m_lane_height; }
	bool lane_folded() const { return m_lane_folded; }
	int wave_height() const;
	int usual_wave_height() const;
	int folded_height() const;
	QList<QPair<qint64, float>> envelope() const { return m_state.envelope; }
	/* A train's crossfade, drawn on the waveform: how much of the track
	 * fades in from its start and out to its end, as fractions of it --
	 * set by the window, which knows the tiles before and after. */
	void set_crossfade(double in, double out);
	/* The other half of a crossfade between lanes: where this track's
	 * fall under another lane's fade in ends, in its own microseconds, a
	 * handle of its own there; -1 none. The window's to set. */
	void set_cross_end(qint64 end_us);
	qint64 cross_end_us() const;
	QPair<double, double> crossfade() const { return m_crossfade; }
	/* Its lane muted, or left out by another's solo: its waveform drawn
	 * dimmed, as an arranger greys a muted track's clips. */
	void set_lane_silenced(bool silenced);
	bool lane_silenced() const { return m_lane_silenced; }
	QString title_tip() const;   /* the title row's tooltip */

	/*
	 * The drawers (project.md sec 3b): upward the video, downward the
	 * controls. A tile alone keeps them in itself, above and below its
	 * waveform; a window takes them out, to lay them in rows of their own,
	 * so the waveforms of a lane stay on one line. Still the tile's: they
	 * show and hide with it, and go when it goes.
	 */
	void take_drawers_out();
	QWidget *drawer_above() const { return m_above; }
	QWidget *drawer_below() const { return m_controls; }

	/* The upward drawer, the video, for a track that has a picture:
	 * opened and closed by its button on the title, or here; and the
	 * picture full screen -- asked for before the picture is found
	 * (mplayer's -fs), shown so once it is. */
	void set_video_open(bool open);
	bool video_open() const;
	/* Whether it has a picture to show at all. */
	bool has_video() const { return m_view != nullptr; }
	/* The picture for what is heard now; null without one. */
	QImage picture_now(int width = 0);   /* `width`: how wide it is shown there, in pixels */
	/* The same as a frame, with its planes, for a screen that draws them
	 * on the graphics card (video_gl.h); `width` as picture_now's. */
	snurra_video_frame frame_now(int width);
	/* Asked at each picture shown: another to mix over it, and how much
	 * of it, 0 to 1 -- a window's one picture through a crossfade (sec
	 * 3b). */
	std::function<double(QImage &other)> mix_in;
	void set_full_screen(bool full);
	void toggle_full_screen() { set_full_screen(!full_screen()); }
	bool full_screen() const { return bool(m_full); }
	/* Asked for, whether or not there is a picture to fill it with. */
	bool full_screen_wanted() const { return m_full_wanted; }

	/* Subtitles over the picture (mplayer's v and j): the files beside the
	 * track, then its own streams. v shows or hides them, j takes the next
	 * track and, after the last, none. The name of the one showing, or an
	 * empty string. */
	void toggle_subtitles();
	/* Subtitle files offered before those beside the source: a host's,
	 * fetched from beside a remote file (embed.h). Set before the picture
	 * opens, or the tracks are found again. */
	void set_subtitle_files(const QStringList &paths);
	void next_subtitles();
	/* mplayer's z and x: the subtitles shown later (positive) or earlier
	 * by `us` more, for a file beside the picture that is out of step. */
	void delay_subtitles(qint64 us);
	/* mplayer's #: the file's next sound track (a film's languages), from
	 * where it is, crossed over as a seek. */
	void next_audio_track();
	/* mplayer's .: paused, the picture's next frame -- the whole group
	 * moved to where it begins. Nothing for a track with no picture. */
	void step_frame();
	qint64 subtitle_delay() const { return m_subtitle_delay; }
	/* mplayer's + and -: the sound shown later (positive) or earlier
	 * than the picture by `us` more -- the picture moved, not the sound. */
	void delay_sound(qint64 us);
	qint64 sound_delay() const { return m_sound_delay; }
	/* mplayer's o: where it is and how long, held over the picture, or
	 * not. */
	void toggle_clock();
	QString subtitles_name() const;

	QSize sizeHint() const override;
	QSize minimumSizeHint() const override;

signals:
	/* A range chosen on this tile's tempo, for every deck (0, the
	 * default); already kept. */
	void tempo_range_chosen(int tenths);
	/* The title was pressed and dragged: where to, in global coordinates. */
	void handle_moved(snurra_tile *tile, const QPoint &global);
	void handle_released(snurra_tile *tile, const QPoint &global);
	void close_requested(snurra_tile *tile);
	/* Pressed anywhere: the tile the keys act on. */
	void touched(snurra_tile *tile);
	/* What it was given could not be played: it holds silence. Once. */
	void failed(snurra_tile *tile);
	/* It played to its end, and stopped there. */
	void ended(snurra_tile *tile);
	/* It began to play or stopped, by whatever asked: its button, a key,
	 * its controls pushed in, its end, a caller. Only on a change. */
	void playing_changed(snurra_tile *tile, bool playing);
	/* Grouped: what was asked of the tile, for the group to do. */
	void play_requested(snurra_tile *tile, bool playing);
	void seek_requested(snurra_tile *tile, qint64 position_us);
	void nudge_requested(snurra_tile *tile, qint64 delta_us);
	/* The waveform dragged with Ctrl: its lane moved along the timeline by
	 * `delta_us` from where the drag began; `done` on the release; `snap`
	 * unless Shift is held. */
	/* Its waveform dragged with Ctrl, by so many pixels: its lane moved. */
	void shift_requested(snurra_tile *tile, double pixels, bool done, bool snap);
	/* A trim's handle pulled (sec 3b): its start, or its end, so many
	 * pixels on the screen from where it was pressed. */
	void trim_requested(snurra_tile *tile, bool start, double pixels, bool done, bool snap);
	/* A time range drawn on its waveform with Shift, between two places
	 * across the screen. */
	void range_requested(snurra_tile *tile, double from_x, double to_x, bool done);
	/* Its lane's lower edge dragged, so many pixels down the screen. */
	void height_requested(snurra_tile *tile, double pixels, bool done);
	/* A fade's handle pulled: the fade set on the tile, for the window to
	 * cross another lane's out with it. */
	void fade_set(snurra_tile *tile, bool in, qint64 length_us, bool done);
	/* The crossfade's other half's handle pulled: its fall to end at
	 * `end_us` of the track. */
	void cross_requested(snurra_tile *tile, qint64 end_us, bool done);
	/* A curve of its automation edited by hand on its waveform. */
	void automation_edited(snurra_tile *tile, int curve);
	void sync_requested(snurra_tile *tile);
	/* Its level's slider taken by the hand, and let go: what takes a deck
	 * out of a player's automation while held (project.md sec 3f). */
	void level_held(snurra_tile *tile, bool held);
	/* Its socket clicked: the plug wanted here, or out. */
	void listen_requested(snurra_tile *tile, bool on);
	void key_sync_requested(snurra_tile *tile);
	/* "Make stems" pressed: its file separated into stems, or the ones
	 * kept opened, by the window or the deck view. */
	void stems_requested(snurra_tile *tile);
	void controls_changed(snurra_tile *tile);
	/* Files, folders or links dropped on the full-screen picture (a window
	 * of its own), for the window to add; nothing takes them embedded. */
	void files_dropped(const QStringList &files);
	/* A drawer opened, closed or changed height: the window re-fits. */
	void drawers_changed(snurra_tile *tile);
	/* Its length on the timeline, its beats or its lane's begin changed:
	 * the window lays its tiles out along the timeline again. */
	void timing_changed(snurra_tile *tile);

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;

private:
	void seek(qint64 position_us);
	void tick();
	void show_envelope();
	void show_automation();
	int m_curve_shown = CURVE_NONE;
	std::function<qint64(qint64)> m_point_snap;
	std::function<qint64()> m_point_step;
	void show_start();
	void show_jumps();
	int m_jump_size = 4;
	float m_knob = 0;
	QPointer<class QDial> m_filter_knob;
	int m_colour = colour_filter;
	void jump_menu(const QPoint &at);
	void read_video(bool open, std::shared_ptr<snurra_bytes> bytes = nullptr);
	void read_beats(std::shared_ptr<snurra_bytes> bytes);
	void corrected(const QString &path, const QString &name);
	void build_video_drawer(bool open);
	void planes_no_more();
	void want_planes();
	void fit_video_drawer();
	void show_video_frame();
	void find_subtitles();
	void say_subtitles();
	void read_peaks(std::shared_ptr<snurra_bytes> bytes);

	snurra_tile_state m_state;
	snurra_deck *m_deck;
	QLabel *m_title;
	snurra_waveform *m_waveform = nullptr;
	QImage m_last_picture;          /* picture_now's last, given while none comes */
	int m_view_width = 0;           /* the tile's own views', as last made */
	int m_asked_width = 0;          /* and the screen's, asked at */
	qint64 m_asked_width_at = 0;
	bool m_planes_wanted = false;   /* full screen on the card: frames carry their planes */
	int m_drawer_width = 0;         /* the drawer's picture, 0 closed, covered or on the card */
	bool m_drawer_planes = false;   /* the drawer shown on the card, from the planes */
	qint64 m_screen_planes_at = INT64_MIN / 2;   /* when the screen last asked for planes */
	snurra_video_frame m_last_frame;   /* frame_now's last, given while none comes */
	QToolButton *m_pull;
	QToolButton *m_bar_play = nullptr;
	bool m_play_in_bar = false;
	QToolButton *m_close = nullptr;
	bool m_bar_shown = true;
	static QString drawer_style(const QString &name);
	QLabel *m_time = nullptr;
	QVBoxLayout *m_column = nullptr;
	QPointer<QWidget> m_above;      /* the upward drawer */
	QPointer<QWidget> m_controls;   /* the downward drawer */
	bool m_drawers_out = false;
	QHBoxLayout *m_top = nullptr;
	QWidget *m_bar = nullptr;   /* the title row, m_top's */
	void fit_bar();
	std::unique_ptr<snurra_video> m_video;
	snurra_video_view *m_view = nullptr;
	QToolButton *m_maximize = nullptr;
	QToolButton *m_video_toggle = nullptr;
	QTimer *m_frames = nullptr;
	QPointer<QWidget> m_full;   /* the picture full screen, while it is */
	bool m_full_wanted = false;   /* asked for before the picture was found */
	std::vector<std::shared_ptr<snurra_subtitles>> m_subtitle_tracks;
	int m_subtitle = -1;            /* the track chosen, or none */
	bool m_subtitles_shown = true;
	qint64 m_subtitle_delay = 0;    /* microseconds the subtitles come later */
	qint64 m_sound_delay = 0;       /* mplayer's -delay: the picture is shown this much ahead */
	bool m_clock = false;           /* mplayer's o: the time over the picture */
	/* The portal's idle inhibit (Wayland): wanted, its handle once
	 * granted, and which asking a late answer belongs to. */
	class qtkit_awake *m_screen_kept = nullptr;   /* while a film plays where it can be seen */
	void hold_screen_awake(bool want);
	QStringList m_subtitle_files;   /* a host's, offered first */
	QPair<double, double> m_crossfade{ 0, 0 };   /* a train's: in and out, of the track */
	void tip_title();
	bool m_lane_silenced = false;                 /* its lane muted, or left out by a solo */
	int m_lane_height = 0;                        /* set_lane_look: 0 as usual */
	bool m_lane_folded = false;
	QToolButton *m_play;
	QToolButton *m_listen = nullptr;
	class QProgressBar *m_heard = nullptr;
	QSlider *m_position;
	QSlider *m_level;
	QSlider *m_tempo = nullptr;
	static constexpr int TEMPO_RANGE = 160;   /* the default, tenths of a per cent: +-16 % */
	int m_tempo_range = TEMPO_RANGE;
	int m_separating = -1;
	int m_sync_seen = 0;   /* ticks, for the choice looked at each half second */
	void tempo_menu(const QPoint &at);
	void keep_beats(snurra_beat_grid grid);
	void beat_menu(const QPoint &at);
	static constexpr int TEMPO_SNAP = 5;      /* +-0.5 %, dragged, is the middle */
	QLabel *m_tempo_label = nullptr;
	QLabel *m_beat_label = nullptr;
	int m_shown_key = -2;   /* the part's key the label says, -2 none said yet */
	snurra_sound_parts m_sound_parts;
	std::pair<double, double> m_shown_sound{ -1, -1 };   /* where the year's and the genre's parts said begin; -1 none said yet */
	class QDial *m_key_shift = nullptr;
	class QToolButton *m_key_sync = nullptr;
	class QToolButton *m_loop = nullptr;
	bool m_looping = false;
	int64_t m_loop_from = 0;
	int64_t m_loop_to = 0;
	qint64 m_loop_switch_us = INT64_MIN;
	int m_loop_size = 4;
	bool m_loop_left = false;   /* sought out of by hand: not pulled back */
	int64_t m_loop_in = -1;
	bool m_slip = false;
	bool m_slipping = false;
	bool m_cue_held = false;
	bool m_cue_pad_slipped = false;   /* this press's click is spent */
	double m_slip_at = 0;             /* the track beneath, a frame */
	qint64 m_slip_us = 0;             /* ... at this moment */
	void slip_begin();
	void slip_advance();
	void slip_end();
	void keep_loop();
	int64_t loop_frames(int size, int64_t from = -1) const;
	int64_t beats_on(int64_t from, double beats) const;
	void learn_beats();
	void into_loop(bool escaped = false);
	/* The deck keeps this loop itself, to the frame (snurra_deck::set_loop):
	 * a DJ deck's, its history long enough to hold it. */
	bool deck_loops() const;
	void arm_loop();
	void show_loop();
	QString loop_seconds(int64_t frames) const;
	void show_beat();
	QToolButton *m_key_lock = nullptr;
	QToolButton *m_sync = nullptr;
	QToolButton *m_cue = nullptr;
	std::vector<snurra_chapter> m_chapters;
	int m_chapter_shown = -1;
	qint64 m_hot_cues[HOT_CUES] = { -1, -1, -1, -1, -1, -1, -1, -1 };
	qint64 m_hot_loops[HOT_CUES] = {};   /* a saved loop's length from its cue, us; 0 none */
	QString m_hot_names[HOT_CUES];
	QRgb m_hot_colours[HOT_CUES] = {};   /* 0: none chosen */
	void keep_hot_cues();
	void hot_cue_menu(int index, const QPoint &at);
	void loop_menu(const QPoint &at);
	/* How long it has been heard -- playing, and some of it reaching the
	 * mix -- toward marking it played (marks.h), and whether it is. */
	qint64 m_heard_ms = 0;
	QElapsedTimer m_heard_since;
	snurra_eq m_mended;           /* as mend_itself set it */
	bool m_mend_looked = false;
	QElapsedTimer m_mend_asked;
	bool m_marked_played = false;
	void notice_played();
	QPointer<QWidget> m_pads;
	QPointer<QWidget> m_stems;   /* the stems' row */
	QToolButton *m_stem[4] = {};
	QToolButton *m_stem_fx[4] = {};   /* beside each: it through the effects */
	QToolButton *m_make_stems = nullptr;   /* where it has none yet */
	int m_stems_known = 0;
	const void *m_stems_deck = nullptr;   /* the deck they were shown for */
	void show_stems();
	/* The rows (lend_row), each with the layout it is at home in and its
	 * stretch there, and the widgets in order, for a row given back. */
	struct row_t {
		QString name;
		QPointer<QWidget> widget;
		QBoxLayout *home = nullptr;
		int stretch = 0;
		bool lent = false;
	};
	std::vector<row_t> m_rows;
	std::vector<QPointer<QWidget>> m_order;
	QBoxLayout *m_strip = nullptr;
	QGridLayout *m_where = nullptr;   /* the position's row (place_position) */
	void place_position(bool apart);
	bool m_position_apart = false;
	QToolButton *m_pad[HOT_CUES] = {};
	void show_hot_cues();
	/* A host's name's chapters, read on a thread of their own
	 * (snurra_chapters_of_name); stopped and joined when the tile goes. */
	std::thread m_chapters_reader;
	std::atomic<bool> m_chapters_stop{ false };
	QString m_title_base;   /* the title before a chapter's is added */
	int chapter_at(qint64 us) const;
	void show_chapters();
	class snurra_eq_line *m_eq = nullptr;
	QWidget *m_spectrum_over = nullptr;   /* what the spectrum is behind: the line or the knobs */
	class snurra_eq_knobs *m_eq_knobs = nullptr;   /* HI, MID, LOW and the filter (eq_knobs.h) */
	QWidget *m_eq_row = nullptr;   /* the EQ's row, which may put its knobs under the line on a touch screen */
	class snurra_spectrum *m_spectrum = nullptr;   /* behind the EQ line, off a mixer */
	QWidget *m_eq_name = nullptr;
	QWidget *m_speaker = nullptr;
	bool m_on_mixer = false;
	bool m_transport_elsewhere = false;
	bool m_quiet = false;
	bool m_eq_open = false;
	void show_eq();
	void show_cue();
	QToolButton *m_back = nullptr;
	QToolButton *m_forward = nullptr;
	std::unique_ptr<snurra_beats> m_beats;
	std::unique_ptr<class snurra_sections> m_sections;   /* finding the cues */
	bool m_cue_pads = false;       /* a deck's, its pads shown */
	bool m_cues_kept = false;      /* set by hand, or cleared so */
	bool m_cues_found = false;
	bool m_cues_asked = false;     /* by a hand, over those set */
	bool m_beats_known = false;    /* looked for, whether found or not */
	bool m_parts_wanted = false;   /* by the decks' lanes (want_parts) */
	std::shared_ptr<const struct snurra_structure> m_structure;   /* its parts, once known */
	bool cues_wanted() const;
	void look_for_cues();
	void took_structure(const struct snurra_structure &found);
	void take_cues(const std::vector<struct snurra_section> &found);
	snurra_beat_grid m_grid;
	std::shared_ptr<const snurra_beat_map> m_map;   /* a deck's, once known */
	int m_map_ticks = 0;
	/* A player in it (project.md sec 3f): its tracks' timeline and their
	 * kept grids, and which track's grid it shows -- the one sounding --
	 * so sync follows whichever track is heard. */
	std::unique_ptr<snurra_timeline> m_player_timeline;
	std::vector<snurra_beat_grid> m_player_grids;
	int m_player_track = -2;
	void follow_player_beat();
	/* Its tracks never analysed, analysed one after another, as a deck
	 * analyses its own: which next, and the one at work. */
	std::vector<snurra_tile_state> m_player_order;
	size_t m_player_next = 0;
	std::unique_ptr<snurra_beats> m_player_beats;
	void analyse_player_track();
	QToolButton *m_shape;   /* the envelope control: the waveform edits it */
	/* Set when the tile owns its deck. Guarded: an engine destroyed first
	 * has deleted its decks already, and is not to be called. */
	QPointer<snurra_engine> m_owner;
	std::shared_ptr<void> m_deck_kept;   /* the deck not deleted under this tile */
	bool m_grouped = false;
	double beat_meant(double seconds, const snurra_beat_grid &mine) const;
	bool m_sync_held = false;
	bool m_sync_available = false;   /* offered outside a group */
	float m_gain_db = 0;
	float m_match_trim = 1;   /* the level match's part of the deck's trim */
	bool m_match_kept = false;   /* another's (keep_match_trim), whatever its own loudness */
	bool m_picture_closed_at_first = false;
	bool m_failed_said = false;
	bool m_settled = false;   /* constructed, readers started: a failure can be judged */
	int m_muted_from = -1;   /* the level before a mute; -1: not muted */
	QPoint m_press;
	bool m_dragging = false;
	/* Last, so it is destroyed first: its thread is joined before the
	 * waveform it hands peaks to goes. */
	std::unique_ptr<snurra_peaks> m_peaks;
};

#endif
