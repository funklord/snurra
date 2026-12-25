#ifndef SNURRA_DECK_WAVES_H
#define SNURRA_DECK_WAVES_H

#include <QColor>
#include <QString>
#include <QWidget>
#include <QElapsedTimer>
#include <QImage>
#include <QColor>

#include <array>
#include <functional>
#include <vector>

#include "snurra/controls.h"
#include "snurra/peaks.h"
#include "snurra/sections.h"
#include "snurra/source.h"

/*
 * The deck view's waveforms (project.md sec 3f, the holder's trial of
 * 2026-11-24: "the decks need to look more like modern DJ software",
 * Traktor's the look asked for): one row a deck, stacked full width above
 * the decks, each its track zoomed in and scrolling past a playhead fixed
 * at the middle, its beats and bars marked, in the deck's colour -- so
 * two tracks' beats are seen lining up, which an overview a deck wide
 * cannot show.
 *
 * Its own widget, filled from outside: `fill` is asked, at each repaint,
 * where each deck is. Peaks arrive as they are read, COLUMNS_A_SECOND of
 * them a second of the track.
 */
class snurra_deck_waves : public snurra_drawn {
	Q_OBJECT
public:
	static constexpr int COLUMNS_A_SECOND = 100;

	/*
	 * Beat lights (the holder, 2026-12-16: "a tiny beat view that flashes
	 * main and sub beats for each track and for the output totals"): four
	 * lamps for a bar's beats, the first the larger, lit by the grid, a
	 * small one under each beat's quarters; and beside them a lamp for the
	 * kicks heard in the sound itself (hits.h) -- green on the beat or
	 * half way between two, orange anywhere else: an orange lamp that
	 * keeps coming is a grid, or a tempo, that is wrong.
	 */
	struct lights_t {
		double beat = -1;      /* beats since the grid's first, -1 no grid */
		double hit_ms = -1;    /* since the last kick was heard, -1 none */
		double hit_off = 0;    /* how far that was from the nearest half beat, in beats */
		bool known = false;    /* a grid to hold it against */
		/* From a place in beats now, and the last kick's time before now. */
		void set(double beats_now, double beats_a_second, double ms_since_hit);
	};
	struct deck {
		bool loaded = false;
		/* Something of it still being made ready: its share, 0 to 1, or
		 * under 0 where that is not known. */
		bool loading = false;
		double loading_share = -1;
		double seconds = 0;   /* where its playhead is, in the track */
		double beat = 0;      /* seconds a beat, 0 for none */
		double first = 0;     /* a beat, in seconds into the track */
		bool playing = false;
		/* Its marks, in seconds into the track, -1 for none: the cue, the
		 * hot cues, and a loop playing (from < to). */
		double cue = -1;
		double hot[8] = { -1, -1, -1, -1, -1, -1, -1, -1 };
		QString hot_name[8];
		unsigned hot_colour[8] = {};   /* as QRgb, 0 for the blue */
		double loop_from = 0, loop_to = 0;
		lights_t lights;
		/* Its stems, where it has them (deck.h): names, and each heard or
		 * not and sent to the effects or not. */
		int stems = 0;
		QString stem_name[4];
		bool stem_on[4] = { true, true, true, true };
		bool stem_fx[4] = {};
		/* A mix's tracks, where it has a tracklist; and how long it is. */
		const std::vector<snurra_chapter> *chapters = nullptr;
		double length = 0;
		/* Its parts, where known (sections.h): a band under the lane, a
		 * colour a kind, as rekordbox's phrases. */
		const std::vector<snurra_section> *parts = nullptr;
		/* The deck's tempo, 1 as recorded: what a tap is heard at. */
		double tempo = 1;
	};

	explicit snurra_deck_waves(QWidget *parent = nullptr);

	void set_deck_count(int count);
	int deck_count() const { return int(m_peaks.size()); }
	/* A deck's peaks, `first` on: the columns read so far. `of`, where
	 * given, is peaks_of() as the reader began: values queued to here
	 * from a reader of the track before, the lane cleared since, are
	 * dropped rather than written over the new track's. */
	void set_peaks(int deck, int first, const std::vector<snurra_peak> &values, int of = -1);
	void clear_peaks(int deck);
	/* What a deck's peaks are of, counted up each time they are cleared;
	 * its stems' the same. */
	int peaks_of(int deck) const { return deck >= 0 && deck < int(m_peaks_of.size()) ? m_peaks_of[size_t(deck)] : 0; }
	int stem_peaks_of(int deck) const { return deck >= 0 && deck < int(m_stem_peaks_of.size()) ? m_stem_peaks_of[size_t(deck)] : 0; }
	/* How many columns a deck has, as read so far. */
	int columns(int deck) const { return deck >= 0 && deck < int(m_peaks.size()) ? int(m_peaks[size_t(deck)].size()) : 0; }
	/*
	 * A deck's lane opened into its four stems (the holder, 2026-12-18:
	 * "In each waveform view we should be able to expand them to show the
	 * 4 stems so we can do time operations on them later. Also it's a
	 * row/place to put direct operations on too"): its own waveform above,
	 * then a row a stem, on the same time, each its name and its controls
	 * at the row's start -- heard or not, sent to the effects or not --
	 * where more are to come. On the lane's right-click menu, in a lane
	 * along the width (stacked, side by side).
	 */
	void set_stems_open(int deck, bool open);
	bool stems_open(int deck) const { return deck >= 0 && deck < int(m_open.size()) && m_open[size_t(deck)]; }
	void set_stem_peaks(int deck, int stem, int first, const std::vector<snurra_peak> &values, int of = -1);
	void clear_stem_peaks(int deck);
	/* How much of a stem's peaks has been read, in columns. */
	int stem_peaks_read(int deck, int stem) const {
		return deck >= 0 && deck < int(m_stem_peaks.size()) && stem >= 0 && stem < 4 ? int(m_stem_peaks[size_t(deck)][size_t(stem)].size()) : 0;
	}
	/* Opened or shut by hand: the stems' peaks wanted, or not. */
	std::function<void(int deck, bool open)> on_stems_open;
	/* A stem's control pressed: `what` 0 heard, 1 sent to the effects. */
	std::function<void(int deck, int stem, int what)> on_stem;
	/* A stem's row and its controls, in the widget, where it is shown; an
	 * empty rect where not. */
	QRectF stem_row(int deck, int stem) const;
	QRectF stem_control(int deck, int stem, int what) const;

	/* Seconds shown across the width; the wheel changes it. */
	void set_span(double seconds);
	double span() const { return m_span; }

	std::function<void(int deck, snurra_deck_waves::deck &where)> fill;
	/* The same for all that goes out: its lights, at the right end. */
	std::function<void(lights_t &lights)> fill_output;
	/* The track of a mix under `at`, said as the overview says it. */
	QString chapter_said(const QPointF &at) const;
	/* Where a lane's lights are drawn, and the output's (deck -1). */
	QRectF lights_rect(int deck) const;
	/* A scratch (project.md sec 3f, c3 step 3): a hand put on a deck's
	 * lane, moved, and taken off -- `seconds` where the hand has the
	 * record, in the track. */
	std::function<void(int deck, bool on)> on_hold;
	std::function<void(int deck, double seconds)> on_hand;
	/* What a deck's lane shows, `from` to `to` seconds of its track, at
	 * each frame it is drawn; both 0 once the lanes are hidden. Traktor's
	 * stripe marks it (snurra_tile::set_waveform_window). */
	std::function<void(int deck, double from, double to)> on_window;
	/* The deck whose lane is at `at`, and how far along the lane `at` is;
	 * -1 for none. */
	int lane_at(QPointF at, double &along) const;

	/* How the decks' lanes are laid out (the holder, 2026-11-24:
	 * "waveforms horizontally side by side or on top of each other or
	 * vertical, especially with 4ch"): rows stacked full width, columns
	 * side by side, or vertical lanes, time running down or up. A setting
	 * (decks/waveforms, on the waveforms' right-click menu), stacked by
	 * default. */
	enum layout_t { stacked, side_by_side, vertical, vertical_up };
	/* A vertical lane either way. */
	bool upright() const { return m_layout == vertical || m_layout == vertical_up; }
	void set_layout(layout_t layout);
	layout_t layout() const { return m_layout; }
	/* Chosen by hand and kept; empty for the default. */
	void choose_layout(const QString &value);
	static layout_t layout_named(const QString &value);

	/* The colour a deck is known by, here and on its deck. */
	static QColor colour_of(int deck);

	/*
	 * The grid edited by hand on a lane (project.md #decks-against-market,
	 * rekordbox's grid edit and Traktor's grid tools): "GRID" at a lane's
	 * start, its menu, or G with the lanes in focus puts that deck's lane
	 * in the mode, framed, where
	 *
	 *   a drag      slides the grid under the hand, the zoom's seconds a
	 *               pixel, as one change let go;
	 *   1 HERE, D   puts the bar's one where the playhead is;
	 *   TAP, T      sets the tempo from the taps, from the fourth on,
	 *               heard at the deck's tempo;
	 *   -, +        the tempo 0.01 BPM down or up (with Ctrl 0.1), the
	 *               beat under the playhead held;
	 *   arrows      the grid 1 ms earlier or later (with Ctrl 10 ms);
	 *   UNDO, Z     the last change made in the mode taken back;
	 *   Esc, G      out of it, its changes kept.
 *
 * The keys are taken before the view's (dj.cpp's take_key), whose D, T, Z
 * and G are a deck's play, listen, pad and the crossfader.
	 *
	 * Each change is a grid the deck keeps by hand (on_grid; tile.h's
	 * set_grid_by_hand), in seconds of the track.
	 */
	void set_grid_edit(int deck);   /* -1 for none; the lanes take the focus */
	/* Whether a key is the grid edit's, before the view's own keys: G
	 * with the lanes in focus, and in the mode its keys -- the lanes
	 * have the focus only by Tab or by the mode, never by a scratch, so
	 * a key they take is one the person meant for them, as a text
	 * field's typing is. */
	bool takes_key(const class QKeyEvent &key) const;
	int grid_edit() const { return m_grid_deck; }
	std::function<void(int deck, double first_seconds, double beat_seconds)> on_grid;
	/* The grid edit's acts on the deck in the mode, none outside it. */
	void grid_downbeat();
	void grid_tempo_by(double bpm);
	void grid_slide(double seconds);
	/* A tap, `at` seconds on any clock that runs on (the keyboard's and a
	 * click's, the widget's own). */
	void grid_tap(double at);
	bool grid_undo();
	/* The drawn buttons of a lane's grid edit: 0 GRID, then 1 HERE, TAP,
	 * -, +, UNDO, shown only in the mode. */
	enum grid_button { grid_toggle, grid_here, grid_tap_button, grid_slower, grid_faster, grid_undo_button, grid_buttons };
	QRectF grid_button_rect(int deck, int button) const;
	/* Laid out for a finger (a phone's layout): the grid edit's buttons
	 * in a strip a finger high under the lanes while a lane is in the
	 * mode, GRID as high as its lane. */
	void set_touch(bool touch);
	bool touch() const { return m_touch; }
	/* That strip, where it is shown; an empty rect where not. */
	QRectF strip_rect() const;
	/* The part of a deck's track under `at`, said: "the drop, 1:23 to 2:10". */
	QString part_said(const QPointF &at) const;

protected:
	bool event(QEvent *event) override;
	void paintEvent(QPaintEvent *event) override;
	void wheelEvent(QWheelEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;
	void contextMenuEvent(QContextMenuEvent *event) override;
	void hideEvent(QHideEvent *event) override;
	void keyPressEvent(QKeyEvent *event) override;
	QSize sizeHint() const override;

private:
	std::vector<std::vector<snurra_peak>> m_peaks;
	std::vector<bool> m_open;   /* each deck's lane opened into its stems */
	std::vector<std::array<std::vector<snurra_peak>, 4>> m_stem_peaks;
	std::vector<int> m_peaks_of, m_stem_peaks_of;   /* each deck's, peaks_of() */
	QRect lane_rect(int deck) const;
	int lane_top(int deck) const;   /* stacked */
	int strip_high() const;
	int lanes_high() const;
	bool m_touch = false;
	void paint_stems(class QPainter &painter, int index, const deck &where, const QRect &lane);
	double m_span = 8;
	layout_t m_layout = stacked;
	/* Each deck's peaks halved again and again, each entry the loudest of
	 * the two below: what a pixel reads zoomed out (empty until drawn). */
	std::vector<std::vector<std::vector<snurra_peak>>> m_pyramid;
	const std::vector<snurra_peak> &level_of(int deck, int level);
	QElapsedTimer m_built;
	std::vector<double> m_last;   /* each deck's place at the last frame */
	std::vector<double> m_last_marks;   /* and its marks, summed to see them change */
	bool m_stale = true;
	/* Each lane's images kept between frames (paint_lane). */
	struct lane_cache {
		QImage ahead;   /* the track drawn, played and to come alike, as Traktor's */
		int64_t origin = 0;           /* the track's pixel column at image column 0 */
		double pixels_a_second = 0;
		QColor ground;
		int generation = -1;          /* of the peaks drawn */
		int style = -1;               /* of the waveforms' look drawn (wave_style.h) */
		QElapsedTimer drawn;          /* when drawn whole */
	};
	std::vector<lane_cache> m_cache;
	int m_style = 0;                  /* the look, counted as it is chosen */
	std::vector<int> m_generations;   /* each deck's peaks, counted as they change */
	int m_generation_of(int deck) const { return deck < int(m_generations.size()) ? m_generations[size_t(deck)] : 0; }
	void bump_generation(int deck) {
		if (deck >= int(m_generations.size())) m_generations.resize(size_t(deck) + 1, 0);
		++m_generations[size_t(deck)];
	}
	/* The grid edit: the deck in it, -1 none; the grids it made, for
	 * undo; a drag's slide while the hand is down; the taps so far. */
	int m_grid_deck = -1;
	int m_chosen = 0;             /* the lane last pressed: G's */
	std::vector<std::pair<double, double>> m_grid_undo;   /* first, beat */
	int m_sliding = -1;
	double m_slide_from = 0, m_slide = 0;
	std::vector<double> m_taps;
	QElapsedTimer m_tap_clock;
	void set_grid(int deck, double first, double beat, bool undoable = true);
	bool grid_now(deck &where) const;
	int part_at(const deck &where, double seconds) const;
	int m_held = -1;              /* the deck under the hand */
	double m_held_from = 0;       /* where along its lane the hand went down */
	double m_held_seconds = 0;    /* and where its record was then */
	void paint_lights(class QPainter &painter, const QRectF &where, const lights_t &lights, const QString &name) const;
	void paint_grid_edit(class QPainter &painter, int index, const QRect &lane);
	void paint_lane(class QPainter &painter, int index, const deck &where, double along, double across);
};

#endif
