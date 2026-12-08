#ifndef SNURRA_WAVE_STYLE_H
#define SNURRA_WAVE_STYLE_H

#include <QColor>
#include <QList>
#include <QObject>
#include <QPair>
#include <QString>

#include "snurra/peaks.h"

class QMenu;
class QPainter;

/*
 * How a waveform looks (the holder, 2026-12-08: "make the stripe waveform
 * like traktor's, we want several choices of looks and renderers"): its
 * colours, and the shape a column is drawn as. One choice for every
 * waveform -- a tile's, which is the deck's stripe, and the deck view's
 * scrolling ones -- as Traktor's and Mixxx's have one, kept in the
 * settings (waveform/colours, waveform/shape) only where chosen.
 *
 * The colours read a column's three bands (peaks.h):
 *   deck         one colour: the deck's, or a window's own.
 *   spectrum     by where the sound sits, low red through yellow and
 *                green to high blue, as Traktor's spectrum colours.
 *   rgb          low red, mid green, high blue, mixed, as Mixxx's RGB.
 *   infrared     the spectrum's place as dark red to yellow.
 *   ultraviolet  and as violet to pale pink.
 * The shapes:
 *   filled       mirrored about the middle, the column's loudest.
 *   bands        the three bands each mirrored, the widest under, each
 *                its own colour, as Mixxx's filtered and Rekordbox's
 *                three-band.
 *   bars         filled, a gap after every two pixels.
 *   half         rising from the bottom, as Serato's and Rekordbox's
 *                half waveforms.
 */
class snurra_wave_style : public QObject {
	Q_OBJECT
public:
	enum colours_t { deck, spectrum, rgb, infrared, ultraviolet };
	enum shape_t { filled, bands, bars, half };

	/* The one every waveform follows, as chosen. */
	static snurra_wave_style &shared();

	colours_t colours() const { return m_colours; }
	shape_t shape() const { return m_shape; }
	/* What is kept: a value of the lists below, empty for the default. */
	QString chosen_colours() const { return m_chosen_colours; }
	QString chosen_shape() const { return m_chosen_shape; }
	void choose_colours(const QString &value);
	void choose_shape(const QString &value);
	/* Label and value, the default first, its value empty. */
	static QList<QPair<QString, QString>> colour_choices();
	static QList<QPair<QString, QString>> shape_choices();
	static colours_t colours_named(const QString &value);
	static shape_t shape_named(const QString &value);
	/* "Colours" and "Shape", each a submenu of the choices. */
	void add_menus(QMenu *menu);

	/* A column's colour, `base` where it has one of its own; mixed toward
	 * `ground` by 1 - `strength` (what has been played, dimmed). */
	QColor colour_of(const snurra_peak &peak, const QColor &base, const QColor &ground, double strength = 1) const;
	/*
	 * A column of a waveform, `width` pixels from `x`, in a lane `height`
	 * high from `top`, over whatever is there: `scale` what a level is
	 * multiplied by to be the lane's whole half (a quiet track drawn as
	 * large as a loud one).
	 */
	void paint_column(QPainter &painter, int x, int width, double top, double height, const snurra_peak &peak, float scale,
	                  const QColor &base, const QColor &ground, double strength = 1) const;

signals:
	void changed();

private:
	snurra_wave_style();
	colours_t m_colours = spectrum;
	shape_t m_shape = filled;
	QString m_chosen_colours, m_chosen_shape;
};

#endif
