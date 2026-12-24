#ifndef SNURRA_FOLLOWER_OVERVIEW_H
#define SNURRA_FOLLOWER_OVERVIEW_H

#include <QWidget>

#include <cstdint>

class QTimer;
struct snurra_place;
class snurra_follower;
class snurra_follower_rack;

/*
 * Every follower of a rack at once, on the bars to come (project.md
 * #follower-overview; the holder, 2026-12-23: "making the followers better
 * ... better overview"). A lane a device, in the rack's order: at its left
 * its name, lit while it is on, and its level as a bar under it; across,
 * what it will play in each sixteenth, as tall as it is hard -- the drums a
 * row each of hat, snare and kick. Over the lanes the bars' numbers, the
 * part of the track each is in and how the followers play it there (in
 * full, held back, thin), where a fill comes, and the chords the pad plays.
 * Now is a line a ninth of the way across, as in each device's own view.
 *
 * A name pressed turns its device on or off; a lane pressed brings the
 * device into sight in the rack.
 */
class snurra_follower_overview : public QWidget {
	Q_OBJECT
public:
	explicit snurra_follower_overview(snurra_follower_rack *rack, QWidget *parent = nullptr);
	QSize sizeHint() const override;
	QSize minimumSizeHint() const override;
	/* The colour of a word not lit: between `text` and its `ground`. */
	static QColor dimmed(const QColor &text, const QColor &ground);

	/* For a test and for a press: where a lane is, its name's part, and the
	 * beat at `x` across, counted from the bars' first. */
	QRect lane_rect(int lane) const;
	QRect name_rect(int lane) const;
	double beat_at(double x) const;
	/* The sixteenths device `word` will play in the bars in sight now; 0
	 * for one off or not yet composed. */
	int marks(const QString &word) const;
	/* What is said over bar `bar`: the part it is in, "" where the parts
	 * are not known or not played by; and the chord the pad plays on its
	 * beat `beat`, "" for none on or none composed. */
	QString part_of(int64_t bar) const;
	QString chord_of(int64_t bar, int beat) const;
	/* The beat now, counted from the bars' first, by the first device that
	 * is on and follows something; false for none. */
	bool now(double &beat) const;

protected:
	void paintEvent(QPaintEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;
	bool event(QEvent *event) override;
	void showEvent(QShowEvent *event) override;
	void hideEvent(QHideEvent *event) override;

private:
	snurra_follower *leading() const;
	snurra_place place_of(int64_t bar, int &part) const;
	int name_wide() const;
	int head_high() const;
	int lane_high() const;
	double x_of(double beat, double now) const;
	snurra_follower_rack *m_rack;
	QTimer *m_timer;
	double m_now = 0;
	bool m_going = false;
};

/* A chord's name from its pitch classes (C = bit 0): "Am", "F", "G7",
 * "Cmaj7"; the lowest class where it is none of the shapes known, "" for
 * none. */
QString snurra_chord_name(uint16_t mask);

#endif
