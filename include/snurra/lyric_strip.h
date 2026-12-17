#ifndef SNURRA_LYRIC_STRIP_H
#define SNURRA_LYRIC_STRIP_H

#include <QList>
#include <QPointer>
#include <QWidget>

#include <functional>

#include "snurra/lyrics.h"

class QTimer;
class snurra_tile;

/*
 * The words being sung, over the decks (project.md sec 3h; the holder,
 * 2026-12-17: "i still haven't seen any lyrics"): one line, of the deck
 * heard most, its words lit as they are sung, and the next one beside it in
 * grey. Until then lyrics were drawn on the dancefloor's window alone. No
 * height at all while there are none, so it costs a view nothing; while
 * they are being made, it says so.
 */
class snurra_lyric_strip : public QWidget {
	Q_OBJECT
public:
	explicit snurra_lyric_strip(std::function<QList<snurra_tile *>()> tiles, QWidget *parent = nullptr);
	/* `track`'s lyrics have just been made, or changed. */
	void read_again(const QString &track);
	/* What is being done for `track`, shown while it is the one heard and
	 * has none; empty when that is over. */
	void set_making(const QString &track, const QString &said);

	/* Whether the layout has a place for it: there it comes and goes with
	 * the words, and is gone rather than flat without them, or the space
	 * on either side of it stayed. */
	void set_placed(bool placed);

	/* As shown, for a test: the line sung, how many of its words are lit,
	 * and the next. */
	QString line() const { return m_line; }
	int lit() const { return m_lit; }
	QString next() const { return m_next; }

	QSize sizeHint() const override;
	QSize minimumSizeHint() const override { return { 1, sizeHint().height() }; }

protected:
	void paintEvent(QPaintEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;

private:
	void look();
	std::function<QList<snurra_tile *>()> m_tiles;
	QTimer *m_timer;
	QString m_track, m_making_of, m_making;
	snurra_lyrics m_lyrics;
	QStringList m_untimed;   /* the track's words where they carry no times */
	QStringList m_to_read;   /* its words either way, for a click */
	QPointer<class QDialog> m_sheet;
	bool m_open = false;   /* there is something to say */
	bool m_placed = true;
	QString m_line, m_next;
	QStringList m_words;   /* the line's, where it is timed within */
	int m_lit = 0;
};

#endif
