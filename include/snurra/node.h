#ifndef SNURRA_NODE_H
#define SNURRA_NODE_H

#include <memory>
#include <atomic>
#include <QHash>
#include <QList>
#include <QPointer>
#include <QSet>
#include <QWidget>

#include "snurra/mixer.h"
#include "snurra/tile_state.h"
#include "snurra/timeline.h"
#include "snurra/wire.h"

#include <QPixmap>

class QGridLayout;
class QScrollBar;
class QVBoxLayout;
class QImage;
class QLabel;
class QToolButton;
class snurra_ruler;
class snurra_lane_strip;
class snurra_overview;
class snurra_lanes_layout;
class QLocalServer;
class QLocalSocket;
class QMimeData;
class QTimer;
class snurra_engine;
class snurra_tile;
class snurra_marker;
class snurra_separation;
class QProgressDialog;
struct snurra_beat_grid;

/*
 * One snurra process: its window, the tiles in it, and its side of every
 * handover (project.md sec 3b). Tiles sit in a grid -- a row is a lane of
 * a stack, a column a place in a train.
 *
 * Giving: OFFER the tiles' states, keep playing; on READY choose when to
 * cross over, fade out from then, send COMMIT with the moment, and go once
 * the fade has been heard. Taking: on OFFER build the tiles with their
 * decks silent and in step with the giver's position, and once they are
 * in step send READY; on COMMIT fade in over the same moment. So the two
 * sum to one stream throughout. A giver that hears no READY in time sends
 * ABORT and keeps its tiles: a failed handover costs nothing; a taker
 * whose giver goes without a COMMIT fades in on its own.
 */
/* What the window's right-click menu says under "About snurra" (rich
 * text): the player sets it, with its version and copyright; a host
 * embedding the library sets none and has no such entry -- its own About
 * is its own. */
void snurra_set_about(const QString &rich_text);

class snurra_node : public QWidget {
	Q_OBJECT

public:
	explicit snurra_node(QWidget *parent = nullptr);
	~snurra_node() override;

	/* Listens on this process's socket; false when it cannot, and
	 * listen_error() says why -- the socket's path and the system's word,
	 * since a path past the 107 bytes a socket's name may take fails
	 * with nothing else to show for it. */
	bool listen();
	QString listen_error() const { return m_listen_error; }
	/* Controllers for this window as the player `player` (project.md sec
	 * 3f): an emergency mix, say, its own process, its play on a button
	 * of its own. Its controls are `play` (the group's, both ways) and
	 * `stop`, bound as `<player>:play`; Alt held on a tile's play button
	 * learns one. False without MIDI. */
	bool take_controllers(const QString &player);
	QString socket_path() const { return m_path; }

	/* `held`: its deck silent until a crossfade brings it in. */
	snurra_tile *add_tile(const snurra_tile_state &state, bool held = false);

	/* Hands every tile -- or the one at `index` -- to the process at
	 * `peer`, to its right or below; or, where `peer` is a deck view
	 * (project.md sec 3f), onto its deck `deck`, or the deck under `at`. */
	void merge_into(const QString &peer, int index = -1, int deck = -1,
	                const QPoint &at = QPoint());

	/* The train's next track, or the one before: < and >, and a media
	 * key's or a desktop's next and previous (app/now_playing.h). */
	void step(int direction);

	/* Pulls one tile out into a new process, placed at `at`. */
	void release(int index, const QPoint &at);

	/* Started as the taker of a tile another process releases. */
	void adopt(const QString &from, const QString &token, int index, const QPoint &at);

	/* This player into the deck view (project.md sec 3f): a new process
	 * opens the decks and takes it whole onto deck A, unfolded across
	 * them, gapless; this window then goes. Empty, the decks just open. */
	void open_decks();
	/* The set this window plays, as its tiles' states: what a render of
	 * it reads (render.h). */
	std::vector<snurra_tile_state> set_states() const;
	/* "Render the set to FLAC...": a file chosen, the set rendered on a
	 * thread of its own through this window's master, a progress that
	 * can stop it (project.md sec 3, the holder, 2026-12-07). Given a
	 * path, that file, without asking. */
	void render_set(const QString &to = QString());
	/* The set kept as a file, and opened again (set_file.h): into an empty
	 * window as it was, playing from its beginning or standing there; into
	 * one with tiles as lanes below them, coming in at timeline frame
	 * `begin`. What could not be is said, in the window. */
	bool save_set(const QString &to = QString());
	bool open_set(const QString &path, bool play, int64_t begin = 0);
	void own_end(snurra_tile *tile);
#ifdef CONFIG_SNURRA_STEMS
	/* "Separate into stems" (project.md sec 3e, step 2): Demucs run on
	 * the tile's file, or the stems kept from before, and the tile
	 * replaced by them, a lane each, where it was in its track and
	 * playing if it was. A progress that can stop it meanwhile. */
	void separate(snurra_tile *tile);
#endif

	/* A view of the player the deck view at `decks` plays (project.md sec
	 * 3f: both views open at once): its tracks as this window's tiles,
	 * silent -- the decks sound it -- and standing where the decks are,
	 * following what changes there. When the decks hold it no longer,
	 * the window goes. */
	void follow(const QString &decks);
	bool follows_decks() const { return !m_follow.isEmpty(); }
	/* The decks' player no longer followed, its tracks kept here. */
	void stop_following();

	int tile_count() const { return int(m_tiles.size()); }
	/* Whether a tile's drag that nothing took, let go at `global`, pulls
	 * the tile out into a window of its own: over nothing it does; over a
	 * window of snurra's that refused it -- `target`, this process's, or a
	 * peer's it knows -- it stays where it was (drag_out). */
	bool drag_tears_out(const QObject *target, const QPoint &global) const;
	/* At least its least width, a window's (least_width): so adjustSize,
	 * as a launch's, fits it no narrower. */
	QSize sizeHint() const override;
#ifdef CONFIG_SNURRA_FOLLOWERS
	/* The followers (follower_rack.h, project.md sec 3g) on this player's
	 * lanes, as on the decks: the right-click's "Followers...". Made at
	 * the first asking, in a window not yet shown. */
	class snurra_follower_rack *followers();
#endif

	/* Files as lanes of their own, coming in at timeline frame `begin`,
	 * snapped to the beats once known. */
	void add_lanes(const QStringList &files, int64_t begin);
	/* The timeline frame at `x` across the window. */
	int64_t time_at_x(int x) const;
	/* Where a drop or handover let go at `local` comes in (node.cpp). */
	int64_t time_at_pointer(const QPoint &local) const;
	/* A lane's first tile moved onto a beat once its beats are known. */
	void snap_when_beats_known(snurra_tile *tile);

	/* A tune double-clicked in the library: a window of one tile or none
	 * plays it in its place at once, a player's way; a window of several
	 * -- a mix -- keeps them and takes it at the end of its first lane's
	 * train, paused, as a drop at its right edge. */
	void play_file(const QString &path);
	/* A stretch of a file alone, a mix's track: `to_us` -1 its end. */
	void play_part(const QString &path, qint64 from_us, qint64 to_us);

	/* Open while the library is (library.h): emptied, the window hides
	 * rather than ending the process. Cleared, an empty one ends it. */
	void set_stays_open(bool stays);

	/* The normal look, drawers out of a window not a rectangle; or the
	 * square one (project.md sec 3b). */
	bool drawers_look() const { return m_drawers_look; }

	/* mplayer's -loop: the group played `times` times in all, from the
	 * timeline's start each time it ends of itself; 0 for ever. 1, once,
	 * is the default. */
	/*
	 * On from the last file to the one after it in its folder, and from a
	 * folder's last to the next folder's first, no further than `root`
	 * (sound_ends.h; empty: root_for's), with nothing between; what has been
	 * played goes from the window as it ends. Kept for the next start where
	 * `keep`. A window of several lanes is a mix, and ends where it ends.
	 */
	void set_play_on(bool on, const QString &root = QString(), bool keep = false);
	bool plays_on() const { return m_play_on; }
	static bool play_on_kept();
	void set_loop(int times) { m_loops_left = times <= 0 ? -1 : times - 1; }
	/* Snapping to beats (sec 3b): a lane moved, a train's crossing and a
	 * track dropped come in on a beat of the lanes under them; Shift held
	 * through a drag does the other. On by default; `keep` stores the
	 * person's choice -- off, the key; on, none, following the default. */
	void set_snap(bool on, bool keep = false);
	bool snaps() const { return m_snap; }
	static bool snap_kept();
	/* The snap as kept, in beats of its step; 0 where it is off. For the
	 * deck view, which has no ruler of its own. */
	static double kept_snap_beats();
	/* The snap's grid (sec 3b): a bar, a beat, half a beat or a sixteenth
	 * of the lanes under what is moved; `follow`, the default -- a beat
	 * today. Kept as chosen: following, no key; pinned, `player/snap_grid`
	 * holds its word, a pinned beat as well, so a default changed later
	 * reaches only those who never chose. */
	enum class snap_grid { follow, bar, beat, half, sixteenth };
	/*
	 * A time range of the set (sec 3b, "A range, a loop, a split, a
	 * trim"): drawn on the ruler, or with Shift on the lanes, in timeline
	 * frames; none where `to` is not past `from`. Looped by the group while
	 * looping is on and the playhead is in it.
	 */
	void set_range(int64_t from, int64_t to);
	int64_t range_from() const { return m_range_from; }
	int64_t range_to() const { return m_range_to; }
	bool has_range() const { return m_range_to > m_range_from && m_range_from >= 0; }
	void set_looping(bool on);
	bool looping() const { return m_loop; }
	/* The tracks the playhead stands in split there, two tiles each with
	 * its part of the envelope and fades: `only` that one, else the one the
	 * keys are on where the playhead is in it, else every lane's. As one
	 * step to undo. How many were split. */
	int split_at_playhead(snurra_tile *only = nullptr);
	/* The group's time, where the ruler's marker stands; -1 none. */
	int64_t playhead() const { return ruler_now(); }
	/*
	 * Named markers across the set (sec 3b, "Markers"), Ableton's locators:
	 * on the ruler, kept with the set and in undo. In microseconds from the
	 * set's start, in order. Each change by the hand is a step to undo.
	 */
	struct marker_t {
		qint64 at_us = 0;
		QString name;
		bool operator==(const marker_t &other) const { return at_us == other.at_us && name == other.name; }
	};
	QList<marker_t> markers() const { return m_markers; }
	/* Added at `at_us`, named `name` or "Marker n": its place in order. */
	int add_marker(qint64 at_us, const QString &name = QString());
	void rename_marker(int index, const QString &name);
	void remove_marker(int index);
	/* The group to it, playing or not. */
	void go_to_marker(int index);
	void set_snap_grid(snap_grid grid, bool keep = false);
	/* `time` moved onto the snap's grid of the ruler's bars, where
	 * snapping is on and the set has beats. */
	int64_t snapped_time(int64_t time) const;
	snap_grid snap_grid_chosen() const { return m_snap_grid; }
	/* The grid in beats: 4 a bar, 0.25 a sixteenth. */
	double snap_beats() const;
	static double beats_of(snap_grid grid);
	static snap_grid snap_grid_kept();

protected:
	void changeEvent(QEvent *event) override;
	/* A tile dragged here from another snurra joins this one (Wayland's
	 * gesture, sec 3b), and the bare frame moves the window. */
	void dragEnterEvent(QDragEnterEvent *event) override;
	void dragMoveEvent(QDragMoveEvent *event) override;
	void dragLeaveEvent(QDragLeaveEvent *event) override;
	void dropEvent(QDropEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;
	/* Ctrl and the wheel zoom the timeline, the wheel scrolls it zoomed. */
	void wheelEvent(QWheelEvent *event) override;
	bool event(QEvent *event) override;
	/* mplayer's keys, on the tile last touched (src/node.cpp). */
	void keyPressEvent(QKeyEvent *event) override;
	void closeEvent(QCloseEvent *event) override;
	void refuse_focus(QWidget *drawer);
	bool eventFilter(QObject *watched, QEvent *event) override;
	void contextMenuEvent(QContextMenuEvent *event) override;

private:
	struct pending_give {
		QList<QPointer<snurra_tile>> tiles;
		QPointer<QLocalSocket> socket;
		QTimer *expiry = nullptr;
	};
	struct pending_take {
		QList<QPointer<snurra_tile>> tiles;
		QPointer<QLocalSocket> socket;
		QTimer *timer = nullptr;   /* until in step, then until COMMIT */
		qint64 since = 0;
		bool ready = false;
		QList<marker_t> markers;   /* those it brought: gone again with an ABORT */
	};

	void accept();
	void watch(QLocalSocket *socket);
	void handle(QLocalSocket *socket, const snurra_wire::message &m);
	void send(QLocalSocket *socket, const snurra_wire::message &m);
	void offer(QLocalSocket *socket, const QString &token,
	           const QList<snurra_tile *> &tiles, int deck = -1, const QPoint &at = QPoint());
	void take(QLocalSocket *socket, const snurra_wire::message &m);
	void complete_give(QLocalSocket *socket, const snurra_wire::message &ready);
	void check_ready(const QString &token);
	void fade_in(const QString &token, qint64 start_us, qint64 length_us);
	void end_take(const QString &token);
	void abort_give(const QString &token);
	void remove_tile(snurra_tile *tile);
	void drop_tile(snurra_tile *tile);
	void place_tiles();
	/* The grid's columns as spans of the timeline (place_tiles): every
	 * tile as wide as its time, the lanes on one scale. */
	void lay_out_timeline();
	/* The width at which every tile has room at the timeline's one scale,
	 * no wider than the screen; the window grows to it, never shrinks. */
	void widen_for_timeline(bool may_narrow = false);
	/* A width the person set -- with the grip, or the window manager --
	 * is theirs: no layout changes it after (the holder, 2026-11-18: "keep
	 * my width if I set it"). Told from the window's own resizes, which
	 * are made with m_resizing_self set. */
	bool m_width_chosen = false;
	bool m_resizing_self = false;
	int m_timeline_wanted = 0;   /* lay_out_timeline's: that width, for the tiles */
	int m_panel_wanted = 0;      /* and the widest panel's, under the lanes and their strips */
	bool m_may_narrow = false;   /* something went: the next fit may narrow it */
	int64_t m_held_time = -1;    /* paused or sought paused: where the group stands, -1 by its tracks */
	void keep_on_screen();
	void timing_changed();
	void fit_to_drawers();
	void reshape();
	void ask_where();
	void handle_moved(snurra_tile *tile, const QPoint &global);
	void handle_released(snurra_tile *tile, const QPoint &global);
	void drag_out(snurra_tile *tile);
	void hint_drop(bool show, snurra_tile *over = nullptr);
	/* The tile a drop at `local` lands on, to replace or swap with; none
	 * in the strip along the right and bottom edges, which add. */
	snurra_tile *tile_at(const QPoint &local, bool strips = true) const;
	/* Two tiles of this window trade places (and their lanes' begins). */
	void replace_tile(snurra_tile *tile, const QString &file);
	void leave_if_empty();
	/* The window's one bar (sec 3b). */
	QWidget *m_bar = nullptr;
	QLabel *m_bar_title = nullptr;
	QToolButton *m_bar_controls = nullptr;
	/* What the bar offers beyond the title, folded into a menu ("more")
	 * where the title would be left too short to read and to hold: the
	 * window is moved by it (fit_bar). */
	QToolButton *m_bar_decks = nullptr;
	QToolButton *m_bar_master = nullptr;
	QToolButton *m_bar_more = nullptr;
	QList<QToolButton *> m_bar_fixed;   /* never folded: controls, minimise, close */
	bool m_offer_decks = true;    /* not while following the decks */
	bool m_offer_record = true;
	bool m_offer_stems = false;   /* the tile shown has a file with none yet */
	bool m_offer_picture = false; /* once a tile has a picture */
	void fit_bar();
	void bar_more_menu();
	bool m_bar_held = false;
	bool m_moving_panel = false;   /* the panel being moved between tiles */
	/* Following a deck view's player (follow). */
	QString m_follow;
	QPointer<QLocalSocket> m_follow_socket;
	QTimer *m_follow_timer = nullptr;
	QList<snurra_tile_state> m_followed;   /* as last told, to see what changed */
	QList<snurra_tile_state> m_follow_base;   /* each tile as it stood after that, to see what the hand changed here */
	int64_t m_follow_held = -1;            /* paused, the time the lanes were held at */
	int m_follow_misses = 0;               /* asks gone unanswered in a row */
	int m_follow_empty = 0;
	int m_raise_seen = 0;                  /* the decks' "player" presses seen */                /* answers with no tracks before any had any */
	QString m_decks_token;                 /* the player given by open_decks(), followed once given */
	void followed(const snurra_wire::message &m);
	/* One picture to a window (sec 3b). */
	QPointer<snurra_tile> m_picture;
	bool m_picture_open = true;
	bool m_picture_heard = false;   /* m_picture shown because it played */
	QToolButton *m_bar_picture = nullptr;
	QToolButton *m_bar_record = nullptr;
	QToolButton *m_bar_stems = nullptr;
	snurra_tile *picture_tile() const;
	void show_picture();
	double mix_for(snurra_tile *lead, QImage &other);
	/* The lanes' strips at their left (sec 3b): name, mute, solo, level;
	 * the room kept for them beside the lanes and the ruler. */
	snurra_lanes_layout *m_lanes = nullptr;
	QWidget *m_strip_room = nullptr;
	QWidget *m_strip_room_ruler = nullptr;
	QList<snurra_lane_strip *> m_strips;   /* one a lane, in row order */
	QRect m_before_strips;   /* the window as it stood before the strips' column came */
	bool m_preview_by_drag = false;   /* the preview is a drag and drop's, not a window's over this one */
	bool strips_wanted() const;
	void update_strips();
	void place_strips();
	void strip_changed(int index);
	/* Each deck's mix as its lane's strip lets it through. */
	void apply_lanes();
	/* The timeline zoomed and scrolled inside the window (sec 3b). */
	QScrollBar *m_scroll_bar = nullptr;
	QVBoxLayout *m_under = nullptr;   /* under the lanes: the panel, the master */
	int64_t m_timeline_frames = 0;    /* the timeline's length, as last laid out */
	void zoom_at(double factor, int x);
	void fit_timeline();
	void follow_playhead();
	bool m_playhead_in_sight = false;   /* zoomed, at the last tick: followed while it was */
	int m_followed_scroll = 0;          /* the scroll as the last tick left it */
	void relay_timeline();
	int x_at_time(int64_t at) const;
	double zoom_most() const;
	/* Where the timeline ends, from the tracks, not a pixel. */
	int64_t timeline_end() const;
	/*
	 * Undo and redo of the arrangement (sec 3b): a lane moved along the
	 * timeline, a fade, a track into a lane of its own. Each step the
	 * whole arrangement as it stood -- every track's place, begin,
	 * crossing, envelope and strip, and the crossfades between lanes --
	 * taken as the hand pressed, before anything moved.
	 */
	/* A track faded in over another lane (cross_fade): that lane's track,
	 * where in it the crossfade begins, and how long its own fall is, in
	 * its microseconds -- -1 as long as the fade in, its handle never
	 * pulled. */
	struct crossing_t {
		QPointer<snurra_tile> theirs;
		qint64 from_us = 0;
		qint64 out_us = -1;
	};
	struct arrangement_t {
		struct track_t {
			QPointer<snurra_tile> tile;
			int id = 0;   /* track_id */
			snurra_tile_state state;   /* as it was, to make it again */
			qint64 from_us = 0, end_us = -1;
			int row = 0, column = 0;
			qint64 lane_start_us = 0, overlap_us = -1;
			QList<QPair<qint64, float>> envelope;
			int lane_level = 100;
			bool lane_muted = false, lane_solo = false;
			int lane_pan = 0;
			int lane_height = 0;
			bool lane_folded = false;
			QList<QPair<qint64, float>> automation[SNURRA_AUTOMATIONS];
		};
		QList<track_t> tracks;
		QList<QPair<QPointer<snurra_tile>, crossing_t>> crossed;
		QList<marker_t> markers;
	};
	arrangement_t arrangement() const;
	bool restore(const arrangement_t &to);
	void forget_edits(const char *why);
	void edited(const char *what);
	void undo_step(bool back);
	arrangement_t m_pressed;           /* as the hand last pressed */
	QList<arrangement_t> m_undo, m_redo;
	QWidget *m_margin_cover[2] = { nullptr, nullptr };   /* left and right of the lanes, zoomed */
	/* The beats and bars along the top (sec 3b). */
	QWidget *m_ruler = nullptr;
	snurra_overview *m_overview = nullptr;   /* the whole set, while zoomed */
	void fill_overview(snurra_overview &made) const;
	void look_at(int64_t time);
	void fill_ruler(snurra_ruler &made) const;
	int64_t ruler_now() const;
	/* Where the set ends on its timeline: the last of its lanes' ends. */
	int64_t set_end() const;
	int64_t m_ruler_now = -2;   /* where it was last painted */
	/* A tile dragged into a lane of its own (sec 3b): where, and its
	 * preview. */
	int new_lane_at(const QPoint &local, snurra_tile *moving, snurra_tile **over) const;
	void show_ghost(snurra_tile *moving, int row);
	void move_to_new_lane(snurra_tile *tile, int row);
	QLabel *m_ghost = nullptr;
	/* A window dragged over this one: where its lane would land (preview_join). */
	QLabel *m_preview = nullptr;
	QTimer *m_preview_ends = nullptr;
	QPixmap m_preview_picture;
	QString m_preview_from;   /* whose picture it is */
	int64_t m_phantom_from = 0, m_phantom_to = 0;   /* its span of the timeline, none when equal */
	int64_t m_taking_shown = -1;   /* an offer's: where its preview stood as it came */
	QString m_shown_from;          /* whose preview stood last, and where */
	int64_t m_shown_at = -1;
	/* This one dragged over another: the one told, and how (send_preview). */
	QPointer<QLocalSocket> m_preview_socket;
	QString m_preview_peer;
	qint64 m_preview_sent_us = 0;
	snurra_wire::message m_preview_last;   /* said again while the hand holds still */
	QTimer *m_preview_again = nullptr;
	bool m_standing_aside = false;   /* its outline alone, over a player (stand_aside) */
	QWidget *m_ghost_line = nullptr;
	int m_ghost_row = -1;
	snurra_tile *m_ghost_tile = nullptr;
	QPoint m_bar_press;
	QPoint m_bar_window_from;
	void show_bar();
	void retitle();
	void close_all();
	snurra_tile *panel_tile() const;
	void run_trains();
	void show_crossfades();
	/* The group's transport (project.md sec 3b, step 4): every lane at
	 * once, at a time on the group's timeline, in frames. */
	void play_group(snurra_tile *from, bool playing);
	void seek_group(snurra_tile *from, qint64 position_us);
	void seek_timeline(int64_t time);
	/* The keys' winding: the whole set, whatever track is under the
	 * playhead and across from one into the next. `step` -1 or 1, by the
	 * step of the track heard now, `large` its large one; or by `far_us`. */
	void wind(int step, bool large, qint64 far_us = 0);
	int64_t m_wound_to = -1;   /* where the last winding went, and when: */
	qint64 m_wound_us = 0;     /* pressed again before it is heard, on from there */
	/* `moving`: the group is playing, and `time` is its time now. */
	void start_group_at(int64_t time, bool moving = false);
	QList<snurra_tile *> lane(int row) const;
	int64_t lane_start(snurra_tile *tile) const;
	/* The tile of lane `row` that plays at `time`, and its frame then;
	 * none past the lane's end. */
	snurra_tile *lane_at(int row, int64_t time, int64_t &frame, int64_t *wait = nullptr) const;
	/* Where lane `row` begins on the timeline, in frames: its first
	 * tile's lane start (tile_state.h). */
	int64_t lane_begin(int row) const;
	void shift_lane(snurra_tile *tile, double pixels, bool done, bool snap);
	void hold_scale();
	int least_width(int screen_width) const;
	void release_scale();
	void cross_fade(snurra_tile *tile, bool in, qint64 length_us, bool done);
	void cross_again(int row);
	snurra_tile *beat_under(int row, int64_t at) const;
	static double tempo_matching(const snurra_beat_grid &grid, const snurra_tile *leader);
	int64_t snapped_to_beats(const snurra_beat_grid &grid, double tempo, double offset, int row, int64_t begin) const;
	void preview_join(const snurra_wire::message &m);
	void hide_preview(bool lay_out);
	void send_preview(const QString &peer, const QPoint &global, int index = -1);
	void end_preview(bool tell = true);
	void stand_aside(bool aside);
	QString player_under(const QPoint &global) const;
	static qint64 length_of(const QString &path);
	void preview_drop(const QMimeData *mime, const QPoint &local);
	int64_t snapped_begin(int row, int64_t begin) const;
	int64_t overlap(snurra_tile *tile, snurra_tile *next) const;
	void step_train(snurra_tile *tile, int direction);
	QList<int> rows() const;
	int64_t time_of(snurra_tile *tile) const;
	int64_t group_time(snurra_tile *from) const;
	int64_t timeline_length(snurra_tile *tile) const;
	/* The group's timeline as data (project.md sec 3f), from the tiles as
	 * they are now -- what every place on it is counted from. */
	snurra_timeline timeline() const;
	/* The tiles in the timeline's order -- row by row, each lane in order
	 * -- so a tile's index there is its track's. */
	QList<snurra_tile *> ordered() const;
	void nudge_lane(snurra_tile *tile, qint64 delta_us);
public:
	/* Sync (project.md sec 4): `tile`'s tempo set so its beat runs at the
	 * leader's -- the first other tile playing with a grid -- and its
	 * phase bent onto the leader's, as a nudge. False with no leader. */
	bool sync(snurra_tile *tile);
	/* Key sync: `tile`'s key moved to the leader's -- the first other tile
	 * playing with a key. False with no leader. */
	bool sync_key(snurra_tile *tile);
private:

	bool m_drawers_look = false;
	bool m_fitting = false;   /* a re-fit is queued */
	bool m_timing_queued = false;   /* a lay_out_timeline is */
	bool m_shape_queued = false;
	QString m_path;
	QString m_listen_error;
	QLocalServer *m_server = nullptr;
	QGridLayout *m_grid = nullptr;
	QList<snurra_tile *> m_tiles;
	QHash<QString, pending_give> m_giving;
	QHash<QString, pending_take> m_taking;
	QHash<QString, QRect> m_peer_frames;
	QHash<QString, int> m_peer_decks;   /* a deck view's decks, by its socket */
	QHash<QString, int> m_peer_listeners;   /* and its listeners */
	QTimer *m_listener_poll = nullptr;
	void show_sockets();
	void listen_at(snurra_tile *tile, bool on);
	class snurra_controller *m_controller = nullptr;
	void name_controls(snurra_tile *tile);
	QString m_adopt_token;
	QPoint m_adopt_at;
	QPoint m_drag_from;
	QPoint m_window_from;
	bool m_system_move_started = false;
	QString m_set_file;             /* where this window's set was saved or came from */
	snurra_marker *m_marker = nullptr;
	QWidget *m_drop_hint = nullptr;   /* where a tile dropped here would go */
	QPointer<snurra_tile> m_current;  /* the tile the keys act on, last touched */
#ifdef CONFIG_SNURRA_STEMS
	snurra_separation *m_separation = nullptr;   /* one at a time */
	QPointer<snurra_tile> m_separating;
	QPointer<QProgressDialog> m_separate_progress;
#endif
	void stems_in(snurra_tile *tile, const QString &kept);
	void mark(const QRect &landing);
	snurra_engine *m_engine = nullptr;
#ifdef CONFIG_SNURRA_FOLLOWERS
	class snurra_follower_rack *m_rack = nullptr;
	class QDialog *m_rack_window = nullptr;
#endif
	/* The master section's window, opened from the bar (sec 3f, e). */
	QWidget *m_master_window = nullptr;   /* the master apart, a window of its own */
	QWidget *m_master_drawer = nullptr;   /* under the panel, or in the window */
	snurra_mixer::master_strip m_master_strip;
	bool m_master_open = false;
	bool m_master_apart = false;
	void show_master(bool open);
	void place_master();
	/* Quiet while nothing of it is seen (update_quiet). */
	bool m_quiet = false;
	bool m_behind_decks = false;
	void update_quiet();
	/* A train's next tile, started for the tile before it: when, so a
	 * stop before then can take it back. */
	struct following {
		QPointer<snurra_tile> next;
		qint64 at_us = 0;
	};
	QHash<snurra_tile *, following> m_following;
	QTimer *m_trains = nullptr;
	qint64 m_last_started = 0;   /* the last crossfade taken: its start */
	qint64 m_last_stopped = 0;   /* and its end */
	bool m_stays_open = false;
	bool m_play_on = false;
	bool m_snap = true;   /* set_snap */
	snap_grid m_snap_grid = snap_grid::follow;   /* set_snap_grid */
	QToolButton *m_snap_button = nullptr;   /* by the ruler */
	/* The grid's choices, as radio actions on `menu`: the snap button's
	 * held menu and the window's. */
	void add_snap_grids(class QMenu *menu);
	void show_snap();
	QList<marker_t> m_markers;
	int m_marker_held = -1;   /* dragged along the ruler */
	void sort_markers();
	/* What a handover brought, from the start of the tracks it brought. */
	QList<marker_t> take_markers(const QList<QPair<qint64, QString>> &markers, const QList<QPointer<snurra_tile>> &tiles);
	/* The marker whose flag is at `x` across the window, -1 none. */
	int marker_at(int x) const;
	void marker_pressed(int index, int x, int phase);
	void add_marker_menu(class QMenu *menu, int ruler_x);
	/* Lanes' heights, folded lanes, and the lanes scrolled down (sec 3b,
	 * "Lanes' heights"). */
	QScrollBar *m_vscroll_bar = nullptr;
	QWidget *m_lanes_cover[2] = { nullptr, nullptr };   /* above and below the lanes, scrolled */
	int m_sizing_from = -1;   /* a lane's height as its edge was pressed */
	void size_lane(int row, double pixels, bool done);
	void fit_lanes_height();
	void cover_lanes();
	/* The size grip at the corner `bottom_right` of what is shown, moved
	 * left past a track's end trim handle there (sec 3b). */
	void place_grip(class QSizeGrip *grip, const QPoint &bottom_right);
	int m_grip_shift = 0;   /* how far left it was last moved for a handle */
public:
	/* Lane `row`'s height, its waveforms', 0 as usual; and folded. Each a
	 * step to undo, as the hand's. */
	void set_lane_height(int row, int height);
	void fold_lane(int row, bool folded);
	/* Lane `row`'s waveforms showing and editing a curve: one of
	 * snurra_tile's CURVE_ or tile_state.h's automation. */
	void show_lane_curve(int row, int which);
	/* The pencil over every lane's curves (sec 3b, "Automation"): a drag
	 * draws through many points. A tool, not an edit: no step to undo.
	 * Its key is B, Ableton's draw mode's. */
	void set_pencil(bool on);
	bool pencil() const { return m_pencil; }
	/* What it draws (snurra_tile::pencil_shape_t); one chosen takes it. */
	void set_pencil_shape(int shape);
	int pencil_shape() const { return m_pencil_shape; }
	/* `track_us` of `tile`'s track onto the snap's grid of the ruler's
	 * bars, through the lane's time, where snapping is on and the set has
	 * beats; as it is otherwise. */
	qint64 snapped_track_us(snurra_tile *tile, qint64 track_us) const;
private:
	bool m_pencil = false;
	int m_pencil_shape = 0;
	/* The range (set_range), and how it is shown over the lanes. */
	int64_t m_range_from = -1, m_range_to = -1;
	int64_t m_range_anchor = -1;          /* where a drag drawing one began */
	QWidget *m_range_shade = nullptr;
	bool m_loop = false;
	QToolButton *m_loop_button = nullptr;   /* by the ruler */
	qint64 m_loop_jump_at = 0;   /* the moment the last jump back was set for */
	bool m_loop_inside = false;  /* the playhead in the range at the last tick */
	void show_range();
	void draw_range(double from_x, double to_x, bool done, bool snap = true);
	void run_loop();
	/* Every lane from timeline frame `time`, heard from the shared clock's
	 * `at_us` on: a loop's jump back, on the moment its end is heard. */
	void jump_group_at(int64_t time, qint64 at_us);
	/* The grid the ruler draws its bars by: false where no lane has beats. */
	bool ruler_grid(double &first, double &period) const;
	/* Across the window, where timeline frame `time` is: on the tracks, the
	 * lead before them, or past the set's end at its last scale. */
	double timeline_x(int64_t time) const;
	snurra_tile *split(snurra_tile *tile, int64_t time);
	/* A track's start or end pulled in or out by its handle (trim). */
	void trim(snurra_tile *tile, bool start, double pixels, bool done, bool snap);
	struct trim_t {
		QPointer<snurra_tile> tile;
		bool start = false;
		qint64 from_us = 0, end_us = 0, lane_start_us = 0, overlap_us = 0, next_overlap_us = -1;
		int64_t edge = 0;          /* the edge's timeline frame as pressed */
		double per_frame = 0;      /* pixels a timeline frame as pressed */
		qint64 fade_in_us = 0, fade_out_us = 0;
		QList<QPair<qint64, float>> middle;   /* the envelope without its fades */
	};
	trim_t m_trim;
	/* Each track's own number, kept by an undo step: a track an edit made
	 * (a split's second) is taken away by its undo and made again by its
	 * redo, with the same number. */
	QHash<const snurra_tile *, int> m_track_ids;
	int m_next_track_id = 1;
	QSet<int> m_edit_made;
	bool m_restoring = false;   /* tracks come and gone by an undo, not a hand */
	int track_id(const snurra_tile *tile) const { return m_track_ids.value(tile, 0); }
	QString m_play_on_root;
	QString m_play_on_after;        /* what the one after is being looked for, or was not found */
	bool m_play_on_now = false;     /* and is wanted at once: > was pressed */
	std::shared_ptr<std::atomic<bool>> m_play_on_stop;
	QPointer<snurra_tile> m_play_on_played;   /* ended, to go */
	void look_on(snurra_tile *last);
	void run_play_on();
	int m_loops_left = 0;           /* plays still to come; -1 for ever */
	bool m_sounding = false;        /* some tile played at the last tick */
	bool m_stopped = false;         /* by a pause or a tile going: not an end */
	int m_shift_row = -1;          /* a lane being moved by a drag, */
	snurra_tile *m_shift_tile = nullptr;   /* or a train's later tile, */
	int64_t m_shift_from_overlap = 0;      /* and its overlap before it */
	qint64 m_shift_from_us = 0;    /* and where it began before it */
	double m_shift_per_frame = 0;  /* the timeline's pixels a frame, as the drag began */
	int m_shift_laid = 0;          /* the lanes' laid width then, */
	int64_t m_shift_frames = 0;    /* and the timeline's length: its scale held (hold_scale) */
	int m_shift_let_go = 0;        /* the lanes' width held as the drag let go, for widen_for_timeline */
	/* A track faded in over another lane, and its crossing (cross_fade). */
	QHash<snurra_tile *, crossing_t> m_crossed;
	/* The other half's handle pulled on `theirs`: its fall to end at
	 * `end_us` of its track (sec 3b). */
	void cross_out(snurra_tile *theirs, qint64 end_us, bool done);
	/* Each crossed track's handle where its fall ends. */
	void show_cross_ends();
};

#endif
