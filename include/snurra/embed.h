#ifndef SNURRA_EMBED_H
#define SNURRA_EMBED_H

/*
 * The whole of snurra a host relies on (project.md sec 4, BeerSSH's
 * proposal): this header and snurra_bytes in snurra/source.h. Everything
 * else in snurra is snurra's to change without notice; this is not.
 *
 * Additive only. A new member, signal or snurra_media field may come at
 * any release, with SNURRA_EMBED_VERSION raised; nothing here is ever
 * removed or renamed, nor given another meaning. A host tests
 * `SNURRA_EMBED_VERSION >= n` for what came at n.
 *
 * What a host may count on beyond the signatures:
 *
 *  - The engine is inside: every player in a process shares the one
 *    engine and output, made on first use. A host never sees it.
 *  - Bytes stall, never fail: open() returns as soon as the tile exists;
 *    where the bytes have nothing yet the tile waits, silent, and goes on
 *    from the next frame when they come (source.h's contract).
 *  - A host's snurra_bytes may be called from more than one snurra thread
 *    at once -- the sound's reader and the waveform's -- so it must allow
 *    that.
 *  - The player may be deleted at any moment, playing or not. Its
 *    destructor stops every reader of the host's bytes and waits for them:
 *    once it returns, nothing in snurra calls them again.
 *  - Placement is the host's: the widget takes the room it is given.
 *    Several open() calls make a row of tiles inside it -- snurra's layout.
 *
 * Main thread only.
 */

#include <QString>
#include <QStringList>
#include <QWidget>

#include <memory>

#include "snurra/fx.h"
#include "snurra/source.h"

/* 1: snurra_media, snurra_player. 2: snurra_media::subtitles. 3: snurra_dj.
 * 4: snurra_player's position_ms, length_ms, state_of and ended().
 * 5: four decks and the wire (the (5) parts of snurra_dj).
 * 6: snurra_dj::plug_track and plugged_track.
 * 7: snurra_dj::set_unfold_on_arrival.
 * 8: snurra_dj::show_player. 9: snurra_dj::import_bindings.
 * 10: snurra_media's from_us, to_us and compact; snurra_player's
 * set_playing, seek_ms and playing_changed(). */
#define SNURRA_EMBED_VERSION 10

/* One thing to play. */
/* A file, or one tune of a mix: from and to in it, `to_us` -1 its end. */
struct snurra_part {
	QString path;
	qint64 from_us = 0;
	qint64 to_us = -1;
};

struct snurra_media {
	QString name;                          /* shown as the title; its extension hints at its kind */
	QString path;                          /* a local file, when there is one */
	std::shared_ptr<snurra_bytes> bytes;   /* the bytes, still arriving or not; used over `path` when set */
	/* (2) Subtitle files the host has fetched -- a .srt beside a remote
	 * file, copied over -- as local paths, offered first; then those
	 * beside `path`, with bytes or without. Empty: those beside `path`
	 * and what the file carries. */
	QStringList subtitles;
	/* (10) A stretch of it alone -- a track of a mix: where it starts, and
	 * where it ends, -1 the file's own end. */
	qint64 from_us = 0;
	qint64 to_us = -1;
	/* (10) snurra_player: the tile opened compact -- its waveform and
	 * title row, a play button in that row, no deck's controls until the
	 * person pulls them out -- and playing (fuzzypickles, inbox
	 * 20261226). Pushing the controls back in does not stop it. */
	bool compact = false;
	/* Later fields are added here, at the end, with defaults that keep today's meaning. */
};

class snurra_player_private;

class snurra_player : public QWidget {
	Q_OBJECT

public:
	explicit snurra_player(QWidget *parent = nullptr);
	/* Stops at once and cleanly, wherever it is: see above. */
	~snurra_player() override;

	/* Whether snurra would try `name`, by its name alone, before any byte. */
	static bool can_play(const QString &name);

	/* A tile for `media`, beside this player's others, playing. False only
	 * when it cannot even begin -- nothing to read; a file that turns out
	 * unplayable says so later, through failed(). */
	bool open(const snurra_media &media);

	/* Tiles open now. */
	int count() const;

	/* Every tile closed; emptied() follows. */
	void close_all();

	/*
	 * (4) A tile, by its place among those open (0 the first opened still
	 * open), for a host's own words beside it (fuzzypickles, inbox
	 * 20261114T1128Z): where it is heard, in ms; its length once known,
	 * -1 until then; and whether it plays, was paused, is waiting -- asked
	 * to play and holding silent where the bytes stop, as a file still
	 * arriving does -- or played to its end. -1, and `none`, for no such
	 * tile.
	 */
	enum class play_state { none, playing, paused, waiting, ended };
	qint64 position_ms(int tile) const;
	qint64 length_ms(int tile) const;
	play_state state_of(int tile) const;

	/*
	 * (10) A tile, by the same index, held or let go, and sent to a place
	 * in ms -- a MediaSession's pause, a headset's button, a call, the
	 * lock screen's bar (fuzzypickles, inbox 20261226). A place past the
	 * end goes to the end; a live stream goes nowhere. At its end a tile
	 * plays again only once sent back. Nothing for no such tile, nor a
	 * place asked before the tile's length is known.
	 */
	void set_playing(int tile, bool playing);
	void seek_ms(int tile, qint64 position_ms);

signals:
	/* The last tile closed, by the person or by close_all(). */
	void emptied();
	/* (4) `name`'s tile played to its end: its bytes may be let go, as a
	 * close would. The tile stays, paused at the end. */
	void ended(const QString &name);
	/* (10) A tile, by its index then, began to play or stopped, by
	 * whatever asked -- its own button, a key, its controls pushed in, its
	 * end (just before ended()), or set_playing() -- so a host need not
	 * poll. Only on a change; none for a tile closing. */
	void playing_changed(int tile, bool playing);
	/* `name` cannot be played, and why, in words for the person. */
	void failed(const QString &name, const QString &why);

private:
	std::unique_ptr<snurra_player_private> d;
};

#ifdef CONFIG_SNURRA_DJ
/*
 * (3) A simple DJ player -- a simplified Traktor (the holder, 2026-11-13):
 * two decks side by side, A and B, each a tile with its controls, its
 * jumps of bars and its sync to the other; an equal-power crossfader
 * between them; and under them a browser of the music in a folder, whose
 * tune double-clicked loads onto the deck not playing, or dragged, onto
 * the deck it is let go on. One layout, decks above and browser below,
 * for a desktop and for a phone's one static screen alike. A host that
 * browses its own (BeerSSH's remote files) hides the browser and loads.
 */
class snurra_dj_private;

class snurra_dj : public QWidget {
	Q_OBJECT

public:
	explicit snurra_dj(QWidget *parent = nullptr);
	/* Stops at once and cleanly, as snurra_player does. */
	~snurra_dj() override;

	/* `media` onto deck 0 (A) or 1 (B) -- or, with four, 2 (C) or 3 (D) --
	 * paused, in place of what it had. False when there is nothing to
	 * read, or no such deck. */
	bool load(int deck, const snurra_media &media);
	/* A file opened from elsewhere, a file manager say, while the decks
	 * may be in a mix: on a deck that does not play, and played where none
	 * does -- beside one that plays it waits, as a second snurra opened on
	 * a desktop. A playlist is the first of its files, and the rest stand
	 * in the browser. Which deck, or -1 with them all playing. */
	int open(const snurra_media &media);
	/* What each deck has, empty where nothing. */
	QString loaded(int deck) const;

	/* (5) Two decks or four (project.md sec 3f), A and B above C and D;
	 * A and C on the crossfader's left, B and D on its right. Two by
	 * default. Taking away C and D unloads them. */
	void set_deck_count(int count);
	int deck_count() const;
	/* (5) The deck every other's sync goes to (Traktor's MASTER): locked
	 * on `deck`, or -1 to follow the deck heard most with a beat, the
	 * default; a click on a head's "LEAD" does the same. Which leads now,
	 * -1 none, and whether that is the lock's. */
	void lock_sync_lead(int deck);
	int sync_lead() const;
	bool sync_lead_locked() const;
	/* (5) Where the decks sit: letters in order, "/" between rows ("C A B D"
	 * in a row, as many four-deck controllers lay them out); empty for the
	 * default, two to a row. Kept as the person's choice; also on a
	 * deck's right-click menu. */
	void arrange(const QString &arrangement);

	/* (5) On the wire as a deck view (project.md sec 3f): snurra's own
	 * windows of tiles hand a tile -- or with Shift a whole player -- onto
	 * the deck it is let go over, gapless, and a deck's title dragged out
	 * of this window opens it in a window of its own. The player's; a
	 * host need not. False where the socket cannot be made. */
	bool listen();
	QString socket_path() const;
	/* (5) Started from a window's "Open in the decks": asks the window at
	 * `from` for its player by `token`, onto deck A, and unfolds it there
	 * once it is heard. */
	void adopt(const QString &from, const QString &token);

	/* (5) The player deck `deck` holds -- a whole player handed onto it --
	 * unfolded across the decks (project.md sec 3f): each of its tracks on
	 * its channel's deck, started at its moment, its crossfades and
	 * envelope moving that deck, the next one cued; the decks' play and
	 * seek are the player's, and a hand on a deck's fader takes that deck
	 * from the automation while held. Two decks become four where it needs
	 * them. False where the deck holds no player, or one needing more than
	 * four decks at once. A tune loaded by hand ends it. */
	bool unfold(int deck);
	/* (5) The curve of the unfolded player's automation each deck's
	 * waveform shows and edits (project.md sec 3b, "Automation"): one of
	 * tile_state.h's, or snurra_tile::CURVE_NONE. An edit there is the
	 * player's, as a window following the decks then shows. A view: the
	 * deck's right-click menu chooses it too. */
	void show_curve(int which);
	int curve_shown() const;
	/* The pencil over those curves and what it draws, as a window's
	 * (snurra_tile::pencil_shape_t). */
	void set_pencil(bool on, int shape = 0);
	/* The last curve drawn on a deck taken back, or with false drawn
	 * again (Ctrl+Z, Ctrl+Shift+Z): false where there is none. */
	bool undo_curve(bool back = true);
	/* Auto DJ: `paths` played one after another and mixed, as a window's
	 * train is -- unfolded over the decks, so a hand can take any of it --
	 * after the tune a deck is playing, where one is. Crossing on the bars
	 * where their beats are known, and in one tempo where the next one's
	 * own is within 6 % of it. What cannot be read is passed over, and no
	 * more than AUTO_MOST taken; begins once their lengths are read. An
	 * empty list ends it, the decks playing on as they are. */
	static constexpr int AUTO_MOST = 200;
	void mix_list(const QStringList &paths);
	void mix_list(const QList<snurra_part> &parts);
	/* `paths` after the last of Auto DJ's list as it plays, crossing on
	 * from it in turn, and in the list it goes round again with; with no
	 * Auto DJ playing, Auto DJ of them. What cannot be read is passed
	 * over. */
	void add_to_mix(const QStringList &paths);
	void add_to_mix(const QList<snurra_part> &parts);
	/* Whether a player is unfolded here, to step along. */
	bool mixing() const;
	/* Something here goes on whether it is seen or not: a tile playing, a
	 * set mixed, an input listened to -- and rated -- or a recording made.
	 * What a program behind stays awake for (app_state.h). */
	bool at_work() const;
	/* Its tracks, in order, by what each plays; none unfolded, none. */
	QStringList mixed() const;
	/* On to the next of its tracks, crossing over from where this one is;
	 * or back, to this one's beginning or, near that, the one before. */
	void step(int direction);
	/* The set these decks play -- the player unfolded on them, with what
	 * a hand has changed on a deck in the track it holds -- rendered to a
	 * FLAC file through their master (render.h): `to`, else asked. False,
	 * with nothing done, where no player is unfolded. The decks' "render". */
	bool render_set(const QString &to = QString());
	/* The set on the decks kept as a file (set_file.h), asked for where
	 * none is given; false with no set here. load() opens one. */
	bool save_set(const QString &to = QString());
	/* (7) Whether a player handed onto a deck unfolds across the decks by
	 * itself once it has faded in -- the default, one player or its decks
	 * with no nesting on screen (sec 3f, 2026-11-24). Off, it stays on its
	 * deck until unfold() is called: a host driving the decks itself. */
	void set_unfold_on_arrival(bool on);

	/* (6) Where the view's parts sit (layout.h; sec 3f step 6): a
	 * built-in -- "snurra", "traktor", "serato", "compact", "side",
	 * "phone" and "phone-wide" -- or the path of a .ui file made in Qt Designer, its slots named set,
	 * waves, decks, buttons, crossfader and browser, and mixer where it
	 * is to stand apart from the decks (not placed, it is between them). False, the view as it was,
	 * where the file is no layout. choose_layout() is the person's choice
	 * from the "layout" menu, kept (decks/layout; empty for the default,
	 * which writes nothing), with a failure said. */
	bool set_layout(const QString &which, QString *error = nullptr);
	void choose_layout(const QString &which);
	QString layout_name() const;
	static QStringList builtin_layouts();
	/* (9) Whether the default layout is by the view's own size: the
	 * phone's, upright or on its side, where either side of it is under
	 * 600, and snurra's otherwise, as it changes. Off; the phone's app
	 * turns it on. */
	void set_layout_by_screen(bool on);
	/* A layout's file: a built-in's from the program, else the file. */
	static QByteArray layout_file(const QString &which);
	/* (8) The player view: the window following these decks brought
	 * forward, or one started where none follows (sec 3f, 2026-11-25). */
	void show_player();
	/* (5) And back: the decks of an unfolded player gathered onto deck A
	 * as one player again, as edited, where it stands. False where no
	 * player is unfolded. */
	bool fold();
	/* (5) The track cued on `deck` of an unfolded player in now, by hand
	 * -- Shift with the deck's play -- and where the train can say it,
	 * where it comes in is written into the player. False where nothing
	 * is cued there. */
	bool start_now(int deck);

	/* (5) Controllers (project.md sec 3f): MIDI in, the decks' controls
	 * named ch_1_play ... ch_4_eq_high and crossfader, bound as the
	 * person chose (the settings' `controllers/`), and a binding learned
	 * by holding Alt and the pointer on a control and moving the hardware
	 * control meant. False where there is no MIDI (not Linux, no
	 * sequencer). */
	bool take_controllers();
	/* A Traktor Kontrol S4 among them (traktor_s4.h), where one is plugged
	 * in and may be read; `fd`, a test's input events in its place. */
	bool take_traktor_s4(int fd = -1);
	/* A Mixxx mapping's file (midi.h, import_mixxx) for them, and what came
	 * of it said over the decks: how many controls it bound, -1 for none. */
	int import_mapping(const QString &path);
	/* A file of snurra's own binding lines (midi.h, import_lines), the
	 * same way: how many bindings and lights it took, -1 for none. */
	int import_bindings(const QString &path);

	/* (5) Pre-listen as a plug (project.md sec 3f): a listener is headphones
	 * on an output of their own (as --output names one), plugged into one
	 * deck at a time and hearing it before its fader and the crossfader.
	 * Its number back; each deck shows "listen", which moves the first
	 * listener's plug there. plug(listener, -1) unplugs. */
	int add_listener(const QString &output);
	void plug(int listener, int deck);
	int plugged(int listener) const;
	/* (6) Into one track of the player deck `deck` plays (sec 3f, "a
	 * nested player inside a deck"): that track as the player sounds it --
	 * silent before it comes in and after it ends, at its tempo there
	 * times the deck's, with its own EQ and level match -- before the
	 * player's envelope and the deck's fader. The deck's "listen" offers
	 * the tracks on its menu. plugged_track says which, -1 the deck. */
	void plug_track(int listener, int deck, int track);
	int plugged_track(int listener) const;
	/* Which listener a deck's "listen" moves -- chosen on screen by the
	 * crossfader where there are two or more. */
	void choose_listener(int listener);
	/* The headphones chosen on screen (headphones_dialog.h, PHONES among
	 * the buttons), a listener like any: none (empty), "split:right" or
	 * "split:left" -- that side of this output, the mix in mono on the
	 * other -- or another output's spec, which is kept for
	 * take_headphones() at the next start; a split is not, as its cable is
	 * not always there. False where the output will not open, `why` said. */
	bool set_headphones(const QString &spec, QString *why = nullptr);
	QString headphones() const;
	void take_headphones();
	/* The chosen listener's level, and how much of the room's mix it hears
	 * beside its deck, each 0 to 1; -1 with no listener. */
	float headphones_level() const;
	void set_headphones_level(float level);
	float headphones_mix() const;
	void set_headphones_mix(float mix);
	/* The browser's preview (rekordbox's, Serato's): a tune heard in the
	 * chosen listener's headphones, from a third of the way in -- past an
	 * intro -- without a deck; the same tune again stops it, as loading
	 * it on a deck does. False with no listener: it is never heard by the
	 * room. previewing() is the tune, or empty. */
	bool preview(const QString &path);
	QString previewing() const;
#ifdef CONFIG_SNURRA_FOLLOWERS
	/* The followers (follower_rack.h, project.md sec 3g): basses, drums,
	 * chords, guitars and organs playing along with the deck heard most,
	 * on the shared engine, as many as are added; each off until turned
	 * on. */
	class snurra_follower_rack *followers() const;
#endif
#ifdef CONFIG_SNURRA_LYRICS
	/* The screen for the dancefloor (screen.h, project.md sec 3h): the
	 * deck heard most's video or a picture moving with it, its lyrics
	 * over; shown by SCREEN on the decks' row. It makes lyrics too. */
	class snurra_screen *dance_screen() const;
#endif
#ifdef CONFIG_SNURRA_STEMS
	/* The library's "Separate into stems" (sec 3e): each through Demucs
	 * in turn, kept, and a deck playing one given its stems when it is
	 * done. */
	void separate(const QStringList &paths);
	/* Each track loaded on a deck separated as it loads, in the
	 * background -- no window, a failure only in the log -- where it is a
	 * file of this computer with no stems yet and Demucs is here; the
	 * deck has its stems when done. Off unless chosen, kept. */
	bool separate_on_load() const;
	void set_separate_on_load(bool on);
#endif

	/* -1, A alone; 1, B alone; 0, both at equal power (-3 dB each). */
	void set_crossfader(double position);
	double crossfader() const;
	/* Its curve, as chosen: "smooth", "constant", "sharp", or empty to
	 * follow the default (smooth); kept in the settings. */
	void set_crossfader_curve(const QString &curve);
	QString crossfader_curve() const;

	/* The browser under the decks: shown by default, on the desktop's
	 * music folder or one chosen in it. */
	void set_browser_visible(bool visible);
	void set_browser_folder(const QString &folder);
	QString browser_folder() const;

signals:
	/* `name` cannot be played, and why, in words for the person. */
	void failed(const QString &name, const QString &why);

protected:
	void resizeEvent(QResizeEvent *event) override;

private:
	void follow_screen();
	std::unique_ptr<snurra_dj_private> d;
};

/* A drum pad's sound sampled from the deck under `tile`: its last `beats`
 * beats up to the last beat gone by (dj.cpp). Asked now, kept a
 * moment later, when the deck's callback has copied it. */
class snurra_tile;
void snurra_sample_deck(snurra_tile *tile, snurra_fx::hit_t hit, int beats);

#endif

#endif
