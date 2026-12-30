#ifndef SNURRA_EQ_KNOBS_H
#define SNURRA_EQ_KNOBS_H

#include <QWidget>

class QLabel;
class QToolButton;
class snurra_knob;

/*
 * The EQ as knobs, one arrangement wherever it is (the holder,
 * 2026-12-14: "do the EQ and master as one layout too"): HI and MID over
 * LOW and the filter, each its name over it, a DJ mixer's three bands and
 * its one-knob filter in two lines -- a deck's strip on the decks' mixer,
 * a tile's EQ, the master's (no filter: its place stays empty, so its
 * three are where a deck's are).
 *
 * The knobs run as a DJ mixer's: -100 the kill, 0 at their middle, 100
 * +6 dB (snurra_mixer::KILL_STEP; db_of, step_of); the filter -100 a low
 * pass all the way to 100 a high pass. What they are wired to is the
 * holder's of the widget.
 */
class snurra_eq_knobs : public QWidget {
	Q_OBJECT
public:
	/* `who`, the start of each knob's accessible name ("Deck A", "Master");
	 * `size`, a knob's side in pixels. */
	snurra_eq_knobs(QWidget *parent, const QString &who, bool with_filter, int size);

	snurra_knob *high = nullptr, *mid = nullptr, *low = nullptr;
	snurra_knob *filter = nullptr;   /* none on the master */
	QLabel *high_name = nullptr, *mid_name = nullptr, *low_name = nullptr, *filter_name = nullptr;
	/* A mixer's kill switches, low, mid and high (eq.h, snurra_eq::kill),
	 * under the knobs; told by kill_toggled, shown by show_kills. */
	QToolButton *kill[3] = {};
	void show_kills(const bool (&on)[3]);

	/* A knob's side, for a finger or a mouse: the arrangement stays. */
	/* HI, MID and LOW with their names, or only the filter and the kills. */
	void show_bands(bool shown);
	void set_knob_size(int size);

	/* The steps a knob runs in, as dB, and back. */
	static float db_of(int step);
	static int step_of(float db);
	/* A band's step and the filter's as a screen reader says them:
	 * "-3.0 dB", "killed"; "off", "low pass, 40 %". */
	static QString band_said(int step);
	static QString filter_said(int step);

signals:
	void kill_toggled(int part, bool on);
};

/*
 * How a tile's EQ is shown (the holder, 2026-12-14: "The eq should be
 * fully configurable to plain knobs or less features on the line"), one
 * choice for every tile, each kept only once made:
 *
 *   shown   "line" the drawn line with the filter's knob beside it (the
 *           default, as it was), "knobs" the knobs alone, "both";
 *   bands   bands past the three on the line (default on);
 *   filter  the filter drawn into the line while turned (default on).
 *
 * The same on a mixer's strip. The master's line always shows (the
 * holder, 2026-12-18: "the main EQ is always a drawn EQ"), its knobs
 * only where knobs are. The spectrum behind it is a choice of its own
 * (spectrum.h). The strips' wider line, on the deck, is opened by the
 * strip's EQ whatever is chosen.
 */
QString snurra_eq_shown();
bool snurra_eq_line_bands();
bool snurra_eq_line_filter();
/* "EQ shown" and the line's two, a submenu of `into`, with "as by
 * default". */
void snurra_add_eq_menu(class QMenu *into);

/* Says when an EQ choice changes. */
class snurra_eq_view : public QObject {
	Q_OBJECT
public:
	static snurra_eq_view &changes();
signals:
	void changed();
};

#endif
