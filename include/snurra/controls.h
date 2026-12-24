#ifndef SNURRA_CONTROLS_H
#define SNURRA_CONTROLS_H

#include <QComboBox>
#include <QFont>
#include <QDial>
#include <QSlider>

/*
 * The controls snurra uses everywhere (the holder, 2026-11-25: "Do not
 * use standard knobs, they are broken, we decide on a set of widgets and
 * their config we use throughout the software, use the ones we fixed
 * before. We also need DJ-faders"). Two kinds, and which is which by how
 * a DJ's hand uses it (project.md sec 3f):
 *
 *  - snurra_knob: turned a little and often -- gain, the EQ's parts, a
 *    key shift, a master level. Small.
 *  - snurra_fader: thrown far and watched -- a channel's fader and a
 *    tempo vertical, the crossfader horizontal. Long, with a cap.
 *
 * Neither jumps to where a press lands, both go back to their home value
 * on a double-click, and both take the wheel and the keys as Qt's do.
 */

/*
 * A knob (2026-11-18: "a knob should be held L mouse button or touch and
 * then up/down"): held and moved up to turn it up, down to turn it down,
 * its whole range in twelve lines of text, wherever on it the press began. Qt's own
 * QDial follows the pointer's angle round its centre, which at two lines
 * across leaves a few pixels between one end and the other, jumps to
 * wherever the press landed, and has no gesture a finger can make.
 * `home` is where a double-click puts it -- 0 dB, no shift.
 */
class snurra_knob : public QDial {
	Q_OBJECT
public:
	explicit snurra_knob(QWidget *parent = nullptr);
	void set_home(int home) { m_home = home; }
	int home() const { return m_home; }
	/* Steps a press and drag of `pixels` upward gives. */
	int steps_for(double pixels) const;
	/* Its name, small on its face: for a finger, which no tooltip
	 * answers. Empty, none. */
	void set_caption(const QString &said);
	/* The colour its caption is drawn in: the palette's button text where
	 * that reads on the face the style draws, else black or white, which
	 * does. */
	QColor caption_colour() const;
	/* The font it is drawn in: a quarter of its height, smaller where
	 * the word is wider than the face. */
	QFont caption_font() const;

protected:
	void paintEvent(QPaintEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;
	void mouseDoubleClickEvent(QMouseEvent *event) override;

private:
	bool m_held = false;
	int m_from = 0;
	double m_from_y = 0;
	int m_home = 0;
	QString m_caption;
	/* The face's colour, sampled once for each size and palette. */
	mutable QColor m_face;
	mutable QSize m_face_size;
	mutable qint64 m_face_palette = -1;
};

/* `wanted` where it reads on `face`, else black or white, whichever does. */
QColor snurra_text_on(const QColor &face, const QColor &wanted);

/*
 * `widget` given a finger of its own, whatever the others do: Qt makes a
 * mouse of the first finger down and of no other, so a roll held on a
 * phone left nothing to pull the crossfader with. Each finger on such a
 * widget is a left press, its moves and its release, to that widget
 * alone. `on` false, as Qt has it.
 */
void snurra_take_fingers(QWidget *widget, bool on);

/*
 * `font` made `by` times as large: by its point size where it has one,
 * else by its pixel size -- Android's fonts are sized in pixels, their
 * point size -1, so a smaller word set as `pointSizeF() * 0.8` was -0.8,
 * refused, and the size never changed (the Fold3's log, 2026-12-13: 191
 * such warnings in half a minute; the decks' BPM was never large).
 */
void snurra_scale_font(QFont &font, double by);

/*
 * `widget`'s context menu for a finger too: a press held still for 600 ms
 * asks for it as a right-click does (customContextMenuRequested, where it
 * was pressed). For a widget a press does nothing else to -- a label --
 * since a held fader moves and a held jump repeats: a phone has no right
 * button, and a menu reached only by one is not on a phone at all.
 */
/* A toggle's on drawn in the highlight colour: Fusion's checked button
 * is a shade darker than its unchecked one, so a running Auto DJ looked
 * the same as one stopped. The size is the same either way. */
void snurra_show_on(class QAbstractButton *button);
/*
 * A button that opens something lit while a thing inside it is going (the
 * holder, 2026-12-17: "any of the buttons that has something active inside
 * it, like the followers or FX should be coloured or highlighted"): green,
 * whether what it opens is in sight or not; chosen as well, the highlight's
 * edge round it. Called as often as wanted; it draws only on a change.
 */
void snurra_show_active(class QAbstractButton *button, bool active);
bool snurra_shown_active(const class QAbstractButton *button);
/* "?": pressed, the next control clicked or tapped says what it does --
 * its tooltip, or its name where it has none -- rather than doing it (the
 * holder 2026-12-15: "a question mark cursor button to tell us what the
 * buttons do"). A finger has no hover, so no tooltip, and this is how a
 * phone reads them. */
class QRect;
class QPalette;
class QPainter;
class QToolButton *snurra_help_button(QWidget *parent);
void snurra_menu_on_hold(QWidget *widget);
/* A loading bar drawn along the foot of `in`: `share` of it, 0 to 1, or a
 * piece going to and fro where that is under 0, by the clock, so every one
 * on a window goes together. */
void snurra_paint_loading(QPainter &painter, const QRect &in, double share, const QPalette &palette);
/* The same for a press on `widget` asking `asking`'s menu -- a list's
 * viewport its list's, whose menu is asked at viewport places -- and
 * taken off again with `on` false, for a list a mouse uses too: held,
 * a press before a drag would ask. */
void snurra_menu_on_hold(QWidget *widget, QWidget *asking, bool on);

/*
 * A list to choose from. For a finger it opens as a menu, its rows as high
 * as one asks. Items under a word that cannot be chosen are its group, and
 * the groups come first, then the one chosen's, so that no menu is longer
 * than the screen. Qt's own list lost a quick tap besides: the release
 * came while it was being put up (Android, 6.12; beerssh measured 60 ms of
 * touch lost and 120 not).
 */
class snurra_choice : public QComboBox {
	Q_OBJECT
public:
	using QComboBox::QComboBox;
	void set_touch(bool touch) { m_touch = touch; }
	void showPopup() override;

private:
	void show_items(int from, int to);
	QString finger_rows(int rows) const;
	bool m_touch = false;
};

/*
 * A DJ fader: a groove, a flat cap with a line across it, ticks along the
 * scale, as a mixer's -- not a desktop slider's handle and filled track.
 * Held, it moves by as much as the hand does from where it was, never to
 * where the press landed, so a touch does not jump a channel to silence.
 * Vertical, up is more; horizontal, right is more.
 */
class snurra_fader : public QSlider {
	Q_OBJECT
public:
	explicit snurra_fader(Qt::Orientation orientation, QWidget *parent = nullptr);
	void set_home(int home) { m_home = home; }
	int home() const { return m_home; }
	/* Small, for a compact panel -- a window's tile -- rather than a
	 * mixer's long throw: a line and a half thick, its cap smaller. */
	void set_compact(bool compact);
	bool compact() const { return m_compact; }
	/* The value a drag of `pixels` along it, from `from`, gives. */
	int value_after(int from, double pixels) const;

protected:
	void paintEvent(QPaintEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;
	void mouseDoubleClickEvent(QMouseEvent *event) override;
	QSize sizeHint() const override;
	QSize minimumSizeHint() const override;

private:
	int travel() const;
	QRect cap_rect() const;
	bool m_held = false;
	int m_from = 0;
	double m_from_at = 0;
	int m_home = 0;
	bool m_compact = false;
};

#endif
