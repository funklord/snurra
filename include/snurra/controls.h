#ifndef SNURRA_CONTROLS_H
#define SNURRA_CONTROLS_H

#include <QComboBox>
#include <QPointer>
#include <QFont>
#include <QDial>
#include <QSlider>

#include <QAccessible>

#include <functional>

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
	QString caption() const { return m_caption; }
	/* The colour its caption is drawn in: the palette's button text where
	 * that reads on the face the style draws, else black or white, which
	 * does. */
	QColor caption_colour() const;
	/* The font it is drawn in: a quarter of its height, smaller where
	 * the word is wider than the face. */
	QFont caption_font() const;
	/*
	 * Its value said on its face, as the followers' knobs say theirs
	 * (follower_panel.h): while it is pointed at, held, or for a moment
	 * after it moves, its value in place of its caption -- a number,
	 * signed where its range goes below nothing, or `words`'s -- and its
	 * caption lit while it stands away from its home, so which knobs are
	 * a choice of the person's shows at a glance.
	 */
	void set_shows_value(bool shows, std::function<QString(int)> words = nullptr);
	bool shows_value() const { return m_shows_value; }
	/* What is on its face now: its caption, or its value. */
	QString shown() const;
	/* Whether it stands away from its home, its caption lit. */
	bool lit() const { return m_shows_value && value() != m_home; }
	/* Its value no longer shown for the moment after a move: for one set
	 * by the program rather than turned, a pad's settings shown. */
	void rest_value();

protected:
	void paintEvent(QPaintEvent *event) override;
	void enterEvent(QEnterEvent *event) override;
	void leaveEvent(QEvent *event) override;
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
	bool m_shows_value = false;
	std::function<QString(int)> m_words;
	class QTimer *m_shown_for = nullptr;   /* the moment after a move */
	/* The face's colour, sampled once for each size and palette. */
	mutable QColor m_face;
	mutable QSize m_face_size;
	mutable qint64 m_face_palette = -1;
};

/*
 * What a screen reader says of a knob's or a fader's value: `said` gives
 * the words for a value -- "-3 dB", "75 %" -- as its accessible value
 * text, which TalkBack reads after the name (project.md #accessibility;
 * Qt's AT-SPI hands Orca the number alone, so on Linux the words lead
 * the description too). A snurra_knob, snurra_fader or snurra_slider; one
 * with none says its number. A snurra_knob with no accessible name is
 * read by its caption.
 */
void snurra_say_value(class QAbstractSlider *slider, std::function<QString(int)> said);
/*
 * A widget snurra draws itself -- a waveform, a ruler, the touch pad --
 * and a plain slider of its own: their own classes, so that the accessible
 * interface is snurra's, which Qt asks for by the class's name before its
 * own for QWidget and QSlider (Qt 6.8 asks the factories in the order
 * they were put in, 6.12 the last first, and QApplication puts its own in).
 */
class snurra_drawn : public QWidget {
	Q_OBJECT
public:
	explicit snurra_drawn(QWidget *parent = nullptr);
};
class snurra_slider : public QSlider {
	Q_OBJECT
public:
	explicit snurra_slider(Qt::Orientation orientation, QWidget *parent = nullptr);
};
/*
 * For a snurra_drawn: `said` gives what it shows now ("Night drive, 1:23
 * of 4:00"), read as its value and ahead of its tooltip, and `role` what
 * kind of thing it is. Set before a screen reader first asks.
 */
void snurra_say_state(snurra_drawn *widget, QAccessible::Role role, std::function<QString()> said);
/* The words said for `slider`'s value now. */
QString snurra_value_said(const class QAbstractSlider *slider);
/* The two said most: its value in whole dB, signed ("+3 dB"), and its
 * place in its range as a share of a hundred ("75 %"). */
void snurra_say_db(class QAbstractSlider *slider);
void snurra_say_percent(class QAbstractSlider *slider);

/*
 * The keyboard's way into a part whose window takes the keys itself
 * (project.md #accessibility): every control under `root` that takes the
 * focus takes it from Tab alone, never from a click -- a knob clicked
 * keeps no arrows, a button clicked no space -- and a pane that scrolls
 * takes none, Tab going on to what is in it, each brought into sight.
 * What has no focus stays so.
 */
void snurra_tab_only(QWidget *root);
/* Tab through `order` as it is listed, those missing passed over; and the
 * widgets of `layout` in the order it lays them, its inner layouts' in
 * their place: for a row whose widgets were made in another order than
 * they are seen in. */
void snurra_tab_along(const QList<QWidget *> &order);
QList<QWidget *> snurra_widgets_of(const class QLayout *layout);
/*
 * The focus shown on a list that has it with no row in sight to show it
 * on -- an empty one, or one Tab reached before a row was chosen -- as a
 * line in the highlight round its viewport: Fusion draws the focus on the
 * current row alone. Called from the list's paintEvent after its own.
 */
void snurra_paint_list_focus(class QAbstractItemView *list);

/* `wanted` where it reads on `face` -- WCAG's 4.5 to 1 for words --
 * else black or white, whichever reads better. */
QColor snurra_text_on(const QColor &face, const QColor &wanted);
/* WCAG 2's contrast between two colours, from 1 (the same) to 21 (black
 * and white), as their relative luminances have it. */
double snurra_contrast(const QColor &one, const QColor &other);
/* Black or white, whichever reads better on `ground`. */
QColor snurra_ink_on(const QColor &ground);
/* A colour drawn onto `ground` -- a cue's flag, a meter's segment -- made
 * darker on a light ground or lighter on a dark one, its hue kept, until
 * it stands `least` to 1 against it: WCAG's 3 for a mark that has to be
 * seen, 4.5 for words (project.md #accessibility). As it is where it
 * already does. */
QColor snurra_mark_on(const QColor &mark, const QColor &ground, double least = 3);
/* The colour a word is lit in where what it names is turned from where it
 * was made: the highlight, darker on a light `ground`, lighter on a dark
 * one -- the followers' knobs' words and a knob's face alike. */
QColor snurra_lit_colour(const QPalette &palette, const QColor &ground);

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
/* Held, a press asks for the widget's menu; and a button so held is not
 * clicked as it is let go. */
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
	explicit snurra_choice(QWidget *parent = nullptr);
	void set_touch(bool touch) { m_touch = touch; }
	void showPopup() override;
	/* Its list opened at another widget, for one not shown itself: a menu
	 * leads to it. */
	void set_opens_at(QWidget *other) { m_opens_at = other; }

private:
	void show_items(int from, int to);
	QWidget *opens_at() { return m_opens_at ? m_opens_at.data() : this; }
	QPointer<QWidget> m_opens_at;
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
