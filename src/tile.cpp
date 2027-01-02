#include "snurra/tile.h"
#include "qtkit/qtkit_awake.h"
#include "qtkit/qtkit_fit.h"
#include "qtkit/qtkit_style.h"
#include "snurra/in_window.h"
#include "snurra/eq_line.h"
#include "snurra/eq_knobs.h"
#include "snurra/names.h"
#include "snurra/wave_style.h"
#include "snurra/controls.h"
#include "snurra/spectrum.h"
#include "snurra/source.h"
#if SNURRA_GL
#include "snurra/video_gl.h"
#endif

#include <QCoreApplication>
#include <QDial>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QPainterPath>
#include <QGuiApplication>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QToolTip>
#include <QApplication>
#include <QInputDialog>
#include <QLoggingCategory>
#include <QMenu>
#include <QMetaMethod>
#include <QMimeData>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QPointer>
#include <QSettings>
#include <QStandardPaths>
#include <QPainter>
#include <QProxyStyle>
#include <QRandomGenerator>
#include <QSlider>
#include <QStyle>
#include <QStyleOptionToolButton>
#include <QLibrary>
#include <QProgressBar>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#if SNURRA_DBUS
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#endif

#include <cmath>
#include <complex>

#include "snurra/beat_map.h"
#include "snurra/balance.h"
#include "snurra/beats.h"
#include "snurra/deck.h"
#include "snurra/hot_cues.h"
#include "snurra/scanner.h"
#include "snurra/sections.h"
#ifdef CONFIG_SNURRA_STEMS
#include "snurra/separate.h"
#endif
#include "snurra/library.h"
#include "snurra/timeline.h"
#include "snurra/engine.h"
#include "snurra/peaks.h"
#include "snurra/subtitles.h"
#include "snurra/palette.h"
#include "snurra/video.h"
#include "snurra/marks.h"
#include "snurra/motion.h"
#include "snurra/app_state.h"

Q_LOGGING_CATEGORY(tile_beats_log, "snurra.tile.beats", QtInfoMsg)
Q_LOGGING_CATEGORY(tile_log, "snurra.tile", QtInfoMsg)

namespace {
/* The colours a cue may have: Traktor's and rekordbox's handful, each
 * told from the others at a pad's size. */
const struct {
	const char *name;
	QRgb colour;
} HOT_COLOURS[] = { { QT_TRANSLATE_NOOP("QObject", "Red"), 0xffe03c3c },    { QT_TRANSLATE_NOOP("QObject", "Orange"), 0xffe88020 },
	            { QT_TRANSLATE_NOOP("QObject", "Yellow"), 0xffc8a800 }, { QT_TRANSLATE_NOOP("QObject", "Green"), 0xff2ea84a },
	            { QT_TRANSLATE_NOOP("QObject", "Purple"), 0xff8a50d8 }, { QT_TRANSLATE_NOOP("QObject", "Pink"), 0xffe050a0 } };

/* A cue found by itself is coloured by what it is (HOT_COLOURS): a drop
 * red, a breakdown purple, the hook pink, the outro orange, and the first
 * beat the one blue, as one set by hand -- 0 for that blue. */
static QRgb colour_of_section(snurra_section_kind kind) {
	switch (kind) {
	case SNURRA_DROP: return HOT_COLOURS[0].colour;
	case SNURRA_OUTRO: return HOT_COLOURS[1].colour;
	case SNURRA_BREAKDOWN: return HOT_COLOURS[4].colour;
	case SNURRA_HOOK: return HOT_COLOURS[5].colour;
	/* A chorus is a song's drop, its bridge a breakdown; verses green,
	 * and the parts of a pattern as they stand, yellow. */
	case SNURRA_CHORUS: return HOT_COLOURS[0].colour;
	case SNURRA_BRIDGE: return HOT_COLOURS[4].colour;
	case SNURRA_VERSE: return HOT_COLOURS[3].colour;
	case SNURRA_PART: return HOT_COLOURS[2].colour;
	case SNURRA_INTRO:
	case SNURRA_FIRST_BEAT: break;
	}
	return 0;
}

/* The blue a cue set by hand has, and a part with no colour of its own. */
constexpr QRgb CUE_BLUE = 0xff30a0f0;

/*
 * A jump: the media keys' seek arrow and its step, "4 bars", or close-set
 * where the deck has not the room, "4b", or the arrow alone. The holder,
 * 2026-12-13, on the Fold3's cover: "there are no fwd/back buttons?" --
 * they were there, as "\u20394b" and "4b\u203a", a thin quote mark that
 * did not read as back and forward; before that Qt cut the face to
 * "\u2039...s". It asks the room of the whole face and makes do with less,
 * so which shows follows the room it is given, never the face it shows.
 */
class jump_button : public QToolButton {
public:
	jump_button(QStyle::StandardPixmap arrow, QWidget *parent) : QToolButton(parent) {
		setIcon(style()->standardIcon(arrow));
		setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
		/* Forward's arrow after its step, as back's before. */
		if (arrow == QStyle::SP_MediaSeekForward) setLayoutDirection(Qt::RightToLeft);
	}
	void set_faces(const QString &full, const QString &brief) {
		m_faces = { full, brief, QString() };
		pick();
		updateGeometry();
	}
	QSize sizeHint() const override { return with_face(QToolButton::sizeHint(), m_faces.value(0)); }
	/* QToolButton's own minimum is its size hint, this one's: from the
	 * hint for the face it has, then -- the arrow alone. */
	QSize minimumSizeHint() const override { return with_face(QToolButton::sizeHint(), QString()); }

protected:
	void resizeEvent(QResizeEvent *event) override {
		QToolButton::resizeEvent(event);
		pick();
	}

private:
	QStringList m_faces;   /* whole, close-set, none */
	/* The hint as if the face were `face`, from the one it has: its words'
	 * width, and none of the gap after the arrow where it has none. */
	QSize with_face(QSize hint, const QString &face) const {
		if (m_faces.isEmpty()) return hint;
		const int gap = 4;
		const int now = text().isEmpty() ? 0 : fontMetrics().horizontalAdvance(text()) + gap;
		const int then = face.isEmpty() ? 0 : fontMetrics().horizontalAdvance(face) + gap;
		hint.setWidth(hint.width() - now + then);
		return hint;
	}
	void pick() {
		if (m_faces.isEmpty()) return;
		QString face = m_faces.last();
		for (const QString &one : m_faces)
			if (width() >= with_face(QToolButton::sizeHint(), one).width()) {
				face = one;
				break;
			}
		if (text() != face) setText(face);
	}
};

/*
 * A hot cue's pad: its name where it has one, cut to the pad, over a bar
 * of its colour. Held by a finger, which has no right button, it opens
 * the cue's menu, and that press does not go to the cue as well.
 */
class hot_pad : public QToolButton {
public:
	explicit hot_pad(QWidget *parent) : QToolButton(parent) {
		m_hold.setSingleShot(true);
		m_hold.setInterval(600);
		QObject::connect(&m_hold, &QTimer::timeout, this, [this] {
			if (!isDown()) return;
			/* Held as a gesture of its own, the hold is not for the menu:
			 * let go of here, it would never be released. */
			if (holding && holding()) return;
			setDown(false);
			if (on_held) on_held();
		});
	}
	std::function<void()> on_held;
	std::function<bool()> holding;   /* held for what it plays, not for its menu */
	std::function<void(int)> on_wheel;   /* up 1, down -1 */
	bool touch = false;
	bool hold_always = false;   /* held for its menu with no cue set */
	QString name;
	QColor colour;   /* invalid: no cue set */
	bool loop = false;   /* a saved loop */

protected:
	void initStyleOption(QStyleOptionToolButton *option) const override {
		QToolButton::initStyleOption(option);
		if (!name.isEmpty()) option->text = option->fontMetrics.elidedText(name, Qt::ElideRight, width() - 8);
	}
	void paintEvent(QPaintEvent *event) override {
		QToolButton::paintEvent(event);
		if (!colour.isValid()) return;
		QPainter painter(this);
		painter.fillRect(QRect(3, height() - 5, width() - 6, 2), colour);
		/* A saved loop: its bar in two, as a loop's ends. */
		if (loop) {
			painter.fillRect(QRect(3, height() - 9, 2, 6), colour);
			painter.fillRect(QRect(width() - 5, height() - 9, 2, 6), colour);
		}
	}
	void mousePressEvent(QMouseEvent *event) override {
		QToolButton::mousePressEvent(event);
		if (touch && (colour.isValid() || hold_always)) m_hold.start();
	}
	void mouseReleaseEvent(QMouseEvent *event) override {
		m_hold.stop();
		QToolButton::mouseReleaseEvent(event);
	}
	void wheelEvent(QWheelEvent *event) override {
		if (!on_wheel || event->angleDelta().y() == 0) return QToolButton::wheelEvent(event);
		on_wheel(event->angleDelta().y() > 0 ? 1 : -1);
		event->accept();
	}

private:
	QTimer m_hold;
};

/*
 * The EQ's row: its name and line, then the knobs -- or, on a touch
 * screen where the row is narrower than all of them side by side, the
 * knobs on a line of their own under the line. On the Fold3's cover
 * screen (317 wide) a deck had 155 and the row asked 173, so the EQ
 * section ran off the screen. There its minimum is the wider of the two
 * lines, so it never holds a deck wide; elsewhere the row is one line
 * and asks all of it, as before -- a player's window kept its width and
 * its shape when its pads came and went.
 */
class eq_row : public QWidget {
public:
	explicit eq_row(QWidget *parent) : QWidget(parent), m_grid(new QGridLayout(this)) {
		m_grid->setSizeConstraint(QLayout::SetNoConstraint);
	}
	void set_parts(QWidget *name, QWidget *line, QWidget *knobs) {
		m_name = name;
		m_line = line;
		m_knobs = knobs;
		if (m_line) m_line->installEventFilter(this);
		place(false);
	}
	QGridLayout *grid() const { return m_grid; }
	void set_may_wrap(bool may) {
		if (may == m_may_wrap) return;
		m_may_wrap = may;
		if (!may && m_wrapped) place(false);
		else if (may && width() < one_line()) place(true);
		updateGeometry();
	}
	QSize minimumSizeHint() const override {
		const QSize laid = QWidget::minimumSizeHint();
		if (!m_may_wrap) return laid;
		const int first = wide(m_name, true) + wide(m_line, true) + (m_name && m_line ? m_grid->horizontalSpacing() : 0);
		return { std::max(first, wide(m_knobs, true)), laid.height() };
	}

protected:
	void resizeEvent(QResizeEvent *event) override {
		QWidget::resizeEvent(event);
		const bool wrap = m_may_wrap && width() < one_line();
		if (wrap != m_wrapped) place(wrap);
	}
	bool eventFilter(QObject *watched, QEvent *event) override {
		if (watched == m_line && (event->type() == QEvent::ShowToParent || event->type() == QEvent::HideToParent)) stretch();
		return QWidget::eventFilter(watched, event);
	}

private:
	static int wide(const QWidget *one, bool least) {
		if (!one || one->isHidden()) return 0;
		/* The line's least is its minimum width; its hint says none. */
		return least ? std::max(one->minimumWidth(), one->minimumSizeHint().width()) : one->sizeHint().width();
	}
	int one_line() const {
		int spaces = 0;
		for (const QWidget *one : { m_name, m_line, m_knobs })
			if (one && !one->isHidden()) ++spaces;
		/* By the least each asks, as the row laid out in one line
		 * measured it: wrapped only where that row could not fit. */
		return wide(m_name, true) + wide(m_line, true) + wide(m_knobs, true) + std::max(0, spaces - 1) * m_grid->horizontalSpacing();
	}
	void place(bool wrap) {
		m_wrapped = wrap;
		for (QWidget *one : { m_name, m_line, m_knobs })
			if (one) m_grid->removeWidget(one);
		if (m_name) m_grid->addWidget(m_name, 0, 0);
		if (m_line) m_grid->addWidget(m_line, 0, 1);
		if (m_knobs) {
			if (wrap) m_grid->addWidget(m_knobs, 1, 0, 1, 2, Qt::AlignHCenter | Qt::AlignVCenter);
			else m_grid->addWidget(m_knobs, 0, 2, Qt::AlignVCenter);
		}
		stretch();
		updateGeometry();
	}
	/* The room goes to the line; with none -- the knobs alone, as a
	 * player shows them unless the line is chosen -- after the knobs,
	 * which stand by their name: the line's empty column put them at the
	 * row's far end, a window's width from "EQ" (2026-12-24, Xvfb). */
	void stretch() {
		const bool line = (m_line && !m_line->isHidden()) || m_wrapped;   /* wrapped, the knobs are centred under it */
		m_grid->setColumnStretch(1, line ? 1 : 0);
		m_grid->setColumnStretch(3, line ? 0 : 1);
	}
	QGridLayout *m_grid;
	QPointer<QWidget> m_name, m_line, m_knobs;
	bool m_wrapped = false;
	bool m_may_wrap = false;
};
}   // namespace

/*
 * The waveform: the source's peaks, read on a thread of their own and
 * filled in left to right as they come; until they do, and for what has
 * no audio to read, a stand-in of bars from the source's name, so the
 * same file always looks the same. The playhead where the position is;
 * a click seeks there.
 */
class snurra_waveform : public snurra_drawn {
public:
	snurra_waveform(const QString &source, QWidget *parent) : snurra_drawn(parent) {
		QRandomGenerator bars(qHash(source));
		for (int i = 0; i < 96; ++i) m_bars << 0.15 + 0.85 * bars.generateDouble();
		/* One height for every waveform (project.md sec 3b): a drawer
		 * opening adds room, it never squeezes or stretches one. */
		setFixedHeight(fontMetrics().height() * 3);
		setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		setCursor(Qt::IBeamCursor);
		connect(&snurra_wave_style::shared(), &snurra_wave_style::changed, this, [this] {
			++m_style;
			update();
		});
	}

	/* Columns [first, first + values) of `columns`, as they are read. */
	void set_peaks(int columns, int first, const std::vector<snurra_peak> &values) {
		if (int(m_peaks.size()) != columns) {
			snurra_peak unread;
			unread.all = -1;
			m_peaks.assign(size_t(columns), unread);
		}
		for (size_t i = 0; i < values.size() && first + int(i) < columns; ++i) {
			m_peaks[size_t(first) + i] = values[i];
			m_loudest = qMax(m_loudest, values[i].all);
		}
		m_drawn_size = QSize();   /* drawn again */
		update();
	}

	/* How much of it has been read, of what there is to read. */
	double read_share() const {
		if (m_peaks.empty()) return 0;
		const size_t end = std::max<size_t>(1, size_t(std::lround(double(m_peaks.size()) * std::clamp(m_share, 0.0, 1.0))));
		size_t read = 0;
		for (size_t i = 0; i < end && i < m_peaks.size(); ++i) read += m_peaks[i].all >= 0;
		return double(read) / double(end);
	}

	/* The bar along its foot: `share` done of what is being made ready, or
	 * one that goes to and fro where that is -1; none without a word of
	 * what. */
	void set_loading(const QString &doing, double share) {
		const bool going = !doing.isEmpty() && share < 0;
		if (doing == m_loading && share == m_loading_share && !going) return;
		if (doing != m_loading) setAccessibleDescription(doing);
		m_loading = doing;
		m_loading_share = share;
		update();
	}

	/* Of all that was read, the share this is: the rest is past its end. */
	void set_share(double share) {
		if (share == m_share) return;
		m_share = share;
		m_drawn_size = QSize();
		update();
	}

	void set_fraction(double fraction) {
		if (qAbs(px(fraction) - px(m_fraction)) < 0.5) return;   /* no repaint for no pixel */
		m_fraction = fraction;
		update();
	}

	std::function<void(double)> on_seek;

	/* The beat grid, as fractions of the track: a tick a beat along the
	 * top, a longer one each fourth -- where a jump of bars lands. */
	/* Said across the waveform, in place of the bars, when there is
	 * nothing to draw and a reason why: what could not be played. */
	void set_message(const QString &message) {
		m_message = message;
		setToolTip(message);
		update();
	}

	/* The cue point, a fraction of the track; negative for none: a mark
	 * down from the top, a DJ's cue triangle. */
	/* Where chapters begin, as fractions of the track, with their names:
	 * a mix's tracks, each to where the next begins -- a line between two,
	 * every other one tinted, its name where it fits, and all of it under
	 * the pointer (the holder, 2026-12-16: "mark mixes with tracklists in
	 * all the waveforms views where a tune starts and ends and a tiny text
	 * if it fits, or mouseover"). `seconds`: the whole, for the times. */
	void set_chapters(const QList<double> &starts, const QStringList &names, double seconds) {
		m_chapter_starts = starts;
		m_chapter_names = names;
		m_seconds = seconds;
		setProperty("chapters", int(starts.size()));
		update();
	}
	/* The chapter at `x`, said: "3. Name, 12:34 to 17:20"; empty for none. */
	QString chapter_said(int x) const {
		const double at = width() > 0 ? at_x(x) : 0;
		for (int i = int(m_chapter_starts.size()) - 1; i >= 0; --i) {
			if (at < m_chapter_starts[i]) continue;
			const double to = i + 1 < m_chapter_starts.size() ? m_chapter_starts[i + 1] : 1.0;
			return snurra_chapter_said(i, m_chapter_names.value(i), m_chapter_starts[i] * m_seconds, to * m_seconds);
		}
		return QString();
	}

	void set_cue(double fraction) {
		m_cue_at = fraction;
		update();
	}

	/* Hot cues, as fractions of the track, -1 for none: a numbered flag
	 * each, as Traktor's. */
	void set_hot_cues(const QList<double> &at, const QList<QRgb> &colours) {
		m_hot_at = at;
		m_hot_colours = colours;
		update();
	}

	/* A loop, as fractions of the track: a band; from == to past 0, a
	 * loop's in alone; (0, 0) none. */
	void set_loop(double from, double to) {
		m_loop_from = from;
		m_loop_to = to;
		update();
	}

	void set_beats(double first, double period) {
		m_beat_first = first;
		m_beat_period = period;
		update();
	}

	/*
	 * The envelope, as fractions of the track (x) and gains (y), drawn
	 * over the waveform whenever it has points. Editing, a press near a
	 * point takes it and anywhere else adds one; dragging moves it between
	 * its neighbours, and dragged out of the waveform it goes -- Audacity's
	 * envelope tool. Each change ends with on_envelope.
	 */
	void set_envelope(const QList<QPointF> &points) {
		m_envelope = points;
		update();
	}
	void set_editing(bool editing) {
		m_editing = editing;
		setCursor(editing ? Qt::CrossCursor : Qt::IBeamCursor);
		update();
	}
	std::function<void(const QList<QPointF> &)> on_envelope;
	/*
	 * A curve of the lane's automation shown over it, and edited in place
	 * of the envelope while editing (sec 3b, "Automation"): `kind` a
	 * curve of tile_state.h's, -1 none; its points as the envelope's, a
	 * fraction of the track across and 0 to 1 up, `neutral` the height
	 * where it changes nothing -- drawn there where it has no points.
	 * Each change ends with on_curve.
	 */
	void set_curve(int kind, const QList<QPointF> &points, double neutral, bool steps) {
		m_curve_kind = kind;
		m_curve = kind >= 0 ? points : QList<QPointF>();
		m_curve_neutral = neutral;
		m_curve_steps = steps;
		update();
	}
	int curve_kind() const { return m_curve_kind; }
	std::function<void(int kind, const QList<QPointF> &)> on_curve;
	/* What a press edits: the curve shown, else the envelope. */
	QList<QPointF> &edited() { return m_curve_kind >= 0 ? m_curve : m_envelope; }
	/* A point's place moved onto the snap's grid (sec 3b, "Automation"):
	 * a fraction of the track in, one out. None, where its window has no
	 * grid -- Shift held, as a lane's move, places it freely. */
	std::function<double(double fraction)> snap_x;
	QPointF snapped(QPointF point, Qt::KeyboardModifiers held) const {
		if (snap_x && !(held & Qt::ShiftModifier)) point.setX(qBound(0.0, snap_x(point.x()), 1.0));
		return point;
	}
	/* The pencil (sec 3b, "Automation"): a press and a drag draw through
	 * as many points as the way goes, replacing those under it, thinned
	 * to what the line needs when let go. */
	void set_pencil(bool on) {
		m_pencil = on;
		if (!on && m_drawing) m_drawing = false;
	}
	bool pencil() const { return m_pencil; }
	void set_pencil_shape(int shape) { m_pencil_shape = shape; }
	int pencil_shape() const { return m_pencil_shape; }
	/* The snap's step as a fraction of the track; 0, none. */
	std::function<double()> grid_step;
	/* How long a shape's upright edge takes, as a fraction of the track:
	 * within one sample it would click. */
	std::function<double()> shape_edge;
	/* How near a press takes a point: a finger's half press for a finger. */
	static double grab() { return qtkit_finger() ? snurra_tile::TOUCH / 2.0 : GRAB; }

	/*
	 * Fades by hand (the holder, 2026-12-23: "No way to do envelopes and
	 * crossfades"; the "~" toggle beside the time was all there was, and
	 * not seen): a handle at each top corner, as an audio editor's clip
	 * has, pulled in to fade in from silence or out to it -- the envelope's
	 * own points, so heard, kept and handed over as it is. Where the
	 * envelope begins at silence and rises to full, that is its fade in,
	 * and the handle stands where it is full.
	 */
	void set_handles(bool shown) {
		if (shown == m_handles) return;
		m_handles = shown;
		setMouseTracking(shown);
		update();
	}
	std::function<void(bool in, double fraction, bool done)> on_fade;
	/*
	 * The other half of a crossfade between lanes (sec 3b, "Fades and
	 * crossfades by hand"): where this track's fall under another lane's
	 * fade in ends, a fraction of the track, -1 none -- a handle of its
	 * own there, pulled along to fall over longer or shorter than the fade
	 * in does: the track at the fraction under the pointer.
	 */
	void set_cross_end(double end) {
		if (end == m_cross_end) return;
		m_cross_end = end;
		update();
	}
	double cross_end() const { return m_cross_end; }
	std::function<void(double fraction, bool done)> on_cross;
	/* The fade in's length, or the fade out's, as a fraction of the track. */
	/* Of what is shown: from a start trimmed, the fade in is from there. */
	double fade_of(bool in) const {
		if (m_envelope.isEmpty()) return 0;
		if (in) {
			if (m_envelope.first().x() > m_start + 1e-6 || m_envelope.first().y() > 0.01) return 0;
			for (const QPointF &point : m_envelope)
				if (point.y() >= 0.99) return std::max(0.0, (point.x() - m_start) / std::max(1e-9, 1.0 - m_start));
			return 0;
		}
		if (m_envelope.last().x() < 1 - 1e-6 || m_envelope.last().y() > 0.01) return 0;
		for (int i = int(m_envelope.size()) - 1; i >= 0; --i)
			if (m_envelope.at(i).y() >= 0.99) return std::max(0.0, (1 - m_envelope.at(i).x()) / std::max(1e-9, 1.0 - m_start));
		return 0;
	}

	/* Said small at the top left -- the right, where its name is said:
	 * where its lane begins, when late. */
	void set_note(const QString &note) {
		if (note == m_note) return;
		m_note = note;
		update();
	}

	/* A drag with Ctrl: the lane moved, by so many pixels on the screen. */
	std::function<void(double pixels, bool done, bool snap)> on_shift;
	/*
	 * Where it is shown from, a fraction of the track: a start trimmed
	 * (sec 3b, "Trimmed"), the waveform and every mark on it from there to
	 * its end -- as an end trimmed is the share of what was read. What it is
	 * told is in fractions of the whole track still; what it says of its
	 * fades and handles is of what is shown.
	 */
	void set_start(double start) {
		start = qBound(0.0, start, 0.999);
		if (start == m_start) return;
		m_start = start;
		m_drawn_size = QSize();
		update();
	}
	double start() const { return m_start; }
	/* Across it, where fraction `f` of the track is; and back. */
	double px(double f) const { return (f - m_start) / std::max(1e-9, 1.0 - m_start) * width(); }
	double at_x(double x) const { return m_start + qBound(0.0, x / qMax(1, width()), 1.0) * (1.0 - m_start); }
	/*
	 * Trims by hand (sec 3b): a handle at each lower corner, as an audio
	 * editor's clip has its fades' at the top and its edges' at the foot,
	 * pulled in to start the track later or end it sooner, and out again.
	 * So many pixels on the screen from where it was pressed -- the track
	 * is laid out again under the pointer as it goes -- with Shift held
	 * snapping the other way, as a lane's move does.
	 */
	std::function<void(bool start, double pixels, bool done, bool snap)> on_trim;
	/*
	 * A time range chosen on the lanes (sec 3b): Shift and a drag, as
	 * Audacity's shift-click extends a selection -- where on the screen it
	 * was pressed and where the pointer is now, and whether let go.
	 */
	std::function<void(double from_x, double to_x, bool done)> on_range;
	/* Its lane's height dragged at its lower edge (sec 3b): so many pixels
	 * down the screen from where it was pressed. */
	std::function<void(double pixels, bool done)> on_height;
	/* Where its lower edge is pressed to size the lane: a few pixels, a
	 * finger's more, between the trims' corners. */
	bool on_lower_edge(const QPointF &at) const {
		if (!on_height || m_editing) return false;
		const int band = qtkit_finger() ? 10 : 3;
		const double corner = handle_side() + 4;
		return at.y() >= height() - band && at.x() > corner && at.x() < width() - corner;
	}
	/* Pressed and moved, the tile itself dragged (the holder, 2026-11-21:
	 * "we move/drag/drop tiles by dragging the waveform tile itself"):
	 * where the pointer is, and whether it was let go. Set, a click seeks
	 * when let go rather than when pressed, so a drag seeks nothing. */
	std::function<void(const QPoint &global, bool done)> on_drag;
	/* Said small in the top left corner, where the tile has no title of
	 * its own: which track this is. */
	void set_name(const QString &name) {
		if (name == m_name) return;
		m_name = name;
		update();
	}
	void set_silenced(bool silenced) {
		m_silenced = silenced;
		update();
	}

	/* A train's crossfade, as fractions of the track: the fade in from
	 * its start, the fade out to its end; 0 for none. */
	void set_crossfade(double in, double out) {
		if (qAbs(in - m_fade_in) * width() < 0.5 && qAbs(out - m_fade_out) * width() < 0.5
		    && (in > 0) == (m_fade_in > 0) && (out > 0) == (m_fade_out > 0))
			return;   /* no repaint for no pixel */
		m_fade_in = in;
		m_fade_out = out;
		update();
	}

protected:
	bool event(QEvent *event) override {
		if (event->type() == QEvent::ToolTip && !m_chapter_starts.isEmpty() && m_message.isEmpty()) {
			const QHelpEvent *asked = static_cast<QHelpEvent *>(event);
			const QString said = chapter_said(asked->pos().x());
			/* Gone as the pointer leaves that track. */
			if (said.isEmpty()) QToolTip::hideText();
			else snurra_hint(asked->globalPos(), said, this);
			return true;
		}
		if (event->type() == QEvent::ToolTip && !m_loading.isEmpty() && m_message.isEmpty()) {
			const QHelpEvent *asked = static_cast<QHelpEvent *>(event);
			QToolTip::showText(asked->globalPos(), m_loading_share < 0 ? m_loading + QStringLiteral("...") : QStringLiteral("%1: %2 %").arg(m_loading).arg(int(m_loading_share * 100)), this);
			return true;
		}
		return QWidget::event(event);
	}
	void paintEvent(QPaintEvent *event) override {
		paint_waveform();
		paint_beats();
		paint_crossfade();
		/* Its lane silenced: the waveform under a veil of the window's
		 * colour, its name, its marks and its handles clear over it. */
		if (m_silenced) {
			QPainter painter(this);
			QColor veil = palette().color(QPalette::Window);
			veil.setAlpha(170);
			painter.fillRect(rect(), veil);
		}
		/* The name and the note under the envelope and its handles: drawn
		 * over them, the name's box hid half the fade in's handle, and the
		 * note ran under the fade out's (2026-12-24, Xvfb). */
		if (!m_name.isEmpty() || !m_note.isEmpty()) {
			QPainter painter(this);
			QFont small = font();
			snurra_scale_font(small, 0.85);
			painter.setFont(small);
			const QFontMetrics metrics(small);
			QColor under = palette().color(QPalette::Window);
			under.setAlpha(170);
			painter.setPen(palette().color(QPalette::WindowText));
			/* Past the fade in's handle where it stands at the start, and
			 * short of the fade out's at the end. */
			const int from = m_handles ? HANDLE + 2 : 2;
			const int to = width() - (m_handles ? HANDLE + 3 : 2);
			/* The note (a lane's start, "+0:12.0") on a box as the name
			 * is: white on the bright waveform it was hard to read. At the
			 * right where the name has the left. */
			const int note_wide = m_note.isEmpty() ? 0 : metrics.horizontalAdvance(m_note) + 6;
			if (!m_note.isEmpty()) {
				const QRect box(m_name.isEmpty() ? from : to - note_wide, 1, note_wide, metrics.height());
				painter.fillRect(box, under);
				painter.drawText(box, Qt::AlignCenter, m_note);
				setProperty("note_box", box);
			}
			if (!m_name.isEmpty()) {
				const int room = to - from - 6 - (note_wide > 0 ? note_wide + 4 : 0);
				const QString said = metrics.elidedText(m_name, Qt::ElideMiddle, std::max(0, room));
				if (!said.isEmpty()) {
					const QRect box(from, 1, metrics.horizontalAdvance(said) + 6, metrics.height());
					painter.fillRect(box, under);
					painter.drawText(box.adjusted(3, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, said);
					setProperty("name_box", box);
				}
			}
		}
		paint_envelope();
		if (!m_loading.isEmpty()) {
			QPainter painter(this);
			snurra_paint_loading(painter, rect(), m_loading_share, palette());
		}
		if (!m_chapter_starts.isEmpty()) {
			QPainter painter(this);
			const QColor text = palette().color(QPalette::Text);
			QColor tint = text, edge = text, under = palette().color(QPalette::Base);
			tint.setAlphaF(0.07f);
			edge.setAlphaF(0.6f);
			under.setAlphaF(0.65f);
			QFont small = font();
			snurra_scale_font(small, 0.7);
			painter.setFont(small);
			const QFontMetrics metrics(small);
			for (int i = 0; i < m_chapter_starts.size(); ++i) {
				const int x = int(px(m_chapter_starts[i]));
				const int to = i + 1 < m_chapter_starts.size() ? int(px(m_chapter_starts[i + 1])) : width();
				if (to <= 0) continue;   /* before the start shown */
				if (i % 2) painter.fillRect(x, 0, to - x, height(), tint);
				if (x > 0) painter.fillRect(x, 0, 1, height(), edge);
				/* Four letters and the dots at the least, or it says nothing. */
				const QString name = m_chapter_names.value(i);
				if (name.isEmpty() || to - x - 4 < std::min(metrics.horizontalAdvance(name), metrics.horizontalAdvance(QStringLiteral("MMMM...")))) continue;
				const QString said = metrics.elidedText(name, Qt::ElideRight, to - x - 4);
				const QRect box(x + 2, height() - metrics.height(), metrics.horizontalAdvance(said) + 1, metrics.height());
				painter.fillRect(box, under);
				painter.setPen(text);
				painter.drawText(box, Qt::AlignLeft | Qt::AlignVCenter, said);
			}
		}
		if (m_loop_to > m_loop_from) {
			QPainter painter(this);
			QColor band(0x40, 0xc0, 0x60);
			band.setAlpha(70);
			painter.fillRect(QRectF(px(m_loop_from), 0, px(m_loop_to) - px(m_loop_from), height()), band);
		} else if (m_loop_from > 0 && m_loop_from == m_loop_to) {
			/* A loop's in, marked by hand: its edge alone. */
			QPainter painter(this);
			painter.setPen(QPen(snurra_mark_on(QColor(0x40, 0xc0, 0x60), palette().color(QPalette::Window)), 2));
			painter.drawLine(QPointF(px(m_loop_from), 0), QPointF(px(m_loop_from), height()));
		}
		for (int i = 0; i < m_hot_at.size(); ++i) {
			if (m_hot_at[i] < 0) continue;
			QPainter painter(this);
			const double x = px(m_hot_at[i]);
			/* Its own colour where it stands off the ground, its number in
			 * black or white, whichever reads on it: white on the default
			 * blue was 2.8 to 1. */
			const QColor flag = snurra_mark_on(QColor::fromRgb(m_hot_colours.value(i, snurra_tile::HOT_CUE_COLOUR)), palette().color(QPalette::Window));
			painter.setPen(QPen(flag, 1));
			painter.drawLine(QPointF(x, 0), QPointF(x, height()));
			QFont small = painter.font();
			snurra_scale_font(small, 0.75);
			painter.setFont(small);
			const QString number = QString::number(i + 1);
			const QRectF box(x, height() - QFontMetricsF(small).height(), QFontMetricsF(small).horizontalAdvance(number) + 4,
			                 QFontMetricsF(small).height());
			painter.fillRect(box, flag);
			painter.setPen(snurra_ink_on(flag));
			painter.drawText(box, Qt::AlignCenter, number);
		}
		if (m_cue_at >= 0) {
			QPainter painter(this);
			painter.setRenderHint(QPainter::Antialiasing);
			const double x = px(m_cue_at);
			const double size = qMax(4.0, height() / 6.0);
			painter.setPen(Qt::NoPen);
			painter.setBrush(snurra_mark_on(QColor(0xf0, 0xa0, 0x30), palette().color(QPalette::Window)));
			painter.drawPolygon(QPolygonF{ QPointF(x - size, 0), QPointF(x + size, 0), QPointF(x, size * 1.4) });
		}
		(void)event;
	}

	void paint_beats() {
		if (m_beat_period <= 0 || px(m_beat_period) - px(0) < 3) return;   /* too dense to see */
		QPainter painter(this);
		painter.setPen(palette().color(QPalette::Text));
		int k = 0;
		for (double at = m_beat_first; at < 1; at += m_beat_period, ++k) {
			if (at < m_start) continue;   /* before the start shown, its bars counted still */
			const int x = int(px(at));
			painter.drawLine(x, 0, x, k % 4 ? 2 : 5);
		}
	}

	QPointF to_widget(const QPointF &point) const {
		return QPointF(px(point.x()), (1 - point.y()) * (height() - 1));
	}

	QPointF from_widget(const QPointF &at) const {
		return QPointF(at_x(at.x()), qBound(0.0, 1 - at.y() / qMax(1, height() - 1), 1.0));
	}

	static constexpr int HANDLE = 7;   /* a fade handle's side, and its reach */
	/* A handle's side, and how far from it a press takes it: for a finger
	 * (qtkit_finger) twice the side and half a finger's press around it --
	 * a 7 px square at a 7 px reach is under a fingertip's miss. */
	static int handle_side() { return qtkit_finger() ? HANDLE * 2 : HANDLE; }
	static int handle_reach() { return qtkit_finger() ? snurra_tile::TOUCH / 2 : HANDLE; }
	QPointF handle_at(bool in) const {
		const double side = handle_side();
		const double x = in ? fade_of(true) * width() : (1 - fade_of(false)) * width();
		return QPointF(qBound(side / 2.0, x, width() - side / 2.0), side / 2.0 + 1);
	}
public:
	/* Where a press takes the end's trim handle: empty where none shows. */
	QRectF end_trim_reach() const {
		if (!m_handles || m_editing || !on_trim) return {};
		const double reach = handle_reach() + handle_side() / 2.0;
		return QRectF(trim_at(false) - QPointF(reach, reach), QSizeF(2 * reach, 2 * reach));
	}
protected:
	/* The crossfade's other half's, at the top where its fall ends. */
	QPointF cross_at() const {
		const double side = handle_side();
		return QPointF(qBound(side / 2.0, px(m_cross_end), width() - side / 2.0), side / 2.0 + 1);
	}
	/* A trim's handle, at its lower corner: the start's at the left. */
	QPointF trim_at(bool start) const {
		const double side = handle_side();
		return QPointF(start ? side / 2.0 : width() - side / 2.0, height() - side / 2.0 - 1);
	}
	void paint_handles(QPainter &painter) {
		if (!m_handles || m_editing) return;
		painter.save();
		const double side = handle_side();
		painter.setPen(palette().color(QPalette::Base));
		painter.setBrush(palette().color(QPalette::Link));
		for (bool in : { true, false }) painter.drawRect(QRectF(handle_at(in) - QPointF(side / 2.0, side / 2.0), QSizeF(side, side)));
		/* The crossfade's other half's: a diamond, apart from the squares
		 * of the track's own fades. */
		if (m_cross_end >= m_start && on_cross) {
			const QPointF at = cross_at();
			const double r = side * 0.75;
			painter.drawPolygon(QPolygonF({ at + QPointF(0, -r), at + QPointF(r, 0), at + QPointF(0, r), at + QPointF(-r, 0) }));
		}
		/* The trims' as brackets at the foot, the track's edges: in the
		 * text's colour, apart from the fades' squares. */
		if (on_trim) {
			painter.setBrush(palette().color(QPalette::WindowText));
			for (bool start : { true, false }) {
				const QPointF at = trim_at(start);
				const double x = start ? at.x() - side / 2.0 : at.x() + side / 2.0, inward = start ? side : -side;
				painter.drawPolygon(QPolygonF({ QPointF(x, at.y() - side / 2.0), QPointF(x, at.y() + side / 2.0), QPointF(x + inward, at.y() + side / 2.0) }));
			}
		}
		painter.restore();
	}
	/* The handle under `at`: 1 the fade in's, 2 the fade out's, 3 the
	 * start's trim, 4 the end's, 5 the crossfade's other half's; 0 none.
	 * The nearest, where reaches meet. */
	int handle_under(const QPointF &at) const {
		if (!m_handles || m_editing) return 0;
		int found = 0;
		double nearest = handle_reach() + 0.5;
		for (int which = 1; which <= 5; ++which) {
			if (which == 5 ? (m_cross_end < m_start || !on_cross) : which > 2 && !on_trim) continue;
			const QPointF place = which == 5 ? cross_at() : which <= 2 ? handle_at(which == 1) : trim_at(which == 3);
			const double far = QLineF(place, at).length();
			if (far < nearest) {
				nearest = far;
				found = which;
			}
		}
		return found;
	}

	/* The automation's curve shown, amber over the waveform, its points
	 * boxed while it is edited; flat at its neutral where it has none. */
	void paint_curve(QPainter &painter) {
		if (m_curve_kind < 0) return;
		const QColor amber = snurra_mark_on(QColor(255, 150, 0), palette().color(QPalette::Window), 3.0);
		QPen pen(amber);
		pen.setWidthF(1.5);
		painter.setPen(pen);
		QPolygonF line;
		if (m_curve.isEmpty()) {
			line << to_widget(QPointF(0, m_curve_neutral)) << to_widget(QPointF(1, m_curve_neutral));
		} else if (m_curve_steps) {
			/* A switch: as without it until its first point -- thrown
			 * there, not before -- level until the next, then straight up
			 * or down to it. */
			line << to_widget(QPointF(0, m_curve_neutral));
			for (const QPointF &point : m_curve) {
				line << to_widget(QPointF(point.x(), line.isEmpty() ? point.y() : from_widget(line.last()).y()));
				line << to_widget(point);
			}
			line << to_widget(QPointF(1, m_curve.last().y()));
		} else {
			line << to_widget(QPointF(0, m_curve.first().y()));
			for (const QPointF &point : m_curve) line << to_widget(point);
			line << to_widget(QPointF(1, m_curve.last().y()));
		}
		painter.setBrush(Qt::NoBrush);
		painter.drawPolyline(line);
		if (!m_editing) return;
		painter.setBrush(amber);
		const double side = qtkit_finger() ? 10 : 6;
		for (const QPointF &point : m_curve) painter.drawRect(QRectF(to_widget(point) - QPointF(side / 2, side / 2), QSizeF(side, side)));
	}

	void paint_envelope() {
		if (m_curve_kind >= 0) {
			/* The curve is what is edited: the envelope shown under it, as
			 * a line alone. */
			QPainter painter(this);
			painter.setRenderHint(QPainter::Antialiasing);
			if (!m_envelope.isEmpty()) {
				QPen pen(palette().color(QPalette::Link));
				pen.setWidthF(1);
				painter.setPen(pen);
				QPolygonF line;
				line << to_widget(QPointF(0, m_envelope.first().y()));
				for (const QPointF &point : m_envelope) line << to_widget(point);
				line << to_widget(QPointF(1, m_envelope.last().y()));
				painter.drawPolyline(line);
			}
			paint_handles(painter);
			paint_curve(painter);
			return;
		}
		if (m_envelope.isEmpty() && !m_editing) {
			if (m_handles) {
				QPainter painter(this);
				painter.setRenderHint(QPainter::Antialiasing);
				paint_handles(painter);
			}
			return;
		}
		QPainter painter(this);
		painter.setRenderHint(QPainter::Antialiasing);
		QPen pen(palette().color(QPalette::Link));
		pen.setWidthF(1.5);
		painter.setPen(pen);
		QPolygonF line;
		if (m_envelope.isEmpty()) {
			line << to_widget(QPointF(0, 1)) << to_widget(QPointF(1, 1));
		} else {
			line << to_widget(QPointF(0, m_envelope.first().y()));
			for (const QPointF &point : m_envelope) line << to_widget(point);
			line << to_widget(QPointF(1, m_envelope.last().y()));
		}
		painter.drawPolyline(line);
		paint_handles(painter);
		if (!m_editing) return;
		painter.setBrush(palette().color(QPalette::Link));
		for (const QPointF &point : m_envelope) painter.drawRect(QRectF(to_widget(point) - QPointF(3, 3), QSizeF(6, 6)));
	}

	/*
	 * The crossfade as the deck plays it (project.md sec 3b): a quarter
	 * circle, sin rising over the fade in and cos falling over the fade
	 * out -- equal power -- with what it takes away shaded above it.
	 */
	void paint_crossfade() {
		if (m_fade_in <= 0 && m_fade_out <= 0) return;
		QPainter painter(this);
		painter.setRenderHint(QPainter::Antialiasing);
		QColor shade = palette().color(QPalette::Window);
		shade.setAlpha(140);
		QPen pen(palette().color(QPalette::Link));
		pen.setWidthF(1.5);
		auto curve = [&](double from, double to, bool rising) {
			constexpr int STEPS = 32;
			QPolygonF line;
			for (int i = 0; i <= STEPS; ++i) {
				const double t = double(i) / STEPS;
				const double gain = rising ? std::sin(t * M_PI_2) : std::cos(t * M_PI_2);
				/* Of what is shown, as the train counts it. */
				line << QPointF((from + (to - from) * t) * width(), (1 - gain) * (height() - 1));
			}
			QPolygonF above = line;
			above << QPointF(to * width(), 0) << QPointF(from * width(), 0);
			painter.setPen(Qt::NoPen);
			painter.setBrush(shade);
			painter.drawPolygon(above);
			painter.setPen(pen);
			painter.setBrush(Qt::NoBrush);
			painter.drawPolyline(line);
		};
		if (m_fade_in > 0) curve(0, qMin(1.0, m_fade_in), true);
		if (m_fade_out > 0) curve(qMax(0.0, 1 - m_fade_out), 1, false);
	}

	void paint_waveform() {
		QPainter painter(this);
		const int h = height();
		if (!m_message.isEmpty()) {
			/* Quieter than the words about it, and still read: Fusion's
			 * placeholder is half the text's strength. */
			painter.setPen(snurra_mark_on(palette().color(QPalette::PlaceholderText), palette().color(QPalette::Window), 4.5));
			painter.drawText(rect().adjusted(4, 0, -4, 0), Qt::AlignCenter | Qt::TextWordWrap, m_message);
			return;
		}
		const QColor played = palette().color(QPalette::Highlight);
		/* What is to come: two fifths of the way from the ground to the
		 * text, so it stands off the ground in any palette. Mid did only
		 * in snurra's own dark one; a host's -- hydra's, qtkit's -- makes
		 * Mid darker than its window, and the waveform all but vanished. */
		const QColor ground = palette().color(QPalette::Window);
		const QColor text = palette().color(QPalette::WindowText);
		/* At 3 to 1 at least, WCAG's for a mark: two fifths was 2.8 on
		 * Fusion's light grey. */
		const QColor ahead = snurra_mark_on(QColor((3 * ground.red() + 2 * text.red()) / 5, (3 * ground.green() + 2 * text.green()) / 5,
		                                           (3 * ground.blue() + 2 * text.blue()) / 5),
		                                    ground);
		if (!m_peaks.empty()) {
			/* The waveform as drawn whole (draw_whole), played up to the
			 * playhead and to come after it. */
			if (m_drawn_size != size() || m_drawn_style != m_style || m_drawn_palette != palette()) draw_whole();
			const int at = std::clamp(int(px(m_fraction)), 0, width());
			painter.drawImage(QRect(0, 0, at, h), m_played_drawn, QRect(0, 0, at, h));
			painter.drawImage(QRect(at, 0, width() - at, h), m_ahead_drawn, QRect(at, 0, width() - at, h));
			if (m_window_to > m_window_from) {
				/* What the lane above shows, as Traktor's stripe boxes it. */
				const double left = std::max(0.0, px(m_window_from));
				const double right = std::min(double(width()), px(m_window_to));
				QColor edge = palette().color(QPalette::Text);
				QColor inside = edge;
				edge.setAlphaF(0.7f);
				inside.setAlphaF(0.12f);
				painter.fillRect(QRectF(left, 0, std::max(1.0, right - left), h), inside);
				painter.setPen(edge);
				painter.setBrush(Qt::NoBrush);
				painter.drawRect(QRectF(left + 0.5, 0.5, std::max(1.0, right - left - 1), h - 1));
			}
			painter.setPen(palette().color(QPalette::Text));
			painter.drawLine(at, 0, at, h);
			return;
		}
		const double step = double(width()) / m_bars.size();
		for (int i = 0; i < m_bars.size(); ++i) {
			const double x = i * step;
			const double bar = m_bars.at(i) * (h - 2);
			painter.fillRect(QRectF(x, (h - bar) / 2, qMax(1.0, step - 1), bar),
			                 (i + 0.5) / m_bars.size() <= m_fraction ? played : ahead);
		}
		painter.setPen(palette().color(QPalette::Text));
		const int at = int(px(m_fraction));
		painter.drawLine(at, 0, at, h);
	}

	void mousePressEvent(QMouseEvent *event) override {
		if (event->button() == Qt::LeftButton && on_fade && !(event->modifiers() & Qt::ControlModifier))
			if (const int handle = handle_under(event->position())) {
				if (handle == 5) {
					m_crossing = true;
					m_fade_moved = false;
					m_fade_press = event->position();
					return;
				}
				if (handle > 2) {
					m_trimming = handle - 2;
					m_fade_moved = false;
					m_fade_press = event->position();
					m_trim_x = event->globalPosition().x();
					return;
				}
				m_fading = handle;
				m_fade_moved = false;
				m_fade_press = event->position();
				return;
			}
		/* Its lower edge: the lane's height. */
		if (event->button() == Qt::LeftButton && on_lower_edge(event->position()) && !(event->modifiers() & Qt::ControlModifier)) {
			m_sizing = true;
			m_size_y = event->globalPosition().y();
			return;
		}
		/* Shift and a drag: a time range, not the track moved. */
		if (!m_editing && on_range && event->button() == Qt::LeftButton && (event->modifiers() & Qt::ShiftModifier)
		    && !(event->modifiers() & Qt::ControlModifier)) {
			m_ranging = true;
			m_range_x = event->globalPosition().x();
			on_range(m_range_x, m_range_x, false);
			return;
		}
		if (!m_editing && on_shift && event->button() == Qt::LeftButton && (event->modifiers() & Qt::ControlModifier)) {
			m_shifting = true;
			/* On the screen, not on the waveform: the lane is laid out
			 * again as it is dragged, its waveform moving under the
			 * pointer, and a distance on it would shrink as it went. */
			m_shift_x = event->globalPosition().x();
			return;
		}
		if (!m_editing) {
			if (event->button() != Qt::LeftButton) return;
			if (on_drag) {
				m_pressed = true;
				m_moving = false;
				m_press_at = event->position();
				return;
			}
			if (on_seek && width() > 0) on_seek(at_x(event->position().x()));
			return;
		}
		if (event->button() != Qt::LeftButton) return;
		const QPointF at = event->position();
		m_grabbed = -1;
		QList<QPointF> &points = edited();
		if (m_pencil) {
			m_drawing = true;
			m_draw_base = points;
			m_drawn.clear();
			m_shape_from = snapped(from_widget(at), event->modifiers());
			add_drawn(m_shape_from);
			draw_through();
			return;
		}
		double nearest = grab() + 0.5;
		for (int i = 0; i < points.size(); ++i)
			if (const double far = QLineF(to_widget(points.at(i)), at).length(); far < nearest) {
				nearest = far;
				m_grabbed = i;
			}
		if (m_grabbed < 0) {
			const QPointF point = snapped(from_widget(at), event->modifiers());
			m_grabbed = 0;
			while (m_grabbed < points.size() && points.at(m_grabbed).x() <= point.x()) ++m_grabbed;
			points.insert(m_grabbed, point);
		}
		update();
	}

	void mouseMoveEvent(QMouseEvent *event) override {
		if (m_sizing) {
			on_height(event->globalPosition().y() - m_size_y, false);
			return;
		}
		if (m_crossing) {
			if (!m_fade_moved && (event->position() - m_fade_press).manhattanLength() < QApplication::startDragDistance()) return;
			m_fade_moved = true;
			on_cross(at_x(event->position().x()), false);
			return;
		}
		if (m_trimming) {
			if (!m_fade_moved && (event->position() - m_fade_press).manhattanLength() < QApplication::startDragDistance()) return;
			m_fade_moved = true;
			on_trim(m_trimming == 1, event->globalPosition().x() - m_trim_x, false, !(event->modifiers() & Qt::ShiftModifier));
			return;
		}
		if (m_ranging) {
			on_range(m_range_x, event->globalPosition().x(), false);
			return;
		}
		if (m_fading) {
			/* A fade once it moves; till then maybe a click, to seek. */
			if (!m_fade_moved && (event->position() - m_fade_press).manhattanLength() < QApplication::startDragDistance()) return;
			m_fade_moved = true;
			on_fade(m_fading == 1, fade_fraction(event->position()), false);
			return;
		}
		if (!(event->buttons() & Qt::LeftButton) && m_handles) {
			/* Said by the pointer, where nothing else says it. */
			setCursor(handle_under(event->position()) ? Qt::SizeHorCursor
			          : on_lower_edge(event->position()) ? Qt::SizeVerCursor
			          : m_editing                        ? Qt::CrossCursor
			                                             : Qt::IBeamCursor);
			if (!m_pressed && !m_shifting) return;
		}
		if (m_pressed) {
			/* A drag and drop swallows the release: the button is up. */
			if (!(event->buttons() & Qt::LeftButton)) {
				m_pressed = m_moving = false;
				setCursor(Qt::IBeamCursor);
				return;
			}
			if (!m_moving && (event->position() - m_press_at).manhattanLength() >= QApplication::startDragDistance()) {
				m_moving = true;
				setCursor(Qt::ClosedHandCursor);
			}
			if (m_moving && on_drag) on_drag(event->globalPosition().toPoint(), false);
			return;
		}
		if (m_shifting) {
			on_shift(event->globalPosition().x() - m_shift_x, false,
			         !(event->modifiers() & Qt::ShiftModifier));
			return;
		}
		if (m_drawing) {
			const QPointF point = snapped(from_widget(event->position()), event->modifiers());
			if (m_pencil_shape == snurra_tile::PENCIL_HAND) add_drawn(point);
			else m_drawn = shaped(m_shape_from, point);
			draw_through();
			return;
		}
		QList<QPointF> &points = edited();
		if (!m_editing || m_grabbed < 0 || m_grabbed >= points.size()) return;
		const QPointF at = event->position();
		/* Out of the waveform by more than a grab's reach: it goes, shown
		 * gone, and comes back if dragged in again before the release. */
		m_outside = !rect().adjusted(-GRAB * 3, -GRAB * 3, GRAB * 3, GRAB * 3).contains(at.toPoint());
		QPointF point = snapped(from_widget(at), event->modifiers());
		const double low = m_grabbed > 0 ? points.at(m_grabbed - 1).x() : 0.0;
		const double high = m_grabbed + 1 < points.size() ? points.at(m_grabbed + 1).x() : 1.0;
		point.setX(qBound(low, point.x(), high));
		points[m_grabbed] = point;
		update();
	}

	void mouseReleaseEvent(QMouseEvent *event) override {
		if (m_sizing) {
			m_sizing = false;
			on_height(event->globalPosition().y() - m_size_y, true);
			return;
		}
		if (m_crossing) {
			m_crossing = false;
			/* Pressed and let go there: nothing moved, nothing asked. */
			if (m_fade_moved) on_cross(at_x(event->position().x()), true);
			return;
		}
		if (m_trimming) {
			const bool start = m_trimming == 1;
			m_trimming = 0;
			/* Pressed and let go there: the start's a click on the start,
			 * as the fade in's is. */
			if (!m_fade_moved) {
				if (start && on_seek && width() > 0) on_seek(m_start);
				return;
			}
			on_trim(start, event->globalPosition().x() - m_trim_x, true, !(event->modifiers() & Qt::ShiftModifier));
			return;
		}
		if (m_ranging) {
			m_ranging = false;
			on_range(m_range_x, event->globalPosition().x(), true);
			return;
		}
		if (m_fading) {
			const bool in = m_fading == 1;
			const double fraction = fade_fraction(event->position());
			m_fading = 0;
			/* Pressed on a handle and let go there: a click, which seeks
			 * as anywhere else on the waveform -- its corner is where a
			 * track's start is clicked. */
			if (!m_fade_moved) {
				/* The fade in's, at its rest: the track's start, which a
				 * click there means. The fade out's would be its end -- a
				 * jump there, heard while playing (2026-12-23). */
				if (in && fade_of(true) <= 0 && on_seek && width() > 0) on_seek(m_start);
				return;
			}
			on_fade(in, fraction, true);
			return;
		}
		if (m_pressed) {
			const bool moved = m_moving;
			m_pressed = m_moving = false;
			setCursor(Qt::IBeamCursor);
			if (moved && on_drag) on_drag(event->globalPosition().toPoint(), true);
			else if (!moved && on_seek && width() > 0) on_seek(at_x(m_press_at.x()));
			return;
		}
		if (m_shifting) {
			m_shifting = false;
			on_shift(event->globalPosition().x() - m_shift_x, true,
			         !(event->modifiers() & Qt::ShiftModifier));
			return;
		}
		if (m_drawing) {
			m_drawing = false;
			const int drawn = int(m_drawn.size());
			/* A shape is the points it needs already; a switch's, where it
			 * changes, as the hand's. */
			if (m_pencil_shape == snurra_tile::PENCIL_HAND || (m_curve_steps && m_curve_kind >= 0)) edited() = through(m_draw_base, m_drawn);
			else edited() = merged(m_draw_base, m_drawn).mid(0, MOST_POINTS);
			qCDebug(tile_log, "the pencil drew %d points, %lld kept of the %s", drawn, (long long)edited().size(),
			        m_curve_kind >= 0 ? "curve" : "envelope");
			update();
			if (m_curve_kind >= 0) {
				if (on_curve) on_curve(m_curve_kind, m_curve);
			} else if (on_envelope) {
				on_envelope(m_envelope);
			}
			return;
		}
		if (!m_editing || m_grabbed < 0) return;
		QList<QPointF> &points = edited();
		if (m_outside && m_grabbed < points.size()) points.removeAt(m_grabbed);
		m_grabbed = -1;
		m_outside = false;
		update();
		if (m_curve_kind >= 0) {
			if (on_curve) on_curve(m_curve_kind, m_curve);
		} else if (on_envelope) {
			on_envelope(m_envelope);
		}
	}

private:
	/* The pencil's way: a point at each place it passes, sorted along the
	 * track; going back over the way drawn replaces what it passes, as a
	 * pencil over paper; a point on the same place (the snap's grid's)
	 * replaces the one there. */
	void add_drawn(const QPointF &point) {
		if (!m_drawn.isEmpty()) {
			const double low = std::min(m_last_drawn, point.x()), high = std::max(m_last_drawn, point.x());
			m_drawn.erase(std::remove_if(m_drawn.begin(), m_drawn.end(), [&](const QPointF &one) {
				              return (one.x() > low && one.x() < high) || std::abs(one.x() - point.x()) < 1e-9;
			              }),
			              m_drawn.end());
		}
		int at = 0;
		while (at < m_drawn.size() && m_drawn.at(at).x() < point.x()) ++at;
		m_drawn.insert(at, point);
		m_last_drawn = point.x();
	}
	/* The pencil's shape from `from`, where it was pressed, to `to`: the
	 * one's height at the left of each cycle and the other's as far as it
	 * goes. Cycles twice as long where the track's other points leave no
	 * room for so many. */
	QList<QPointF> shaped(const QPointF &from, const QPointF &to) const {
		const double left = std::min(from.x(), to.x()), right = std::max(from.x(), to.x()), wide = right - left;
		if (wide <= 0) return { to };
		if (m_pencil_shape == snurra_tile::PENCIL_RAMP) return from.x() <= to.x() ? QList<QPointF>{ from, to } : QList<QPointF>{ to, from };
		const int each = m_pencil_shape == snurra_tile::PENCIL_SINE ? SINE_POINTS : m_pencil_shape == snurra_tile::PENCIL_SQUARE ? 4 : 2;
		int others = 0;
		for (const QPointF &one : m_draw_base) others += one.x() < left || one.x() > right;
		const double step = grid_step ? grid_step() : 0;
		double cycle = step > 0 ? std::min(step, wide) : wide;
		while (cycle < wide && others + each * std::ceil(wide / cycle - SLIVER) + 1 > MOST_POINTS) cycle *= 2;
		const double low = from.y(), high = to.y(), sliver = cycle * SLIVER;
		const double edge = shape_edge ? std::min(shape_edge(), cycle / 8) : 0;
		QList<QPointF> made;
		auto put = [&](double x, double y) {
			if (x <= right + sliver) made << QPointF(std::min(x, right), y);
		};
		for (double at = left; at < right - sliver; at += cycle) {
			if (m_pencil_shape == snurra_tile::PENCIL_SINE) {
				for (int i = 0; i < SINE_POINTS; ++i) put(at + cycle * i / SINE_POINTS, low + (high - low) * (1 - std::cos(2 * M_PI * i / SINE_POINTS)) / 2);
			} else if (m_pencil_shape == snurra_tile::PENCIL_SQUARE) {
				put(made.isEmpty() ? at : at + edge, low);
				put(at + cycle / 2, low);
				put(at + cycle / 2 + edge, high);
				put(at + cycle, high);
			} else {
				put(made.isEmpty() ? at : at + edge, low);
				/* Cut off where the drag ends: as high as it had come. */
				const double end = std::min(at + cycle, right);
				put(end, low + (high - low) * (end - at) / cycle);
			}
		}
		if (m_pencil_shape == snurra_tile::PENCIL_SINE) {
			const double over = std::fmod(wide, cycle) / cycle;
			made << QPointF(right, low + (high - low) * (1 - std::cos(2 * M_PI * over)) / 2);
		}
		return made;
	}
	/* What is shown while drawing: the points under the way replaced. */
	void draw_through() {
		edited() = merged(m_draw_base, m_drawn);
		update();
	}
	static QList<QPointF> merged(const QList<QPointF> &base, const QList<QPointF> &drawn) {
		if (drawn.isEmpty()) return base;
		const double from = drawn.first().x(), to = drawn.last().x();
		QList<QPointF> made;
		for (const QPointF &one : base)
			if (one.x() < from || one.x() > to) made << one;
		made << drawn;
		std::stable_sort(made.begin(), made.end(), [](const QPointF &a, const QPointF &b) { return a.x() < b.x(); });
		return made;
	}
	/* The way drawn, thinned to what the line needs -- Ramer, Douglas and
	 * Peucker's, within a pixel and a half on the screen, as Ardour and
	 * Ableton thin a drawn line -- or a switch's, to where it changes;
	 * and coarser until the whole fits a deck's 64 points. */
	QList<QPointF> through(const QList<QPointF> &base, const QList<QPointF> &drawn) const {
		QList<QPointF> kept;
		for (double tolerance = 1.5; tolerance < 1e4; tolerance *= 2) {
			kept.clear();
			if (m_curve_steps && m_curve_kind >= 0) {
				for (const QPointF &one : drawn) {
					const QPointF level(one.x(), one.y() >= 0.5 ? 1.0 : 0.0);
					if (kept.isEmpty() || kept.last().y() != level.y()) kept << level;
				}
			} else {
				std::vector<bool> keep(size_t(drawn.size()), drawn.size() <= 2);
				if (drawn.size() > 2) {
					keep.front() = keep.back() = true;
					thin(drawn, 0, int(drawn.size()) - 1, tolerance, keep);
				}
				for (int i = 0; i < drawn.size(); ++i)
					if (keep[size_t(i)]) kept << drawn.at(i);
			}
			const QList<QPointF> whole = merged(base, kept);
			if (whole.size() <= MOST_POINTS) return whole;
			if (m_curve_steps && m_curve_kind >= 0) {
				/* A switch thrown more often than there is room for: the
				 * last of them dropped. */
				qCInfo(tile_log, "the pencil's switch thrown %lld times, more than %d points: the last left out", (long long)kept.size(), MOST_POINTS);
				QList<QPointF> fitted = whole;
				while (fitted.size() > MOST_POINTS) fitted.removeLast();
				return fitted;
			}
		}
		return merged(base, kept).mid(0, MOST_POINTS);
	}
	void thin(const QList<QPointF> &drawn, int first, int last, double tolerance, std::vector<bool> &keep) const {
		if (last <= first + 1) return;
		const QPointF a = to_widget(drawn.at(first)), b = to_widget(drawn.at(last));
		const QLineF line(a, b);
		double far = -1;
		int at = -1;
		for (int i = first + 1; i < last; ++i) {
			const QPointF p = to_widget(drawn.at(i));
			const double length = line.length();
			const double distance = length > 0 ? std::abs((b.x() - a.x()) * (a.y() - p.y()) - (a.x() - p.x()) * (b.y() - a.y())) / length
			                                   : QLineF(a, p).length();
			if (distance > far) {
				far = distance;
				at = i;
			}
		}
		if (far <= tolerance || at < 0) return;
		keep[size_t(at)] = true;
		thin(drawn, first, at, tolerance, keep);
		thin(drawn, at, last, tolerance, keep);
	}
	static constexpr int MOST_POINTS = 64;   /* a deck's ENVELOPE_POINTS */
	static constexpr double SLIVER = 0.01;  /* of a cycle: whole microseconds' rounding is no cycle more */
	static constexpr int SINE_POINTS = 8;    /* a sine's cycle: lines within a twentieth of it */
	bool m_pencil = false;
	int m_pencil_shape = snurra_tile::PENCIL_HAND;
	QPointF m_shape_from;
	bool m_drawing = false;
	QList<QPointF> m_drawn, m_draw_base;
	double m_last_drawn = 0;
	QList<double> m_bars;
public:
	/* The box, as fractions of the track; drawn again only where it moved
	 * a pixel, as the playhead is. */
	void set_window(double from, double to) {
		if (to <= from) from = to = 0;
		const double w = width();
		if (std::lround(from * w) == std::lround(m_window_from * w) && std::lround(to * w) == std::lround(m_window_to * w)) return;
		m_window_from = from;
		m_window_to = to;
		update();
	}

	void set_colour(const QColor &colour) {
		m_colour = colour;
		m_drawn_size = QSize();
		update();
	}

private:
	QColor m_colour;   /* its deck's, or none */
	double m_window_from = 0, m_window_to = 0;   /* the lane's stretch boxed; equal for none */
	std::vector<snurra_peak> m_peaks;   /* all -1: not read yet */
	QString m_loading;
	double m_loading_share = -1;
	float m_loudest = 0;
	/* The waveform drawn whole, what is to come and what was played, kept
	 * until the peaks, the size, the look or the palette change. */
	QImage m_ahead_drawn, m_played_drawn;
	QSize m_drawn_size;
	int m_drawn_style = -1;
	QPalette m_drawn_palette;
	int m_style = 0;   /* the look, counted as it is chosen */
	void draw_whole();
	double m_fraction = 0;
	double m_start = 0;   /* set_start: a fraction of the track */
	QString m_message;
	double m_beat_first = 0;
	double m_beat_period = 0;   /* fractions of the track; 0: no grid */
	static constexpr double GRAB = 6;   /* pixels: how near a press takes a point */
	QList<QPointF> m_envelope;
	QList<QPointF> m_curve;      /* set_curve */
	int m_curve_kind = -1;
	double m_curve_neutral = 0.5;
	bool m_curve_steps = false;   /* drawn as a switch's steps, the mute's */
	QString m_note;
	double m_cue_at = -1;
	QList<double> m_hot_at;
	QList<QRgb> m_hot_colours;
	double m_loop_from = 0;
	double m_loop_to = 0;
	QList<double> m_chapter_starts;
	QStringList m_chapter_names;
	double m_seconds = 0;
	bool m_shifting = false;   /* a Ctrl drag moving the lane */
	bool m_handles = false;    /* the fades' handles shown */
	bool m_silenced = false;   /* its lane muted, or left out by a solo: dimmed */
	int m_fading = 0;          /* a fade's handle held: 1 in, 2 out */
	int m_trimming = 0;        /* a trim's handle held: 1 the start, 2 the end */
	bool m_crossing = false;   /* the crossfade's other half's handle held */
	double m_cross_end = -1;   /* set_cross_end */
	double m_trim_x = 0;       /* where it was pressed, on the screen */
	bool m_ranging = false;    /* a range drawn with Shift */
	bool m_sizing = false;     /* its lane's height dragged at its lower edge */
	double m_size_y = 0;       /* where, on the screen */
	double m_range_x = 0;      /* where it began, on the screen */
	bool m_fade_moved = false; /* and moved since: a fade, not a click */
	QPointF m_fade_press;
	/* How long the fade held is to be, where the pointer is: never past
	 * the other fade's start, nor under a few pixels (none). */
	double fade_fraction(const QPointF &at) const {
		const double x = qBound(0.0, at.x() / qMax(1, width()), 1.0);
		const double wanted = m_fading == 1 ? x : 1 - x;
		const double room = 1 - fade_of(m_fading != 1);
		return wanted * width() < 3 ? 0.0 : qMin(wanted, room);
	}
	bool m_pressed = false;    /* on_drag's: pressed, not yet let go */
	bool m_moving = false;     /* and moved far enough to be a drag */
	QPointF m_press_at;
	QString m_name;
	double m_shift_x = 0;      /* where it began, in pixels on the screen */
	double m_share = 1;
	double m_fade_in = 0;    /* fractions of the track; 0: none */
	double m_fade_out = 0;
	bool m_editing = false;
	int m_grabbed = -1;
	bool m_outside = false;
};

/*
 * Every column once, in the look chosen (wave_style.h), into two images:
 * what is to come, and what was played. A column a pixel, the loudest of
 * the columns under it, scaled to the loudest read so far -- a shape to
 * see, as Mixxx's visual gain gives: a quiet master, or a tone at an
 * eighth of full scale, was otherwise two pixels of flat line; where a
 * column spans pixels, from one column's peak to the next, not in steps.
 * Not yet read, a baseline. The plain look is the deck's colour where
 * the tile is on one, dimmed where played; in a window, this waveform's
 * own two: the palette's highlight played, a muted one to come; any other look is to come in its colours and played dimmed, as
 * Traktor's stripe greys what has gone by. Drawn again only as the peaks,
 * the size, the look or the palette change: a frame is two images and a
 * line.
 */
void snurra_waveform::draw_whole() {
	const QSize at = size();
	m_drawn_size = at;
	m_drawn_style = m_style;
	m_drawn_palette = palette();
	for (QImage *image : { &m_ahead_drawn, &m_played_drawn }) {
		*image = QImage(at, QImage::Format_ARGB32_Premultiplied);
		image->fill(Qt::transparent);
	}
	const snurra_wave_style &style = snurra_wave_style::shared();
	const QColor highlight = palette().color(QPalette::Highlight);
	/* What is to come, plain: two fifths of the way from the ground to the
	 * text, so it stands off the ground in any palette. Mid did only in
	 * snurra's own dark one; a host's -- hydra's, qtkit's -- makes Mid
	 * darker than its window, and the waveform all but vanished. */
	const QColor ground = palette().color(QPalette::Window);
	const QColor text = palette().color(QPalette::WindowText);
	const QColor muted = snurra_mark_on(QColor((3 * ground.red() + 2 * text.red()) / 5, (3 * ground.green() + 2 * text.green()) / 5,
	                                           (3 * ground.blue() + 2 * text.blue()) / 5),
	                                    ground);
	const bool plain = style.colours() == snurra_wave_style::deck;
	const float scale = 1.0f / qMax(m_loudest, 1e-3f);
	const int w = qMax(1, at.width());
	const int h = at.height();
	/* From the start shown, to the end: a start trimmed is the first
	 * columns left out, as an end trimmed is the last. */
	const int total = std::clamp(int(std::lround(double(m_peaks.size()) * m_share)), 1, int(m_peaks.size()));
	const int skipped = std::clamp(int(std::lround(double(total) * m_start)), 0, total - 1);
	const int columns = total - skipped;
	const snurra_peak *shown = m_peaks.data() + skipped;
	QPainter ahead(&m_ahead_drawn), played(&m_played_drawn);
	for (int x = 0; x < w; ++x) {
		snurra_peak peak;
		peak.all = -1;
		const double place = (x + 0.5) * columns / w - 0.5;
		if (double(columns) >= w) {
			const int from = int(int64_t(x) * columns / w);
			const int to = qMax(from + 1, int(int64_t(x + 1) * columns / w));
			for (int c = from; c < to && c < columns; ++c)
				peak = peak.all < 0 ? shown[c] : shown[c].all < 0 ? peak : snurra_peak::loudest(peak, shown[c]);
		} else {
			const int c = qBound(0, int(std::floor(place)), columns - 1);
			const int d = qMin(columns - 1, c + 1);
			const float t = float(qBound(0.0, place - c, 1.0));
			const snurra_peak &a = shown[c], &b = shown[d];
			peak = t < 0.5f ? a : b;
			peak.all = a.all < 0 || b.all < 0 ? qMax(a.all, b.all) : a.all + (b.all - a.all) * t;
		}
		if (peak.all < 0) {
			/* Not read yet: the baseline. */
			ahead.fillRect(QRectF(x, h / 2.0 - 0.5, 1, 1), muted);
			played.fillRect(QRectF(x, h / 2.0 - 0.5, 1, 1), highlight);
			continue;
		}
		if (plain && m_colour.isValid()) {
			style.paint_column(ahead, x, 1, 0, h, peak, scale, m_colour, ground, 1);
			style.paint_column(played, x, 1, 0, h, peak, scale, m_colour, ground, 0.4);
		} else if (plain) {
			style.paint_column(ahead, x, 1, 0, h, peak, scale, muted, ground, 1);
			style.paint_column(played, x, 1, 0, h, peak, scale, highlight, ground, 1);
		} else {
			style.paint_column(ahead, x, 1, 0, h, peak, scale, muted, ground, 1);
			style.paint_column(played, x, 1, 0, h, peak, scale, muted, ground, 0.4);
		}
	}
}

/*
 * A picture, as large as fits and centred on black. `pts` is a property --
 * the time of the frame shown -- so what is on screen can be checked
 * against what is heard.
 */
class snurra_video_view : public QWidget {
public:
	explicit snurra_video_view(QWidget *parent = nullptr) : QWidget(parent) {
		setAccessibleName(QStringLiteral("Video"));
		setProperty("pts", qint64(INT64_MIN));
		/* Every pixel its own (black round the picture): what is behind
		 * it -- the drawer, a window that may be translucent -- is not
		 * painted again for each frame. */
		setAttribute(Qt::WA_OpaquePaintEvent);
		setMouseTracking(true);
		m_corner_shown.setSingleShot(true);
		m_corner_shown.setInterval(CORNER_MS);
		QObject::connect(&m_corner_shown, &QTimer::timeout, this, [this] {
			if (m_corner && !m_corner->underMouse()) m_corner->hide();
		});
	}
	/*
	 * The full-screen button, as YouTube's and most players' now: in the
	 * picture's bottom right corner while the pointer moves over it, gone
	 * two seconds after it stops or leaves -- the picture's, not a
	 * button always on the film. `full` says which way it goes.
	 */
	void set_corner(bool full, std::function<void()> pressed) {
		if (!m_corner) {
			m_corner = new QToolButton(this);
			m_corner->setAutoRaise(true);
			m_corner->setFocusPolicy(Qt::NoFocus);
			m_corner->setIconSize(QSize(24, 24));
			m_corner->setStyleSheet(QStringLiteral("QToolButton { background: rgba(0, 0, 0, 120); border-radius: 4px; }"));
			m_corner->hide();
		}
		m_corner->setIcon(style()->standardIcon(full ? QStyle::SP_TitleBarNormalButton : QStyle::SP_TitleBarMaxButton));
		m_corner->setAccessibleName(full ? QObject::tr("Leave full screen") : QObject::tr("Full screen"));
		m_corner->setToolTip(m_corner->accessibleName());
		m_corner->disconnect();
		QObject::connect(m_corner, &QToolButton::clicked, this, [pressed] { pressed(); });
		place_corner();
	}
	QToolButton *corner() const { return m_corner; }
	/* Another picture over this one, `amount` of it, 0 none to 1 all: the
	 * film coming in through a crossfade, dissolved in (the holder,
	 * 2026-11-21: "only one video window, that for now mixes the two
	 * videos with an effect if they are in transition"). */
	void show_mix(const QImage &other, double amount) {
		amount = std::clamp(amount, 0.0, 1.0);
		if (other.isNull() || amount <= 0) {
			if (m_mix.isNull()) return;
			m_mix = QImage();
			m_mix_amount = 0;
			setProperty("mix", 0.0);
			refresh();
			return;
		}
		if (other.cacheKey() == m_mix.cacheKey() && std::abs(amount - m_mix_amount) < 0.004) return;
		m_mix = other;
		m_mix_amount = amount;
		setProperty("mix", amount);
		refresh();
	}
	void show_frame(const snurra_video_frame &frame) {
		/* The same time made again -- paused, then wider or on the card --
		 * is shown too: only the very frame shown already is passed over. */
		if (!frame.valid()) return;
		if (frame.pts_us == property("pts").toLongLong() && frame.image.cacheKey() == m_image.cacheKey() && frame.planes == m_planes) return;
		m_image = frame.image;
		m_planes = frame.planes;
		setProperty("pts", qint64(frame.pts_us));
		/* As made, before it is fitted: its planes' shape where drawn from them. */
		setProperty("made", frame.planes && draws_planes() ? QSize(frame.planes->width, frame.planes->height) : frame.image.size());
#if SNURRA_GL
		if (draws_planes()) {
			m_gl->show_frame(frame);
			return;
		}
#endif
		update();
	}
	/*
	 * Full screen, the picture drawn on the graphics card where it can be
	 * (video_gl.h): a widget of its own over this one, which paints what
	 * is over the picture with this one's paint_over; mouse and keys still
	 * come here. Given up for this view's own painting if it fails.
	 */
	void draw_on_card() {
#if SNURRA_GL
		/* Not inside the player's window, all of which would then be
		 * drawn through OpenGL. */
		if (m_gl || snurra_fills_inside() || !snurra_video_gl_usable()) return;
		m_gl = new snurra_video_gl(this);
		m_gl->setGeometry(rect());
		m_gl->paint_over = [this](QPainter &painter, const QRect &at) { paint_over(painter, at); };
		m_gl->on_failed = [this] {
			m_gl->hide();
			update();
		};
		m_gl->show();
		if (m_corner) m_corner->raise();
		setProperty("card", true);
#endif
	}
	/* Its frames drawn from their planes, on the graphics card. */
	bool draws_planes() const {
#if SNURRA_GL
		return m_gl && !m_gl->failed();
#else
		return false;
#endif
	}
	/* The subtitles showing now; `subtitle` is their words, a line each,
	 * so a test can read what is on screen. */
	void show_cues(std::vector<snurra_cue> cues) {
		auto same = [](const snurra_cue &a, const snurra_cue &b) {
			return a.start_us == b.start_us && a.lines == b.lines && a.image.cacheKey() == b.image.cacheKey();
		};
		if (cues.size() == m_cues.size() && std::equal(cues.begin(), cues.end(), m_cues.begin(), same)) return;
		m_cues = std::move(cues);
		QStringList words;
		for (const snurra_cue &cue : m_cues)
			for (const auto &line : cue.lines) {
				QString text;
				for (const snurra_subtitle_span &span : line) text += span.text;
				words << text;
			}
		setProperty("subtitle", words.join(QLatin1Char('\n')));
		refresh();
	}
	/* A word on screen for two seconds: which subtitles, or none. */
	void show_notice(const QString &notice) {
		m_notice = notice;
		m_notice_age.start();
		setProperty("notice", notice);
		refresh();
		QTimer::singleShot(NOTICE_MS + 50, this, [this] { refresh(); });
	}
	/* Where it is and how long, held on screen (mplayer's o) until
	 * cleared with an empty string. */
	void show_clock(const QString &clock) {
		if (clock == m_clock) return;
		m_clock = clock;
		setProperty("clock", clock);
		refresh();
	}
	/* Full screen, the pointer goes after a second still, as mplayer's
	 * does, and comes back when moved: it would sit on the film. */
	void hide_pointer_when_still() {
		setMouseTracking(true);
		m_pointer.setSingleShot(true);
		m_pointer.setInterval(POINTER_MS);
		QObject::connect(&m_pointer, &QTimer::timeout, this, [this] {
			setCursor(Qt::BlankCursor);
			if (m_corner) m_corner->hide();   /* a still film is the film alone */
		});
		m_pointer.start();
	}
	std::function<void()> on_leave;   /* full screen: Escape or a double-click */
	QImage m_mix;
	double m_mix_amount = 0;
	std::shared_ptr<const snurra_video_planes> m_planes;   /* the frame shown's, held to tell it again */
	/* Full screen, a window of its own: every other key, to the player's
	 * window, as if pressed there -- or space, f and the rest do nothing
	 * once the picture fills the screen. */
	std::function<void(QKeyEvent *)> on_key;
	/* mplayer's wheel: a notch up forward, down back. */
	std::function<void(int direction)> on_wheel;
	/* What a drag brings, dropped here; drops are taken only with it. */
	std::function<void(const QStringList &)> on_drop;

protected:
	/* What painting it costs this thread, ns and how many times (tile.h,
	 * picture_costs): the frame, its bars and what is over it. */
	int64_t painted_ns = 0, paints = 0;
	void paintEvent(QPaintEvent *event) override {
		if (draws_planes()) return;   /* the card's widget covers it */
		const int64_t began_ns = snurra_thread_cpu_ns();
		paint(event);
		painted_ns += snurra_thread_cpu_ns() - began_ns;
		if (++paints % 250 == 0)
			qCDebug(tile_log, "the picture painted %lld times at %dx%d, %.2f ms of a processor each", (long long)paints, width(), height(), double(painted_ns) / 1e6 / double(paints));
	}
	void paint(QPaintEvent *) {
		QPainter painter(this);
		if (m_image.isNull()) {
			painter.fillRect(rect(), Qt::black);
			return;
		}
		const QSize fitted = m_image.size().scaled(size(), Qt::KeepAspectRatio);
		const QRect at(QPoint((width() - fitted.width()) / 2, (height() - fitted.height()) / 2), fitted);
		/* Black beside and above it alone, not under it too: the whole of a
		 * 3440x1440 screen filled each frame, then drawn over, was most of
		 * a frame's painting (2026-12-22). */
		const QRegion bars = QRegion(rect()).subtracted(QRegion(at));
		for (const QRect &bar : bars) painter.fillRect(bar, Qt::black);
		/* Smoothed only where it is scaled: made at the width shown, it is
		 * drawn as it is. */
		if (m_image.size() != fitted) painter.setRenderHint(QPainter::SmoothPixmapTransform);
		painter.drawImage(at, m_image);
		paint_over(painter, at);
	}
	/* What is over the picture at `at`: the film mixed in, subtitles, a
	 * word, the clock. */
	void paint_over(QPainter &painter, const QRect &at) {
#if SNURRA_GL
		if (draws_planes() && m_gl->paints() % 250 == 249)
			qCDebug(tile_log, "the picture drawn on the card %lld times at %dx%d, %.2f ms of a processor each", (long long)m_gl->paints() + 1, width(),
			        height(), double(m_gl->painted_ns()) / 1e6 / double(m_gl->paints()));
#endif
		if (!m_mix.isNull() && m_mix_amount > 0) {
			const QSize mixed = m_mix.size().scaled(size(), Qt::KeepAspectRatio);
			painter.setOpacity(m_mix_amount);
			painter.drawImage(QRect(QPoint((width() - mixed.width()) / 2, (height() - mixed.height()) / 2), mixed), m_mix);
			painter.setOpacity(1);
		}
		paint_cues(painter, at);
		if (!m_notice.isEmpty() && m_notice_age.isValid() && m_notice_age.elapsed() < NOTICE_MS) {
			QFont font = painter.font();
			font.setPixelSize(qMax(11, at.height() / 20));
			outlined(painter, at.topLeft() + QPointF(at.height() / 30.0, at.height() / 30.0 + font.pixelSize()),
			         { { m_notice, false, false } }, font);
		}
		if (!m_clock.isEmpty()) {
			QFont font = painter.font();
			font.setPixelSize(qMax(11, at.height() / 20));
			const double margin = at.height() / 30.0;
			const double wide = QFontMetricsF(font).horizontalAdvance(m_clock);
			outlined(painter, QPointF(at.right() + 1 - margin - wide, at.top() + margin + font.pixelSize()),
			         { { m_clock, false, false } }, font);
		}
	}
	void keyPressEvent(QKeyEvent *event) override {
		if (event->key() == Qt::Key_Escape && on_leave) on_leave();
		else if (on_key) on_key(event);
		else QWidget::keyPressEvent(event);
	}
	void mouseDoubleClickEvent(QMouseEvent *) override {
		if (on_leave) on_leave();
	}
	/* A copy, whatever is proposed: answered "moved", a file manager may
	 * delete the file it gave (XDND's move; snurra_node's drops too). */
	void dragEnterEvent(QDragEnterEvent *event) override {
		if (!on_drop || !snurra_drop_offers(event->mimeData())) return;
		event->setDropAction(Qt::CopyAction);
		event->accept();
	}
	void dropEvent(QDropEvent *event) override {
		const QStringList files = on_drop ? snurra_dropped(event->mimeData()) : QStringList();
		if (files.isEmpty()) return;
		event->setDropAction(Qt::CopyAction);
		event->accept();
		on_drop(files);
	}
	void wheelEvent(QWheelEvent *event) override {
		if (!on_wheel) return QWidget::wheelEvent(event);
		/* Whole notches, however a touchpad divides them. */
		m_wheel += event->angleDelta().y();
		for (; m_wheel >= 120; m_wheel -= 120) on_wheel(1);
		for (; m_wheel <= -120; m_wheel += 120) on_wheel(-1);
		event->accept();
	}
	void resizeEvent(QResizeEvent *event) override {
#if SNURRA_GL
		if (m_gl) m_gl->setGeometry(rect());
#endif
		place_corner();
		QWidget::resizeEvent(event);
	}
	void leaveEvent(QEvent *event) override {
		if (m_corner && !m_corner->underMouse()) m_corner->hide();
		QWidget::leaveEvent(event);
	}
	void mouseMoveEvent(QMouseEvent *event) override {
		if (m_corner) {
			m_corner->show();
			m_corner->raise();
			m_corner_shown.start();
		}
		if (m_pointer.interval() == POINTER_MS) {   /* full screen: hides when still */
			unsetCursor();
			m_pointer.start();
		}
		QWidget::mouseMoveEvent(event);
	}

private:
	/* Painted again: by the card's widget where it draws. */
	void refresh() {
#if SNURRA_GL
		if (draws_planes()) return m_gl->update();
#endif
		update();
	}
#if SNURRA_GL
	snurra_video_gl *m_gl = nullptr;
#endif
	void place_corner() {
		if (!m_corner) return;
		const QSize size = m_corner->sizeHint();
		const int margin = qMax(4, height() / 40);
		m_corner->move(width() - size.width() - margin, height() - size.height() - margin);
	}
	static constexpr int POINTER_MS = 1000;
	static constexpr int CORNER_MS = 2000;
	QTimer m_pointer;
	QTimer m_corner_shown;
	QToolButton *m_corner = nullptr;
	int m_wheel = 0;   /* eighths of a degree not yet a notch */
	static constexpr int NOTICE_MS = 2000;

	/* A line of styled runs, white on a black outline, its baseline at
	 * `at` from its left end; the width it took. */
	static double outlined(QPainter &painter, QPointF at, const std::vector<snurra_subtitle_span> &line, const QFont &base) {
		QPainterPath path;
		double x = at.x();
		for (const snurra_subtitle_span &span : line) {
			QFont font = base;
			font.setItalic(span.italic);
			font.setBold(span.bold);
			path.addText(QPointF(x, at.y()), font, span.text);
			x += QFontMetricsF(font).horizontalAdvance(span.text);
		}
		painter.save();
		painter.setRenderHint(QPainter::Antialiasing);
		painter.strokePath(path, QPen(Qt::black, qMax(2.0, base.pixelSize() / 7.0), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
		painter.fillPath(path, Qt::white);
		painter.restore();
		return x - at.x();
	}

	/* A source line's runs broken at spaces into lines no wider than
	 * `room`; a word wider than that has a line of its own. */
	static std::vector<std::vector<snurra_subtitle_span>> wrapped(const std::vector<snurra_subtitle_span> &line, const QFont &base,
	                                                             double room) {
		std::vector<std::vector<snurra_subtitle_span>> lines(1);
		double used = 0;
		for (const snurra_subtitle_span &span : line) {
			QFont font = base;
			font.setItalic(span.italic);
			font.setBold(span.bold);
			const QFontMetricsF metrics(font);
			const QStringList words = span.text.split(QLatin1Char(' '));
			for (int i = 0; i < words.size(); ++i) {
				const QString word = words[i] + (i + 1 < words.size() ? QStringLiteral(" ") : QString());
				const double width = metrics.horizontalAdvance(word.trimmed());
				if (used > 0 && used + width > room) {
					lines.emplace_back();
					used = 0;
				}
				if (used == 0 && word.trimmed().isEmpty()) continue;
				auto &into = lines.back();
				if (!into.empty() && into.back().italic == span.italic && into.back().bold == span.bold) into.back().text += word;
				else into.push_back({ word, span.italic, span.bold });
				used += metrics.horizontalAdvance(word);
			}
		}
		for (auto &out : lines) {
			if (out.empty()) continue;
			QString &last = out.back().text;
			while (last.endsWith(QLatin1Char(' '))) last.chop(1);
		}
		return lines;
	}

	/* Text centred near the bottom of the picture (or its top, where the
	 * cue asks), at a size that follows the picture's; a picture cue where
	 * it was placed. */
	void paint_cues(QPainter &painter, const QRect &at) const {
		QFont font = painter.font();
		font.setPixelSize(qMax(11, at.height() / 15));
		const double margin = at.height() * 0.04;
		const double room = at.width() * 0.92;
		const double step = QFontMetricsF(font).lineSpacing();
		for (const snurra_cue &cue : m_cues) {
			if (!cue.image.isNull()) {
				const QRectF place(at.left() + cue.place.x() * at.width(), at.top() + cue.place.y() * at.height(),
				                   cue.place.width() * at.width(), cue.place.height() * at.height());
				painter.drawImage(place, cue.image);
				continue;
			}
			std::vector<std::vector<snurra_subtitle_span>> lines;
			for (const auto &line : cue.lines)
				for (auto &part : wrapped(line, font, room)) lines.push_back(std::move(part));
			const double height = step * lines.size();
			double y = cue.top ? at.top() + margin + QFontMetricsF(font).ascent()
			                   : at.bottom() - margin - height + QFontMetricsF(font).ascent();
			for (const auto &line : lines) {
				double width = 0;
				for (const snurra_subtitle_span &span : line) {
					QFont styled = font;
					styled.setItalic(span.italic);
					styled.setBold(span.bold);
					width += QFontMetricsF(styled).horizontalAdvance(span.text);
				}
				outlined(painter, QPointF(at.left() + (at.width() - width) / 2, y), line, font);
				y += step;
			}
		}
	}

	QImage m_image;
	std::vector<snurra_cue> m_cues;
	QString m_clock;
	QString m_notice;
	QElapsedTimer m_notice_age;
};

snurra_tile::snurra_tile(const snurra_tile_state &state, snurra_deck *deck, QWidget *parent)
    : QWidget(parent), m_state(state), m_deck(deck), m_deck_kept(deck->keep()) {
	setObjectName(QStringLiteral("snurra-tile"));
	setAttribute(Qt::WA_StyledBackground);
	setStyleSheet(QStringLiteral(
	        "#snurra-tile { background: palette(window); border: 1px solid palette(mid); border-radius: 3px; }"));
	setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);

	QVBoxLayout *column = new QVBoxLayout(this);
	column->setContentsMargins(4, 2, 4, 4);
	column->setSpacing(2);
	m_column = column;

	/* The upward drawer: the video, when the track has one. */
	m_above = new QWidget(this);
	m_above->setObjectName(QStringLiteral("snurra-drawer-above"));
	m_above->setAttribute(Qt::WA_StyledBackground);
	m_above->setStyleSheet(drawer_style(m_above->objectName()));
	m_above->hide();
	column->addWidget(m_above);

	/* The title row, a widget a deck's layout may take (lend_row). */
	m_bar = new QWidget(this);
	m_bar->setObjectName(QStringLiteral("snurra-row-bar"));
	QHBoxLayout *top = new QHBoxLayout(m_bar);
	top->setContentsMargins(0, 0, 0, 0);
	m_top = top;
	/* A stem's lane says which stem it is. */
	const QStringList stems = snurra_stem_names(state.source);
	const QString stem = state.audio_track >= 1 && state.audio_track <= stems.size() ? stems.at(state.audio_track - 1) : QString();
	/* The host's word for it where it has one: a "fuzznet:ROOT" titled by
	 * its 64 hex digits otherwise (2026-11-14). */
	const QString file_name = snurra_title_of(state.source);
	const QString name = stem.isEmpty() ? file_name : file_name + QStringLiteral(" -- ") + stem;
	/* Cut with an ellipsis, the whole in its tooltip: a plain label cut a
	 * long title at a letter's edge, "The Very Long Named Orchestra of
	 * Unreasonabl", with nothing to say there was more (2026-12-24), as
	 * the deck's head did. */
	m_title = new qtkit_elided_label(name.isEmpty() ? state.source : name, this);
	m_title_base = m_title->text();
	/* Names shown another way (names.h): this one again, a chapter's
	 * title after it as before. */
	connect(&snurra_names::changes(), &snurra_names::changed, this, [this, stem] {
		const QString file_name = snurra_title_of(m_state.source);
		const QString name = stem.isEmpty() ? file_name : file_name + QStringLiteral(" -- ") + stem;
		const QString was = m_title_base;
		m_title_base = name.isEmpty() ? m_state.source : name;
		m_title->setText(m_title->text().replace(0, was.size(), m_title_base));
		tip_title();
		/* In a window the bar is hidden and the waveform's corner is the
		 * name shown: renamed there too, not at the next chapter. */
		if (!m_bar_shown && m_waveform) m_waveform->set_name(m_title->text());
		if (m_full) m_full->setWindowTitle(m_title->text());
	});
	/* A mix's tracklist: chapters, read from a file here (a URL's or a
	 * host's bytes are not opened twice for it). */
	if (!state.chapters.isEmpty())
		for (const auto &given : state.chapters) m_chapters.push_back(snurra_chapter{ given.first, given.second });
	else if (QFileInfo(state.source).isFile()) m_chapters = snurra_read_chapters(state.source);
	else if (snurra_name_lasts(state.source)) {
		/* A host's bytes (the estate's): its tracklist kept beside it, or
		 * the container's own, read off this thread by a reader of its
		 * own, as the waveform's is, and shown when they come. */
		const QString name = state.source;
		m_chapters_reader = std::thread([this, name] {
			snurra_name_thread("snurra chapters");
			std::vector<snurra_chapter> found = snurra_chapters_of_name(name, [this] { return m_chapters_stop.load(); });
			if (found.empty() || m_chapters_stop.load()) return;
			QMetaObject::invokeMethod(
			        this,
			        [this, found] {
				        if (!m_chapters.empty()) return;
				        m_chapters = found;
				        m_chapter_shown = -2;   /* said again at the next tick */
				        show_chapters();
				        snurra_motion::shared().wake("a tile's chapters found");
			        },
			        Qt::QueuedConnection);
		});
	}
	/* Its hot cues, as they were left (keep_hot_cues). */
	if (QFileInfo(state.source).isFile() || snurra_name_lasts(state.source)) {
		const snurra_hot_cues kept = snurra_kept_hot_cues(state.source, state.audio_track, &m_cues_kept);
		for (int i = 0; i < HOT_CUES; ++i) {
			m_hot_cues[i] = kept[size_t(i)].at_us;
			m_hot_names[i] = kept[size_t(i)].name;
			m_hot_colours[i] = kept[size_t(i)].colour;
			m_hot_loops[i] = kept[size_t(i)].loop_us;
		}
	}
	m_title->setObjectName(QStringLiteral("snurra-handle"));
	m_title->setCursor(Qt::OpenHandCursor);
	tip_title();
	m_title->setMinimumWidth(1);
	m_title->installEventFilter(this);
	top->addWidget(m_title, 1);
	/* Where it has no stems yet, a button that makes them, by its name
	 * -- a row of its own made every deck a row taller, past a 768-high
	 * screen, and the key's row had no room on half a phone: they were
	 * offered only in a right-click menu, so nobody found them (the
	 * holder, 2026-12-14: "Still no idea how to control stems"). Their
	 * own row comes when they do. */
	m_make_stems = new QToolButton(this);
	m_make_stems->setObjectName(QStringLiteral("snurra-make-stems"));
	m_make_stems->setAutoRaise(true);
	m_make_stems->hide();
	connect(m_make_stems, &QToolButton::clicked, this, [this] { emit stems_requested(this); });
	top->addWidget(m_make_stems);
	/* The controls' handle: pulled out, this tile plays on its own. */
	m_pull = new QToolButton(this);
	m_pull->setObjectName(QStringLiteral("snurra-pull"));
	m_pull->setAutoRaise(true);
	m_pull->setCheckable(true);
	top->addWidget(m_pull);
	/* A plug's socket (sec 3f): headphones hear this tile, before its
	 * fader; shown only where a listener can be plugged in. */
	m_listen = new QToolButton(this);
	m_listen->setText(tr("listen"));
	m_listen->setAccessibleName(tr("Listen here"));
	m_listen->setToolTip(tr("Your headphones hear this tile, before its fader"));
	m_listen->setAutoRaise(true);
	m_listen->setCheckable(true);
	m_listen->hide();
	connect(m_listen, &QToolButton::toggled, this, [this](bool on) { emit listen_requested(this, on); });
	top->addWidget(m_listen);
	QToolButton *close = new QToolButton(this);
	m_close = close;
	close->setAutoRaise(true);
	close->setIcon(style()->standardIcon(QStyle::SP_TitleBarCloseButton));
	close->setAccessibleName(tr("Close"));
	top->addWidget(close);
	column->addWidget(m_bar);
	m_rows.push_back({ QStringLiteral("bar"), m_bar, column, 0 });
	m_order.push_back(m_above);
	m_order.push_back(m_bar);

	m_waveform = new snurra_waveform(state.source, this);
	m_waveform->setObjectName(QStringLiteral("snurra-waveform"));
	m_waveform->setAccessibleName(tr("Waveform"));
	/* What a screen reader hears of it: the track, and where in it. */
	snurra_say_state(m_waveform, QAccessible::Graphic, [this] {
		const qint64 at = m_position ? qint64(m_position->value()) * 100000 : 0;
		return tr("%1, %2 of %3").arg(title(), clock_text(at), clock_text(m_state.duration_us));
	});
	m_waveform->on_seek = [this](double fraction) { seek(qint64(fraction * m_state.duration_us)); };
	/* So many pixels along the window's timeline, which says how much time
	 * that is. Only in a group: alone there is no timeline to move along. */
	m_waveform->on_shift = [this](double pixels, bool done, bool snap) {
		if (m_grouped) emit shift_requested(this, pixels, done, snap);
	};
	/* Its tracklist marked at once: given the length as it loads (a mix
	 * from the library knows it), the length never changes after, and
	 * the marks waited for that -- the title named the track, the
	 * waveform showed none (the holder, 2026-12-22). */
	show_chapters();
	show_start();
	column->addWidget(m_waveform, 1);
	m_rows.push_back({ QStringLiteral("waveform"), m_waveform, column, 1 });
	m_order.push_back(m_waveform);

	/* The downward drawer: the controls (sec 3c). */
	m_controls = new QWidget(this);
	m_controls->setObjectName(QStringLiteral("snurra-controls"));
	m_controls->setAttribute(Qt::WA_StyledBackground);
	m_controls->setStyleSheet(drawer_style(m_controls->objectName()));
	m_order.push_back(m_controls);   /* what the bar and waveform go back over */
	QVBoxLayout *strip = new QVBoxLayout(m_controls);
	strip->setContentsMargins(2, 2, 2, 4);
	strip->setSpacing(2);
	m_strip = strip;
	/* Each row a widget of its own, which a deck's layout may take out
	 * of the tile (lend_row), as the pads. */
	auto add_row = [this, strip](const char *name, QLayout *inner, QWidget *made = nullptr) {
		QWidget *row = made ? made : new QWidget(m_controls);
		row->setObjectName(QStringLiteral("snurra-row-") + QLatin1String(name));
		inner->setContentsMargins(0, 0, 0, 0);
		inner->setSpacing(strip->spacing());
		if (!made) row->setLayout(inner);
		strip->addWidget(row);
		m_rows.push_back({ QLatin1String(name), row, strip, 0 });
		m_order.push_back(row);
	};
	QHBoxLayout *transport = new QHBoxLayout;
	m_play = new QToolButton(m_controls);
	m_play->setObjectName(QStringLiteral("snurra-play"));
	m_play->setAutoRaise(true);
	/* The button most pressed, and the largest (the holder, 2026-12-19). */
	m_play->setIconSize(QSize(fontMetrics().height() * 7 / 4, fontMetrics().height() * 7 / 4));
	m_play->setCheckable(true);
	transport->addWidget(m_play);
	m_cue = new QToolButton(m_controls);
	m_cue->setObjectName(QStringLiteral("snurra-cue"));
	m_cue->setAutoRaise(true);
	m_cue->setText(tr("cue"));
	m_cue->setAccessibleName(tr("Cue"));
	m_cue->setToolTip(tr("Paused, set the cue here; playing, go back to it and stop"));
	transport->addWidget(m_cue);
	/* Jumps (the holder, 2026-11-12): one pair, whose step is the track's
	 * -- bars where it has a beat, else time or a share of it -- and says
	 * so on its face. Held, they go on; with Ctrl, they nudge. */
	m_back = new jump_button(QStyle::SP_MediaSeekBackward, m_controls);
	m_forward = new jump_button(QStyle::SP_MediaSeekForward, m_controls);
	for (QToolButton *jumper : { m_back, m_forward }) {
		jumper->setAutoRaise(true);
		jumper->setAutoRepeat(true);
		jumper->setAutoRepeatDelay(400);
		jumper->setAutoRepeatInterval(150);
		transport->addWidget(jumper);
		connect(jumper, &QToolButton::clicked, this, [this, jumper] {
			const int direction = jumper == m_forward ? 1 : -1;
			if (QGuiApplication::keyboardModifiers() & Qt::ControlModifier) nudge(direction);
			else jump(direction, false);
		});
		jumper->setContextMenuPolicy(Qt::CustomContextMenu);
		connect(jumper, &QWidget::customContextMenuRequested, this, [this, jumper](const QPoint &at) { jump_menu(jumper->mapToGlobal(at)); });
	}
	m_back->setObjectName(QStringLiteral("snurra-back"));
	m_forward->setObjectName(QStringLiteral("snurra-forward"));
	/* The envelope control: on, the waveform edits the level curve rather
	 * than seeking (sec 3b, step 5) -- pulled out with the controls, never
	 * shown by default (sec 3c). */
	m_shape = new QToolButton(m_controls);
	m_shape->setObjectName(QStringLiteral("snurra-envelope"));
	m_shape->setAutoRaise(true);
	m_shape->setCheckable(true);
	m_shape->setText(QStringLiteral("~"));
	m_shape->setAccessibleName(tr("Edit the envelope"));
	m_shape->setToolTip(m_shape->accessibleName());
	m_position = new snurra_slider(Qt::Horizontal, m_controls);
	{
		/* A click on the bar goes there, as a player's seek bar does: as
		 * QSlider has it, a click is a page step, a second, put back by
		 * the next tick and never sought. */
		struct click_goes_there : QProxyStyle {
			int styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget, QStyleHintReturn *returned) const override {
				if (hint == QStyle::SH_Slider_AbsoluteSetButtons) return int(Qt::LeftButton | Qt::MiddleButton);
				return QProxyStyle::styleHint(hint, option, widget, returned);
			}
		};
		QProxyStyle *style = new click_goes_there;
		style->setParent(m_position);
		m_position->setStyle(style);
	}
	m_position->setAccessibleName(tr("Position"));
	m_position->setRange(0, int(qMax<qint64>(1, state.duration_us / 100000)));
	/* In tenths of a second: said as the time beside it shows it. */
	snurra_say_value(m_position, [position = m_position](int tenths) {
		return tr("%1 of %2").arg(clock_text(qint64(tenths) * 100000), clock_text(qint64(position->maximum()) * 100000));
	});
	transport->addStretch(1);
	add_row("jump", transport);
	/* The position, a row of its own: beside the buttons it was squeezed
	 * to nothing. */
	/* The time beside it, as mplayer shows it: where, of how long. */
	/* A grid: on a phone held upright the position has a line of its own
	 * (place_position). */
	QGridLayout *where = new QGridLayout;
	m_where = where;
	m_time = new QLabel(m_controls);
	m_time->setObjectName(QStringLiteral("snurra-time"));
	/* The envelope's toggle by the position, whose slider gives way: in
	 * the buttons' row, with a beat ("4 bars"), a phone's deck gave the
	 * jumps 44 of the 53 they ask. */
	/* A loop of the jump's step, a DJ's beat loop: a tile on its own,
	 * as a DJ player's deck -- in a window a seek is the group's. */
	hot_pad *loop = new hot_pad(m_controls);
	loop->hold_always = true;
	loop->on_held = [this, loop] { loop_menu(loop->mapToGlobal(QPoint(0, loop->height()))); };
	loop->on_wheel = [this](int direction) { change_loop(direction); };
	loop->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(loop, &QWidget::customContextMenuRequested, this, [this, loop](const QPoint &at) { loop_menu(loop->mapToGlobal(at)); });
	m_loop = loop;
	m_loop->setObjectName(QStringLiteral("snurra-loop"));
	m_loop->setAutoRaise(true);
	m_loop->setCheckable(true);
	place_position(false);
	add_row("position", where);
	/* Hot cues' pads, a deck's: shown by the deck view. A press sets or
	 * goes there; a right-click clears. */
	m_pads = new QWidget(m_controls);
	m_pads->setObjectName(QStringLiteral("snurra-hot-cues"));
	QGridLayout *pads = new QGridLayout(m_pads);   /* one row; two for a finger (set_touch) */
	pads->setContentsMargins(0, 0, 0, 0);
	pads->setSpacing(1);
	for (int i = 0; i < HOT_CUES; ++i) {
		hot_pad *pad = new hot_pad(m_pads);
		pad->setText(QString::number(i + 1));
		pad->setAccessibleName(tr("Hot cue %1").arg(i + 1));
		pad->setContextMenuPolicy(Qt::CustomContextMenu);
		pad->setMinimumWidth(1);
		pad->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		/* In slip, held: from the cue while down, back on letting go. */
		connect(pad, &QToolButton::pressed, this, [this, i] {
			if (!m_slip || m_hot_cues[i] < 0) return;
			m_cue_pad_slipped = true;
			hot_cue_pressed(i);
		});
		connect(pad, &QToolButton::released, this, [this] { hot_cue_released(); });
		connect(pad, &QToolButton::clicked, this, [this, i] {
			if (m_cue_pad_slipped) m_cue_pad_slipped = false;
			else hot_cue(i);
		});
		connect(pad, &QWidget::customContextMenuRequested, this, [this, i, pad](const QPoint &at) { hot_cue_menu(i, pad->mapToGlobal(at)); });
		pad->on_held = [this, i, pad] { hot_cue_menu(i, pad->mapToGlobal(QPoint(0, pad->height()))); };
		/* In slip a set pad held plays from its cue until let go: the menu
		 * took the press, the release never came, and the slip stayed held
		 * for good -- and the next pad's click was taken for its end. */
		pad->holding = [this] { return m_cue_pad_slipped; };
		pads->addWidget(pad, 0, i);
		m_pad[i] = pad;
	}
	m_pads->hide();
	strip->addWidget(m_pads);
	m_rows.push_back({ QStringLiteral("pads"), m_pads, strip, 0 });
	m_order.push_back(m_pads);
	/* A deck's stems (sec 3e), as Serato's and rekordbox's: a button
	 * each, lit while it is heard; shown once the deck has opened some. */
	m_stems = new QWidget(m_controls);
	m_stems->setObjectName(QStringLiteral("snurra-stems"));
	QHBoxLayout *stem_row = new QHBoxLayout(m_stems);
	stem_row->setContentsMargins(0, 0, 0, 0);
	stem_row->setSpacing(1);
	for (int k = 0; k < snurra_deck::STEMS; ++k) {
		QToolButton *one = new QToolButton(m_stems);
		one->setObjectName(QStringLiteral("snurra-stem-%1").arg(k + 1));
		one->setAccessibleName(tr("Stem %1").arg(k + 1));
		one->setCheckable(true);
		one->setChecked(true);
		one->setMinimumWidth(1);
		one->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		connect(one, &QToolButton::toggled, this, [this, k](bool on) {
			if (m_deck) m_deck->set_stem_level(k, on ? 1 : 0);
		});
		stem_row->addWidget(one);
		m_stem[k] = one;
		/* Serato's stem FX: this stem alone through the deck's effects,
		 * the rest of the track going by them. */
		QToolButton *fx = new QToolButton(m_stems);
		fx->setObjectName(QStringLiteral("snurra-stem-fx-%1").arg(k + 1));
		fx->setAccessibleName(tr("Effects on stem %1").arg(k + 1));
		fx->setText(tr("fx"));
		fx->setCheckable(true);
		fx->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
		connect(fx, &QToolButton::toggled, this, [this, k](bool on) {
			if (m_deck) m_deck->set_stem_fx(k, on);
		});
		stem_row->addWidget(fx);
		m_stem_fx[k] = fx;
	}
	m_stems->hide();
	strip->addWidget(m_stems);
	m_rows.push_back({ QStringLiteral("stems"), m_stems, strip, 0 });
	m_order.push_back(m_stems);
	/* The controls everywhere are snurra's own (controls.h). */
	snurra_fader *level = new snurra_fader(Qt::Horizontal, m_controls);
	level->set_compact(true);
	level->set_home(100);
	m_level = level;
	m_level->setAccessibleName(tr("Level"));
	m_level->setRange(0, 100);
	snurra_say_percent(m_level);
	m_level->setValue(state.level);
	/* The level, its icon beside it: three bare sliders read alike. */
	QHBoxLayout *loud = new QHBoxLayout;
	QLabel *speaker = new QLabel(m_controls);
	m_speaker = speaker;
	const int icon = fontMetrics().height();
	speaker->setPixmap(style()->standardIcon(QStyle::SP_MediaVolume).pixmap(icon, icon));
	speaker->setToolTip(tr("Level"));
	loud->addWidget(speaker);
	loud->addWidget(m_level, 1);
	add_row("level", loud);
	m_heard = new QProgressBar(m_controls);
	m_heard->setAccessibleName(tr("Heard"));
	m_heard->setToolTip(tr("What is heard of it: the level with the automation's fades and envelope"));
	m_heard->setRange(0, 100);
	m_heard->setTextVisible(false);
	m_heard->setMaximumHeight(fontMetrics().height() / 4 + 2);
	m_heard->hide();
	strip->addWidget(m_heard);
	m_order.push_back(m_heard);
	/* The tempo, +-16 % in tenths of a per cent -- the holder's 12 to 16,
	 * "8 % was never enough"; Mixxx offers 16 -- and key lock: off, as a
	 * turntable, the pitch moves with the tempo; on, it stays (sec 4).
	 * Dragged, it snaps to the middle; a double-click puts it back. */
	QHBoxLayout *speed = new QHBoxLayout;
	snurra_fader *tempo = new snurra_fader(Qt::Horizontal, m_controls);
	tempo->set_compact(true);
	m_tempo = tempo;
	m_tempo->setObjectName(QStringLiteral("snurra-tempo"));
	m_tempo->setAccessibleName(tr("Tempo"));
	m_tempo->setToolTip(tr("Tempo; a double-click puts it back"));
	m_tempo_range = chosen_tempo_range() > 0 ? chosen_tempo_range() : TEMPO_RANGE;
#ifdef CONFIG_SNURRA_FX
	m_colour = std::max(0, chosen_colour());
#else
	m_colour = colour_filter;
#endif
	m_tempo->setRange(-m_tempo_range, m_tempo_range);
	snurra_say_value(m_tempo, [](int tenths) { return tr("%1%2 %").arg(tenths > 0 ? QStringLiteral("+") : QString()).arg(tenths / 10.0, 0, 'f', 1); });
	m_tempo->installEventFilter(this);
	/* Its range, a CDJ's switch, on a right-click. */
	m_tempo->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(m_tempo, &QWidget::customContextMenuRequested, this, [this](const QPoint &at) { tempo_menu(m_tempo->mapToGlobal(at)); });
	speed->addWidget(m_tempo, 1);
	m_tempo_label = new QLabel(m_controls);
	/* The range on the percentage too, where a finger held asks: held on
	 * the slider, a finger moves it. */
	m_tempo_label->setContextMenuPolicy(Qt::CustomContextMenu);
	snurra_menu_on_hold(m_tempo_label);
	connect(m_tempo_label, &QWidget::customContextMenuRequested, this, [this](const QPoint &at) { tempo_menu(m_tempo_label->mapToGlobal(at)); });
	m_tempo_label->setMinimumWidth(fontMetrics().horizontalAdvance(QStringLiteral("-50.0 %")));
	speed->addWidget(m_tempo_label);
	/* The beat and the key as heard, as a DJ deck's head shows them: the
	 * BPM at this tempo, the key moved with it unless locked. */
	m_beat_label = new QLabel(m_controls);
	m_beat_label->setObjectName(QStringLiteral("snurra-beat"));
	/* Its grid moved by hand on a right-click (beat_menu). */
	m_beat_label->setContextMenuPolicy(Qt::CustomContextMenu);
	snurra_menu_on_hold(m_beat_label);
	connect(m_beat_label, &QWidget::customContextMenuRequested, this, [this](const QPoint &at) { beat_menu(m_beat_label->mapToGlobal(at)); });
	speed->addWidget(m_beat_label);
	/* The key and the sync on a row of their own: on one row with the
	 * tempo, a phone's deck, 186 wide, clipped the buttons' words. */
	QHBoxLayout *keys = new QHBoxLayout;
	m_key_lock = new QToolButton(m_controls);
	m_key_lock->setObjectName(QStringLiteral("snurra-key-lock"));
	m_key_lock->setAutoRaise(true);
	m_key_lock->setCheckable(true);
	m_key_lock->setText(tr("key"));
	m_key_lock->setAccessibleName(tr("Key lock"));
	m_key_lock->setToolTip(tr("Key lock: the pitch stays as the tempo moves"));
	keys->addWidget(m_key_lock);
	/* The key shift, a DJ's key knob: semitones, 0 at the top, an octave
	 * either way; held and moved up or down (snurra_knob); a double-click
	 * puts it back. */
	m_key_shift = new snurra_knob(m_controls);
	m_key_shift->setObjectName(QStringLiteral("snurra-key-shift"));
	m_key_shift->setAccessibleName(tr("Key shift"));
	m_key_shift->setToolTip(tr("Key shift, in semitones: hold and move up or down; a double-click puts it back"));
	m_key_shift->setRange(-12, 12);
	snurra_say_value(m_key_shift, [](int semitones) { return tr("%n semitone(s)", nullptr, semitones); });
	m_key_shift->setNotchesVisible(true);
	m_key_shift->setFixedSize(fontMetrics().height() * 2, fontMetrics().height() * 2);
	m_key_shift->installEventFilter(this);
	keys->addWidget(m_key_shift);
	/* Key sync: the key moved to the leader's, as Traktor's key sync. */
	m_key_sync = new QToolButton(m_controls);
	m_key_sync->setObjectName(QStringLiteral("snurra-key-sync"));
	m_key_sync->setAutoRaise(true);
	m_key_sync->setText(tr("in key"));
	m_key_sync->setAccessibleName(tr("Key sync"));
	m_key_sync->setToolTip(tr("Move this tile's key to another playing tile's, the smallest way"));
	m_key_sync->setEnabled(false);
	keys->addWidget(m_key_sync);
	/* Sync: this tile's beat to another playing one's, once both have a
	 * grid (sec 4). */
	m_sync = new QToolButton(m_controls);
	m_sync->setObjectName(QStringLiteral("snurra-sync"));
	m_sync->setAutoRaise(true);
	m_sync->setText(sync_said(chosen_sync(), true));
	m_sync->setAccessibleName(tr("Sync"));
	m_sync->setToolTip(tr("Match this tile's beat to another playing tile's, and play it: its tempo, then its phase; a right-click, or a finger held, chooses one of them, and whether it holds"));
	m_sync->setEnabled(false);
	keys->addWidget(m_sync);
	keys->addStretch(1);
	add_row("speed", speed);
	add_row("keys", keys);
	/* The EQ, a DJ's three bands, as one line (snurra_eq_line): down by
	 * 2 dB a step to -22 and below that the band killed, as an isolator's;
	 * up to +6 by 0.5. */
	eq_row *eq_place = new eq_row(m_controls);
	QWidget *eq_drawn = nullptr;
	QLabel *eq_name = new QLabel(tr("EQ"), m_controls);
	m_eq_name = eq_name;
	snurra_mute(eq_name);
	/* The deck's spectrum behind the line, on the line's own axis, where
	 * no mixer strip has one (tick puts it there). */
#ifdef CONFIG_SNURRA_EQ_LINE
	m_spectrum = new snurra_spectrum(m_controls);
	m_spectrum->setObjectName(QStringLiteral("snurra-spectrum"));
	m_spectrum->set_across(true);
	m_spectrum->hide();
	m_eq = new snurra_eq_line(m_controls);
	m_eq->setObjectName(QStringLiteral("snurra-eq"));
	m_eq->setAccessibleName(tr("EQ"));
	m_eq->setToolTip(tr("EQ: pull a band up or down, or draw the line across; a slope drawn inside a band splits it, "
	                    "and bands drawn back near 0 join again; a double-click puts a band back, or on a split joins the two; "
	                    "the menu splits it into 3, 5, 7 or 12 bands. Low, mid and high -- a controller's knobs -- move their third whole"));
	m_eq->installEventFilter(this);
	eq_drawn = m_eq;
	m_eq->changed = [this] { set_eq(m_eq->eq()); };
	m_eq->more = [this](QMenu &menu) { add_mend_menu(menu); };
#endif
	/* The channel's filter, or the colour chosen on a deck view's mixer
	 * (set_filter), beside the EQ and shown with it: off a mixer -- a
	 * window's lane, a player on a phone -- the tile's are the only
	 * controls, and a mixer strip carries its own. */
	/* The EQ's knobs, as a mixer strip's and the master's (eq_knobs.h):
	 * the filter's alone beside the line unless the knobs are chosen. */
	m_eq_knobs = new snurra_eq_knobs(m_controls, tr("Tile"), true, fontMetrics().height() * 2);
	snurra_knob *filter = m_eq_knobs->filter;
	m_filter_knob = filter;
	filter->setObjectName(QStringLiteral("snurra-filter"));
	filter->setAccessibleName(tr("Filter"));
	m_eq_knobs->high->setAccessibleName(tr("EQ high"));
	m_eq_knobs->mid->setAccessibleName(tr("EQ mid"));
	m_eq_knobs->low->setAccessibleName(tr("EQ low"));
	for (snurra_knob *band : { m_eq_knobs->high, m_eq_knobs->mid, m_eq_knobs->low })
		connect(band, &QDial::valueChanged, this, [this] {
			set_eq(snurra_eq_knobs::db_of(m_eq_knobs->low->value()), snurra_eq_knobs::db_of(m_eq_knobs->mid->value()),
			       snurra_eq_knobs::db_of(m_eq_knobs->high->value()));
		});
	connect(m_eq_knobs, &snurra_eq_knobs::kill_toggled, this, [this](int part, bool on) { set_kill(part, on); });
	/* Its name and the knobs' ask how the EQ is shown: a right-click, or
	 * a finger held. */
	for (QWidget *asks : std::initializer_list<QWidget *>{ eq_name, m_eq_knobs->high_name, m_eq_knobs->mid_name, m_eq_knobs->low_name,
	                                                        m_eq_knobs->filter_name }) {
		asks->setContextMenuPolicy(Qt::CustomContextMenu);
		snurra_menu_on_hold(asks);
		connect(asks, &QWidget::customContextMenuRequested, this, [this, asks](const QPoint &at) {
			QMenu menu(this);
			add_mend_menu(menu);
			snurra_add_eq_menu(&menu);
			snurra_add_spectrum_menu(&menu);
			snurra_exec_menu(&menu, this, asks->mapToGlobal(at));
		});
	}
	connect(&snurra_eq_view::changes(), &snurra_eq_view::changed, this, [this] { show_eq(); });
	connect(&snurra_scanner::shared(), &snurra_scanner::corrected, this, &snurra_tile::corrected);
	filter->setToolTip(m_colour == colour_filter ? tr("Filter: left cuts the highs, right the lows; held and moved up or down; a double-click puts it back")
	                                             : tr("%1: more of it either way from the middle; a double-click puts it back").arg(colour_name(m_colour)));
	connect(filter, &QDial::valueChanged, this, [this](int at) { set_filter(float(at) / 100.0f); });
	snurra_say_value(filter, [this](int at) {
		if (m_colour == colour_filter) return snurra_eq_knobs::filter_said(at);
		/* The key's shift as the unit makes it, a semitone a twelfth. */
		if (m_colour == colour_pitch) return tr("%n semitone(s)", nullptr, int(std::lround(at * 12 / 100.0)));
		return tr("%1 %").arg(std::abs(at));
	});
	eq_place->set_parts(eq_name, eq_drawn, m_eq_knobs);
	m_eq_row = eq_place;
	show_eq();
	add_row("eq", eq_place->grid(), eq_place);
	column->addWidget(m_controls);

	/*
	 * The window takes the keys (snurra_node::keyPressEvent), so nothing in
	 * a tile takes focus from a click: space would press whichever button
	 * had it, and a slider would keep the arrows. Tab reaches each, for a
	 * keyboard alone (project.md #accessibility): what it has then is the
	 * control's, the rest going on to the window. And a press anywhere in
	 * a tile makes it the one the keys act on.
	 */
	snurra_tab_only(this);
	for (QWidget *child : findChildren<QWidget *>()) child->installEventFilter(this);

	connect(close, &QToolButton::clicked, this, [this] { emit close_requested(this); });
	connect(m_pull, &QToolButton::toggled, this, &snurra_tile::set_controls);
	connect(m_play, &QToolButton::toggled, this, &snurra_tile::request_playing);
	connect(m_shape, &QToolButton::toggled, this, [this](bool on) {
		/* A lane's curve shown is edited whatever the button says. */
		if (m_curve_shown == CURVE_NONE || m_curve_shown == CURVE_LEVEL) m_waveform->set_editing(on || m_curve_shown == CURVE_LEVEL);
	});
	m_waveform->snap_x = [this](double fraction) {
		if (!m_point_snap || m_state.duration_us <= 0) return fraction;
		const qint64 at = qint64(fraction * double(m_state.duration_us));
		return double(m_point_snap(at)) / double(m_state.duration_us);
	};
	m_waveform->grid_step = [this] { return m_point_step && m_state.duration_us > 0 ? double(m_point_step()) / double(m_state.duration_us) : 0.0; };
	m_waveform->shape_edge = [this] { return m_state.duration_us > 0 ? 5000.0 / double(m_state.duration_us) : 0.0; };   /* as the mute's, 5 ms */
	m_waveform->on_curve = [this](int kind, const QList<QPointF> &points) {
		QList<QPair<qint64, float>> curve;
		for (const QPointF &point : points)
			curve << qMakePair(qint64(point.x() * double(m_state.duration_us)), curve_value(kind, point.y()));
		set_automation(kind, curve);
		emit automation_edited(this, kind);
	};
	m_waveform->on_fade = [this](bool in, double fraction, bool done) {
		/* Of what is shown: a start trimmed is not faded over. */
		const qint64 length = qint64(fraction * double(shown_us()));
		set_fade(in, length);
		emit fade_set(this, in, length, done);
	};
	m_waveform->on_envelope = [this](const QList<QPointF> &points) {
		QList<QPair<qint64, float>> envelope;
		for (const QPointF &point : points)
			envelope << qMakePair(qint64(point.x() * double(m_state.duration_us)), float(point.y()));
		set_envelope(envelope);
	};
	connect(m_position, &QSlider::sliderMoved, this, [this](int tenths) { seek(qint64(tenths) * 100000); });
	/* A click sets the bar before it is held, and the wheel moves it never
	 * held: neither is a move of a drag, so each is sought here, where the
	 * bar has gone. Not let go too: after a drag that was a second seek to
	 * where it had been held, playing its last stretch again. */
	connect(m_position, &QAbstractSlider::actionTriggered, this, [this](int) {
		if (!m_position->isSliderDown()) seek(qint64(m_position->sliderPosition()) * 100000);
	});
	connect(m_tempo, &QSlider::valueChanged, this, [this](int tenths) {
		/* Held near the middle while dragged, it is the middle: a pitch
		 * fader's centre is felt, not found to the tenth by eye. Keys
		 * and the speed keys still set any tenth. */
		if (m_tempo->isSliderDown() && tenths != 0 && std::abs(tenths) <= TEMPO_SNAP) tenths = 0;
		set_tempo(1.0f + float(tenths) / 1000.0f);
	});
	connect(m_key_lock, &QToolButton::toggled, this, &snurra_tile::set_key_lock);
	connect(m_key_shift, &QDial::valueChanged, this, &snurra_tile::set_key_shift);
	connect(m_key_sync, &QToolButton::clicked, this, &snurra_tile::request_key_sync);
	connect(m_sync, &QToolButton::clicked, this, &snurra_tile::request_sync);
	m_sync->setContextMenuPolicy(Qt::CustomContextMenu);
	snurra_menu_on_hold(m_sync);
	connect(m_sync, &QWidget::customContextMenuRequested, this, [this](const QPoint &at) { sync_menu(m_sync, m_sync->mapToGlobal(at)); });
	connect(m_cue, &QToolButton::clicked, this, &snurra_tile::cue);
	connect(m_loop, &QToolButton::toggled, this, &snurra_tile::set_loop);
	show_loop();
	connect(m_level, &QSlider::sliderPressed, this, [this] { emit level_held(this, true); });
	connect(m_level, &QSlider::sliderReleased, this, [this] { emit level_held(this, false); });
	connect(m_level, &QSlider::valueChanged, this, [this](int level) {
		/* Moved by hand off silence, the mute is over: m mutes again
		 * rather than going back to the level before. */
		if (level != 0) m_muted_from = -1;
		m_state.level = level;
		m_deck->set_level(float(level) / 100);
	});

	/* A tenth of a second is fine enough for a slider and a playhead, and
	 * cheap; the waveform repaints only when its playhead moves a pixel. */
	QTimer *ticker = new QTimer(this);
	ticker->setInterval(100);
	connect(ticker, &QTimer::timeout, this, &snurra_tile::tick);
	ticker->start();
	/* Only while something moves (motion.h); this tile moves while it
	 * plays, is held by a hand, is still being read -- opened, its
	 * waveform, its beats, its parts, its stems -- or has yet to say it
	 * failed. A tile stopped and read has nothing to look at until a
	 * press, a key or a controller wakes it. */
	snurra_motion::shared().follow(ticker);
	snurra_motion::shared().moves_while(this, [this] {
		if (!m_settled || m_state.playing || m_sections) return true;
		if (!m_deck) return false;
		if (m_deck->held_by_hand()) return true;
		if (m_deck->failed()) return !m_failed_said;
		return !loading().doing.isEmpty();
	});
	snurra_motion::shared().wake("a tile made");

	set_controls(state.controls);
	set_playing(state.playing);
	set_envelope(state.envelope);
	for (int curve = 0; curve < SNURRA_AUTOMATIONS; ++curve)
		if (!state.automation[curve].isEmpty()) set_automation(curve, state.automation[curve]);
	set_lane_start_us(state.lane_start_us);
	show_cue();
	set_tempo(state.tempo);
	set_key_lock(state.key_lock);
	set_key_shift(state.key_shift);
	set_eq(state.eq);
	tick();

	/* A URL (mplayer's http://...) is played and its picture shown, but
	 * not read through again for a waveform and a beat grid: a radio
	 * stream has no end to read to, and a file would be fetched twice
	 * more. */
	const bool url = snurra_is_url(state.source);
	/* The waveform and the beats are the sound's, which may be a stream
	 * of its own beside the picture's (tile_state.h). */
	/* A player in it: its tracks' grids where kept, the sounding one's
	 * the tile's own as it plays (follow_player_beat). */
	if (!state.player.empty()) {
		std::vector<snurra_tile_state> order;
		m_player_timeline = std::make_unique<snurra_timeline>(snurra_timeline_from(state.player, m_deck->rate(), &order));
		for (const snurra_tile_state &track : order) {
			snurra_beat_grid grid;
			if (!snurra_cached_beats(track.sound_source(), track.audio_track, m_deck->rate(), grid)) grid = snurra_beat_grid{};
			m_player_grids.push_back(grid);
		}
		m_player_order = order;
		analyse_player_track();
	}
	/* A player in it: its whole mix's waveform (read_peaks). */
	if (!snurra_is_url(state.sound_source()) || !state.player.empty()) read_peaks(nullptr);
	if (QFileInfo(state.source).isFile() || url) read_video(state.controls);
	if (QFileInfo(state.sound_source()).isFile()) read_beats(nullptr);
	show_jumps();
	/* Decided on from the next tick: the constructor's ran before the
	 * picture's reader existed -- and a host's tile gets its readers
	 * only after construction (embedded) -- so a picture alone read as a
	 * failure. */
	QMetaObject::invokeMethod(this, [this] { m_settled = true; }, Qt::QueuedConnection);
}

/* The beat grid, read on a thread of its own from the file the state
 * names, or from bytes a host allows a second read of (embed.h). */
void snurra_tile::read_beats(std::shared_ptr<snurra_bytes> bytes) {
	QPointer<snurra_tile> self = this;
	/* And what the scan heard it sound like, part by part, read on the
	 * same thread: a file's only, as the scan's are. */
	const QString file = bytes ? QString() : m_state.sound_source();
	auto done = [self, file](const snurra_beat_grid &grid) {
		snurra_sound_parts sound = file.isEmpty() ? snurra_sound_parts{} : snurra_sound_parts_of(snurra_known_scans(file));
		/* The library's too: on a phone nothing is scanned unasked, and
		 * what a deck found is all its list can show. */
		if (!file.isEmpty() && grid.complete) snurra_scanner::shared().found_elsewhere(file, { QStringLiteral("beats"), QStringLiteral("key") });
		QMetaObject::invokeMethod(
		        self, [self, grid, sound = std::move(sound)] {
			        if (!self) return;
			        self->m_sound_parts = sound;
			        self->m_shown_sound = { -1, -1 };
			        self->set_beats(grid);
			        /* A glance's, until all of it has been heard: good to
			         * play by, and not to look for the cues on. */
			        if (!grid.complete) return;
			        self->m_beats_known = true;
			        self->look_for_cues();
		        },
		        Qt::QueuedConnection);
	};
	m_beats.reset();
	if (bytes) m_beats = std::make_unique<snurra_beats>(std::move(bytes), m_state.source, m_deck->rate(), done);
	else m_beats = std::make_unique<snurra_beats>(m_state.sound_source(), m_deck->rate(), done, m_state.audio_track);
}

bool snurra_tile::player_track_at(int track, int64_t frame, double &track_frame, double &tempo) const {
	if (!m_player_timeline || track < 0 || track >= int(m_player_timeline->tracks.size())) return false;
	const snurra_timeline_track &one = m_player_timeline->tracks[size_t(track)];
	tempo = one.tempo;
	track_frame = double(one.offset) + double(frame - m_player_timeline->start(track)) * one.tempo;
	return true;
}

void snurra_tile::set_gain_db(float db) {
	m_gain_db = std::clamp(db, -12.0f, 12.0f);
	m_deck->set_trim(m_match_trim * std::pow(10.0f, m_gain_db / 20));
}

void snurra_tile::keep_match_trim(float trim) {
	m_match_kept = true;
	m_match_trim = trim;
	m_deck->set_trim(m_match_trim * std::pow(10.0f, m_gain_db / 20));
}

/* The beats one by one, for a deck, from the thread that finds them: a
 * window's tiles are laid out by their grids, and stay by them. */
void snurra_tile::learn_beats() {
	constexpr int EACH = 20;   /* ticks, a second or so */
	if (m_map) {
		if (m_map->steady || !m_map->valid()) return;
		const snurra_beat_grid here = beats_here();
		m_deck->set_beat_grid(here.first, here.period);
		return;
	}
	if (!m_cue_pads || !m_beats_known || !m_state.player.empty() || ++m_map_ticks % EACH != 1) return;
	m_map = snurra_beat_map_of(m_state.sound_source(), m_state.audio_track, m_grid);
	if (!m_map || m_map->steady || !m_map->valid()) return;
	qCDebug(tile_beats_log, "%s: its tempo moves, and the deck goes by its %zu beats", qUtf8Printable(m_state.source), m_map->at.size());
	show_beat();
	show_loop();
}

snurra_beat_grid snurra_tile::beats_at(int64_t frame) const {
	if (!m_map || m_map->steady || !m_map->valid()) return m_grid;
	constexpr double AROUND = 4;
	const double rate = std::max(1, m_deck->rate()), at = double(frame) / rate, beat = m_map->beat_of(at);
	snurra_beat_grid here = m_grid;
	here.rate = int(rate);
	here.period = (m_map->time_of(beat + AROUND) - m_map->time_of(beat - AROUND)) / (2 * AROUND) * rate;
	here.first = double(frame) - beat * here.period;
	return here;
}

/* `beats` beats on from `from`, in frames. */
int64_t snurra_tile::beats_on(int64_t from, double beats) const {
	if (!m_map || m_map->steady || !m_map->valid()) return std::llround(beats * m_grid.period);
	const double rate = std::max(1, m_deck->rate()), at = double(from) / rate;
	return std::llround((m_map->time_of(m_map->beat_of(at) + beats) - at) * rate);
}

void snurra_tile::set_beats(const snurra_beat_grid &grid) {
	m_grid = grid;
	m_map.reset();
	m_map_ticks = 0;
	/* The deck's effects keep to it, in the deck's own frames. */
	if (grid.valid() && grid.rate > 0) {
		const double to_deck = double(m_deck->rate()) / double(grid.rate);
		m_deck->set_beat_grid(double(grid.first) * to_deck, double(grid.period) * to_deck);
	} else {
		m_deck->set_beat_grid(0, 0);
	}
	if (!m_match_kept) m_match_trim = snurra_loudness_trim(grid);
	m_deck->set_trim(m_match_trim * std::pow(10.0f, m_gain_db / 20));
	show_beat();
	show_loop();
	if (m_sync) m_sync->setEnabled(grid.valid() && (m_grouped || m_sync_available));
	if (m_key_sync) m_key_sync->setEnabled((grid.key >= 0 || !grid.key_parts.empty()) && (m_grouped || m_sync_available));
	const double length = double(length_frames());
	if (grid.valid() && length > 0) m_waveform->set_beats(grid.first / length, grid.period / length);
	else m_waveform->set_beats(0, 0);
	show_jumps();
	emit timing_changed(this);
}

/*
 * The step, the holder's (2026-11-12): on a track with a beat, 4 bars, or
 * 16 large -- a bar four beats, so a jump keeps the place in the beat;
 * else under ten minutes 10 s, or 60 s large, mplayer's; else 5 %, or
 * 20 % large, of the whole.
 */
qint64 snurra_tile::jump_us(bool large) const {
	if (m_grid.valid()) {
		const int64_t frames = std::llround(std::ldexp(m_grid.period, m_jump_size + (large ? 2 : 0)));
		return qint64(snurra_frames_to_us(frames, m_deck->rate()));
	}
	constexpr qint64 SECOND = 1000000;
	if (m_state.duration_us < 600 * SECOND) return (large ? 60 : 10) * SECOND;
	return m_state.duration_us * (large ? 20 : 5) / 100;
}

/* "1 beat", "2 beats", "1 bar", "16 bars": bars from four beats on. */
static QString beats_said(int beats) {
	if (beats >= 4 && beats % 4 == 0) return beats == 4 ? snurra_tile::tr("1 bar") : snurra_tile::tr("%1 bars").arg(beats / 4);
	return beats == 1 ? snurra_tile::tr("1 beat") : snurra_tile::tr("%1 beats").arg(beats);
}

QString snurra_tile::jump_step(bool large) const {
	if (m_grid.valid()) return beats_said(1 << (m_jump_size + (large ? 2 : 0)));
	if (m_state.duration_us < 600 * qint64(1000000)) return large ? tr("60 s") : tr("10 s");
	return large ? tr("20 %") : tr("5 %");
}

void snurra_tile::jump(int direction, bool large) {
	jump_by(direction * jump_us(large));
}

void snurra_tile::jump_beats(int direction, int size) {
	if (!m_grid.valid()) {
		jump(direction, false);
		return;
	}
	const int64_t frames = std::llround(std::ldexp(m_grid.period, std::clamp(size, JUMP_SMALLEST, JUMP_LARGEST)));
	jump_by(direction * qint64(snurra_frames_to_us(frames, m_deck->rate())));
}

void snurra_tile::set_jump_size(int size) {
	m_jump_size = std::clamp(size, JUMP_SMALLEST, JUMP_LARGEST);
	show_jumps();
}

/* Its size, on a right-click on either jump: held, they go on. */
void snurra_tile::jump_menu(const QPoint &at) {
	QMenu menu(this);
	menu.setObjectName(QStringLiteral("snurra-jump-menu"));
	if (!m_grid.valid()) menu.addAction(tr("No beat known: the jump is %1").arg(jump_step(false)))->setEnabled(false);
	for (int size = JUMP_SMALLEST; size <= JUMP_LARGEST; ++size) {
		QAction *one = menu.addAction(beats_said(1 << size));
		one->setCheckable(true);
		one->setChecked(size == m_jump_size);
		one->setEnabled(m_grid.valid());
		connect(one, &QAction::triggered, this, [this, size] { set_jump_size(size); });
	}
	if (hook_us() >= 0) {
		/* The hook, where it is first heard: what to cue up for a mix. */
		menu.addSeparator();
		const qint64 seconds = hook_us() / 1000000;
		QAction *hook = menu.addAction(tr("To the hook, %1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0')));
		hook->setObjectName(QStringLiteral("snurra-to-hook"));
		hook->setToolTip(tr("Where the passage that comes back most is first heard, as the catchiness meter found it"));
		connect(hook, &QAction::triggered, this, [this] { to_hook(); });
	}
	snurra_exec_menu(&menu, this, at);
}

qint64 snurra_tile::hook_us() const {
	if (m_grid.hook_at < 0 || m_grid.rate <= 0) return -1;
	return qint64(m_grid.hook_at / m_grid.rate * 1e6);
}

void snurra_tile::to_hook() {
	if (hook_us() < 0) return;
	seek(hook_us());
}

/* Looping, the loop goes along, as a CDJ's and Serato's beat jump take
 * it: the same bars further on. */
void snurra_tile::jump_by(qint64 delta_us) {
	/* Where it is going from, read before the loop moves: the deck turns
	 * where it is heard by the loop it keeps, and moved first, a frame
	 * read back from just after a turn fell before the old loop -- the
	 * jump then landed before the new one, and was taken for a seek out
	 * of it (2026-12-11). */
	const qint64 to = qint64(snurra_frames_to_us(m_deck->aimed_at(snurra_clock_us()), m_deck->rate())) + delta_us;
	if (m_looping) {
		const int64_t by = snurra_us_to_frames(std::abs(delta_us), m_deck->rate()) * (delta_us < 0 ? -1 : 1);
		if (m_loop_from + by >= 0 && (length_frames() <= 0 || m_loop_to + by <= length_frames())) {
			m_loop_from += by;
			m_loop_to += by;
			m_loop_switch_us = INT64_MIN;
			show_loop();
		}
	}
	seek(to);
}

/* 10 ms, this tile alone: in a window, its lane against the others. */
void snurra_tile::nudge(int direction) {
	constexpr qint64 NUDGE_US = 10000;
	if (m_grouped) emit nudge_requested(this, direction * NUDGE_US);
	else seek_by(direction * NUDGE_US);
}

void snurra_tile::show_jumps() {
	const QString step = jump_step(false);
	/* Arrow and step close-set (and the controls' sides 2 px, and the
	 * envelope's toggle on the position's row): a phone's deck, 178 wide,
	 * gave the jumps 42 of the 44 they ask. */
	/* Brief: the step's number and its unit's first letter, "4b", "10s". */
	QString brief = step;
	brief.remove(QLatin1Char(' '));
	for (int i = 0; i < brief.size(); ++i)
		if (brief.at(i).isLetter()) {
			brief.truncate(i + 1);
			break;
		}
	static_cast<jump_button *>(m_back)->set_faces(step, brief);
	static_cast<jump_button *>(m_forward)->set_faces(step, brief);
	m_back->setAccessibleName(tr("Back %1").arg(step));
	m_forward->setAccessibleName(tr("Forward %1").arg(step));
	const QString nudge = tr("; with Ctrl, a 10 ms nudge");
	m_back->setToolTip(m_back->accessibleName() + nudge);
	m_forward->setToolTip(m_forward->accessibleName() + nudge);
}

/*
 * The upward drawer, for a track with a picture (project.md sec 3b): the
 * picture, as wide as the tile and as tall as its shape makes it, with a
 * maximize button; the drawer's own button on the title opens and closes
 * it. It opens with the controls -- the first tile's -- and the others
 * keep theirs closed, so a screen of tiles is not a screen of videos. The
 * frame shown is the one for the deck's heard position, the clock the
 * sound is placed by, looked at each 16 ms while it shows.
 */
void snurra_tile::read_video(bool open, std::shared_ptr<snurra_bytes> bytes) {
	m_last_picture = QImage();   /* another film's is not this one's */
	m_last_frame = {};
	m_video = bytes ? std::make_unique<snurra_video>(std::move(bytes), m_state.source)
	                : std::make_unique<snurra_video>(m_state.source);
	QPointer<snurra_tile> self = this;
	m_video->set_on_open([self, open](bool has_video) {
		if (!has_video) return;
		QMetaObject::invokeMethod(
		        self, [self, open] {
			        if (self) self->build_video_drawer(open);
		        },
		        Qt::QueuedConnection);
	});
	/* Opened before the callback was set: asked again, here. */
	if (m_video->has_video()) QMetaObject::invokeMethod(this, [this, open] { build_video_drawer(open); }, Qt::QueuedConnection);
}

void snurra_tile::build_video_drawer(bool open) {
	if (m_view || !m_video) return;
	QVBoxLayout *drawer = new QVBoxLayout(m_above);
	drawer->setContentsMargins(2, 2, 2, 2);
	m_view = new snurra_video_view(m_above);
	m_view->on_wheel = [this](int direction) { jump(direction, false); };
	/* On the card too where the window was made ready for it (video_gl.h,
	 * snurra_video_gl_prepare): four decks' pictures each converted and
	 * scaled by the processors held the GUI thread to half their frames. */
#if SNURRA_GL
	if (window() && window()->property("snurra_card").toBool()) m_view->draw_on_card();
#endif
	drawer->addWidget(m_view);
	m_view->set_corner(false, [this] { set_full_screen(!m_full); });
	m_maximize = m_view->corner();
	m_above->installEventFilter(this);

	m_video_toggle = new QToolButton(this);
	m_video_toggle->setObjectName(QStringLiteral("snurra-video"));
	m_video_toggle->setAutoRaise(true);
	m_video_toggle->setCheckable(true);
	m_video_toggle->setFocusPolicy(Qt::TabFocus);
	/* The word the window's bar says: a small up-triangle, beside the
	 * pull's up-arrow on a deck, read as a second of the same (seen
	 * 2026-12-13). */
	m_video_toggle->setText(tr("video"));
	m_video_toggle->setAccessibleName(tr("Show the video"));
	m_video_toggle->setToolTip(m_video_toggle->accessibleName());
	m_top->insertWidget(1, m_video_toggle);
	m_video_toggle->setVisible(m_bar_shown);   /* in a window, the bar's */
	connect(m_video_toggle, &QToolButton::toggled, this, &snurra_tile::set_video_open);
	if (m_picture_closed_at_first) open = false;

	m_frames = new QTimer(this);
	m_frames->setObjectName(QStringLiteral("snurra-frames"));
	m_frames->setInterval(16);
	connect(m_frames, &QTimer::timeout, this, &snurra_tile::show_video_frame);
	find_subtitles();
	set_video_open(open);
	if (m_full_wanted) set_full_screen(true);
}

/*
 * The subtitle tracks: a .srt beside the file first, then the file's own
 * streams. Shown from the start where there is a file beside it -- put
 * there to be shown -- or a stream marked default or forced; otherwise
 * none until v or j asks, so a film carrying twenty languages does not
 * open on the first of them. mpv chooses so too.
 */
void snurra_tile::find_subtitles() {
	m_subtitle_tracks.clear();
	m_subtitle = -1;
	QStringList files = m_subtitle_files;
	if (QFileInfo(m_state.source).isFile())
		for (const QString &path : snurra_srt_beside(m_state.source))
			if (!files.contains(path)) files << path;
	for (const QString &path : files) {
		QFile file(path);
		if (!file.open(QIODevice::ReadOnly) || file.size() > 16 * 1024 * 1024) continue;
		auto track = std::make_shared<snurra_subtitles>(QFileInfo(path).fileName());
		for (snurra_cue &cue : snurra_read_srt(file.readAll())) track->add(std::move(cue));
		if (track->size() > 0) m_subtitle_tracks.push_back(track);
	}
	const size_t beside = m_subtitle_tracks.size();
	for (const auto &track : m_video->subtitle_tracks()) m_subtitle_tracks.push_back(track);
	if (beside > 0) m_subtitle = 0;
	else if (m_video->subtitle_default() >= 0) m_subtitle = m_video->subtitle_default();
}

void snurra_tile::set_subtitle_files(const QStringList &paths) {
	m_subtitle_files = paths;
	if (m_view) find_subtitles();
}

QString snurra_tile::subtitles_name() const {
	if (!m_subtitles_shown || m_subtitle < 0 || m_subtitle >= int(m_subtitle_tracks.size())) return QString();
	return m_subtitle_tracks[size_t(m_subtitle)]->name();
}

void snurra_tile::say_subtitles() {
	const QString name = subtitles_name();
	const QString notice = m_subtitle_tracks.empty() ? tr("No subtitles")
	                       : name.isEmpty()           ? tr("Subtitles off")
	                                                  : tr("Subtitles: %1").arg(name);
	if (m_view) m_view->show_notice(notice);
	if (m_full) static_cast<snurra_video_view *>(m_full.data())->show_notice(notice);
	show_video_frame();
}

/* mplayer's v: shown or hidden; with none chosen, the first. */
void snurra_tile::toggle_subtitles() {
	if (!m_view) return;
	if (m_subtitle < 0 && !m_subtitle_tracks.empty()) {
		m_subtitle = 0;
		m_subtitles_shown = true;
	} else {
		m_subtitles_shown = !m_subtitles_shown;
	}
	say_subtitles();
}

void snurra_tile::delay_subtitles(qint64 us) {
	if (!m_view) return;
	m_subtitle_delay += us;
	const QString notice = tr("Subtitle delay: %1 s").arg(m_subtitle_delay / 1e6, 0, 'f', 1);
	if (m_view) m_view->show_notice(notice);
	if (m_full) static_cast<snurra_video_view *>(m_full.data())->show_notice(notice);
	show_video_frame();
}

/* mplayer's + and -: the sound later (positive) or earlier than the
 * picture, as its -delay -- so the picture shown is the one for that much
 * after what is heard, and the subtitles, which belong to the picture,
 * with it. The sound itself is not moved: it is the clock, and in a mix
 * what the other tracks are in step with. */
void snurra_tile::delay_sound(qint64 us) {
	if (!m_view) return;
	m_sound_delay += us;
	const QString notice = tr("Sound delay: %1 s").arg(m_sound_delay / 1e6, 0, 'f', 1);
	if (m_view) m_view->show_notice(notice);
	if (m_full) static_cast<snurra_video_view *>(m_full.data())->show_notice(notice);
	show_video_frame();
}

void snurra_tile::toggle_clock() {
	m_clock = !m_clock;
	show_video_frame();
}

void snurra_tile::next_audio_track() {
	const QStringList tracks = m_deck->audio_tracks();
	if (tracks.size() < 2) return;
	const int next = (m_deck->audio_track() + 1) % int(tracks.size());
	m_deck->choose_audio_track(next);
	seek_by(0);
	const QString notice = tr("Sound: %1").arg(tracks[next]);
	if (m_view) m_view->show_notice(notice);
	if (m_full) static_cast<snurra_video_view *>(m_full.data())->show_notice(notice);
}

/* mplayer's j: the next track, and after the last, none. */
void snurra_tile::next_subtitles() {
	if (!m_view) return;
	m_subtitles_shown = true;
	m_subtitle = m_subtitle + 1 < int(m_subtitle_tracks.size()) ? m_subtitle + 1 : -1;
	say_subtitles();
}

void snurra_tile::set_video_open(bool open) {
	if (!m_view) return;
	m_video_toggle->blockSignals(true);
	m_video_toggle->setChecked(open);
	m_video_toggle->blockSignals(false);
	fit_video_drawer();
	/* Said before it shows: showing lays the window out at once, and the
	 * window keeps the tiles still by where they were before. */
	emit drawers_changed(this);
	m_above->setVisible(open);
	if (open || m_full) {
		m_frames->start();
		show_video_frame();
	} else {
		m_frames->stop();
	}
}

bool snurra_tile::video_open() const { return m_above && m_above->isVisibleTo(m_above->parentWidget()) && m_view; }

/* As tall as the picture's shape at the drawer's width. */
void snurra_tile::fit_video_drawer() {
	if (!m_view || !m_video) return;
	const QSize picture = m_video->size();
	if (picture.isEmpty()) return;
	const int width = qMax(1, m_above->width() > 1 ? m_above->width() : this->width());
	int height = int(int64_t(width - 4) * picture.height() / picture.width()) + 4;
	/* No taller than the screen leaves room for: a window widened past
	 * that grew off the screen, its bar or the picture's top out of sight
	 * (seen in Xvfb, 2026-12-13). The picture keeps its shape in less,
	 * bands either side. */
	const QWidget *top = window();
	if (top && top != this && top->screen()) {
		const int rest = top->frameGeometry().height() - (m_above->isVisible() ? m_above->height() : 0);
		const int room = top->screen()->availableGeometry().height();
		if (rest > 0 && height + rest > room) height = qMax(fontMetrics().height() * 4, room - rest);
	}
	if (m_above->height() != height || m_above->minimumHeight() != height) {
		m_above->setFixedHeight(height);
		emit drawers_changed(this);
	}
}

/* A film playing keeps the screen from blanking, on a desktop by its portal
 * or its screen saver and on a phone by the window (qtkit_awake.h): a phone
 * playing one went dark before. */
void snurra_tile::hold_screen_awake(bool want) {
	if (want == (m_screen_kept && m_screen_kept->is_set())) return;
	if (!m_screen_kept) m_screen_kept = new qtkit_awake(qtkit_awake::what::screen, this);
	m_screen_kept->set(want, tr("Playing a film"));
}

void snurra_tile::set_quiet(bool quiet) {
	m_quiet = quiet;
	/* No timer for pictures where there is no picture. */
	if (quiet) {
		if (m_frames) m_frames->stop();
		return;
	}
	if (m_frames && (video_open() || m_full)) {
		m_frames->start();
		show_video_frame();
	}
	tick();
}

void snurra_tile::show_video_frame() {
	if (!m_video || m_quiet) return;
	/* Made as wide as it is shown -- the picture fitted in the drawer or
	 * on the full screen, the wider, in device pixels -- so it is drawn
	 * one to one. The view's width alone made a 4K film 3440 wide on a
	 * 3440 x 1440 screen, where it fills 2560, and every paint scaled it
	 * down again (the holder, 2026-11-13: full screen still poor). */
	const QSize film = m_video->size();
	auto fitted_width = [&film](const QWidget *view) {
		if (film.isEmpty()) return int(std::lround(view->width() * view->devicePixelRatioF()));
		const double width = std::min(double(view->width()), double(view->height()) * film.width() / film.height());
		return int(std::lround(width * view->devicePixelRatioF()));
	};
	/* Full screen over the player's window, on its screen, the drawer is
	 * covered: no frames are made for it, nor painted (the 264-wide
	 * picture cost a 4K film 9.5 ms a frame, 2026-12-22). */
	const bool covered = m_full && m_full->isVisible() && m_full->screen() == window()->screen();
	const bool drawer = m_view && video_open() && !covered;
	int shown = 0;
	if (drawer) shown = fitted_width(m_view);
	/* Full screen on the card, the frames carry their planes and a
	 * picture only as wide as the drawer and the screen ask (want_planes). */
	/* The drawer on the card takes the planes, and no picture beside. */
	m_drawer_planes = drawer && m_view->draws_planes();
	m_drawer_width = m_drawer_planes ? 0 : shown;
	if (m_full) shown = std::max(shown, fitted_width(m_full));
	m_view_width = shown;
	/* And the screen's, while it asks (picture_now). */
	if (snurra_clock_us() - m_asked_width_at < 1000000) shown = std::max(shown, m_asked_width);
	want_planes();
	if (shown > 0) m_video->set_shown_width(shown);
	const qint64 heard = qint64(snurra_frames_to_us(m_deck->position_at(snurra_clock_us()), m_deck->rate()));
	const qint64 picture = heard + m_sound_delay;
	const snurra_video_frame frame = m_video->frame_at(picture);
	if (frame.valid()) m_last_frame = frame;   /* frame_now's, given while the reader goes to a jump's time */
	const QString name = subtitles_name();
	std::vector<snurra_cue> cues;
	if (!name.isEmpty()) cues = m_subtitle_tracks[size_t(m_subtitle)]->at(picture - m_subtitle_delay);
	/* mplayer's o: where it is and how long, as h:mm:ss, while asked for. */
	QString clock;
	if (m_clock) {
		auto text = [](qint64 us) {
			const qint64 seconds = qMax<qint64>(0, us) / 1000000;
			return QStringLiteral("%1:%2:%3")
			        .arg(seconds / 3600)
			        .arg(seconds / 60 % 60, 2, 10, QLatin1Char('0'))
			        .arg(seconds % 60, 2, 10, QLatin1Char('0'));
		};
		clock = live() ? tr("%1 live").arg(text(heard)) : text(heard) + QStringLiteral(" / ") + text(m_state.duration_us);
	}
	if (m_view && !covered) {
		m_view->show_frame(frame);
		QImage other;
		const double amount = mix_in ? mix_in(other) : 0.0;
		m_view->show_mix(other, amount);
		m_view->show_cues(cues);
		m_view->show_clock(clock);
	}
	if (m_full) {
		static_cast<snurra_video_view *>(m_full.data())->show_frame(frame);
		static_cast<snurra_video_view *>(m_full.data())->show_cues(cues);
		static_cast<snurra_video_view *>(m_full.data())->show_clock(clock);
	}
}

/*
 * The picture now, for the screen and a crossing's mix: as wide as `width`
 * asks, where it says, and the last picture while the reader is on its way
 * to a time behind it -- a jump back, a loop come round -- as the tile's own
 * view keeps its last; empty, the screen went to its moving picture or to
 * black each time.
 */
QImage snurra_tile::picture_now(int width) {
	if (!m_video) return {};
	if (width > 0) {
		m_asked_width = width;
		m_asked_width_at = snurra_clock_us();
		m_video->set_shown_width(std::max(width, m_view_width));
		want_planes();
	}
	const qint64 heard = qint64(snurra_frames_to_us(m_deck->position_at(snurra_clock_us()), m_deck->rate()));
	const snurra_video_frame frame = m_video->frame_at(heard + m_sound_delay);
	/* Asked with no width -- a crossfade's other film -- where its views
	 * draw on the card and its frames carry no picture: one is asked of
	 * the frames that follow, as a crossfade's own view is small. */
	if (width <= 0 && frame.valid() && frame.image.isNull() && frame.planes) {
		m_asked_width = std::max(m_asked_width, 640);
		m_asked_width_at = snurra_clock_us();
		want_planes();
	}
	const QImage now = frame.image;
	if (!now.isNull()) m_last_picture = now;
	return now.isNull() ? m_last_picture : now;
}

snurra_video_frame snurra_tile::frame_now(int width) {
	if (!m_video) return {};
	m_screen_planes_at = snurra_clock_us();
	/* A layout given no planes is made as wide as it is shown. */
	if (width > 0) m_video->set_shown_width(std::max(width, m_view_width));
	want_planes();
	const qint64 heard = qint64(snurra_frames_to_us(m_deck->position_at(snurra_clock_us()), m_deck->rate()));
	const snurra_video_frame now = m_video->frame_at(heard + m_sound_delay);
	if (now.valid()) m_last_frame = now;
	return now.valid() ? now : m_last_frame;
}

/*
 * Whether the frames carry their planes, and how wide a picture beside
 * them, decided in one place for every view, so two do not take turns:
 * planes while the full-screen view draws them or the screen asked for
 * them in the last second (frame_now); a picture as wide as the drawer
 * shows it and as picture_now asked in the last second.
 */
void snurra_tile::want_planes() {
	if (!m_video) return;
	const qint64 now = snurra_clock_us();
	const bool full = m_full && static_cast<snurra_video_view *>(m_full.data())->draws_planes();
	const bool planes = full || m_drawer_planes || now - m_screen_planes_at < 1000000;
	int pictured = m_drawer_width;
	if (now - m_asked_width_at < 1000000) pictured = std::max(pictured, m_asked_width);
	m_planes_wanted = planes;
#if SNURRA_GL
	m_video->set_planes_wanted(planes, pictured, planes && snurra_video_gl_deep(), planes && snurra_video_gl_card_frames());
#else
	m_video->set_planes_wanted(planes, pictured);
#endif
}

/* No view draws the planes now, maybe: asked again. */
void snurra_tile::planes_no_more() {
	m_drawer_width = m_view && video_open() ? m_drawer_width : 0;
	want_planes();
}

void snurra_tile::set_full_screen(bool full) {
	m_full_wanted = full;
	if (full == bool(m_full) || !m_view) return;
	if (!full) {
		/* Gone from the screen at once, not when the loop next comes round. */
		m_full->hide();
		m_full->deleteLater();
		m_full = nullptr;
		planes_no_more();
		if (!video_open()) m_frames->stop();
		return;
	}
	snurra_video_view *view = new snurra_video_view;
	view->setAttribute(Qt::WA_DeleteOnClose);
	view->setWindowTitle(snurra_title_of(m_state.source));
	view->on_leave = [this] { set_full_screen(false); };
	view->on_key = [this](QKeyEvent *event) {
		emit touched(this);
		QCoreApplication::sendEvent(window(), event);
	};
	view->on_wheel = [this](int direction) { jump(direction, false); };
	view->set_corner(true, [this] { set_full_screen(false); });
	if (isSignalConnected(QMetaMethod::fromSignal(&snurra_tile::files_dropped))) {
		view->on_drop = [this](const QStringList &files) { emit files_dropped(files); };
		view->setAcceptDrops(true);
	}
	connect(this, &QObject::destroyed, view, &QObject::deleteLater);
	/* Closed by the window system rather than left: no frames for a
	 * picture nobody sees, where the drawer's is closed too. */
	connect(view, &QObject::destroyed, this, [this] {
		if (m_full) return;   /* another took its place */
		m_full_wanted = false;
		planes_no_more();
		if (!video_open()) m_frames->stop();
	});
	m_full = view;
	view->draw_on_card();
	view->hide_pointer_when_still();
	snurra_fill_over(view, this);
	m_frames->start();
	show_video_frame();
}

/* The waveform's peaks, read from a source of their own and handed over on
 * this thread -- to the waveform, which a queued call never reaches once it
 * has gone. From `bytes` when given, else from what the state names. */
void snurra_tile::read_peaks(std::shared_ptr<snurra_bytes> bytes) {
	/* As fine as a 4K screen is wide: 1024, stretched across a maximized
	 * window, drew each column two pixels and more (the holder,
	 * 2026-11-25, "not granular"). 16 KB a track, kept. */
	constexpr int COLUMNS = 4096;
	QPointer<snurra_waveform> waveform = m_waveform;
	auto piece = [waveform](int first, const std::vector<snurra_peak> &values) {
		QMetaObject::invokeMethod(
		        waveform, [waveform, first, values] {
			        if (waveform) waveform->set_peaks(COLUMNS, first, values);
		        },
		        Qt::QueuedConnection);
	};
	m_peaks.reset();   /* the last reader stopped before the next begins */
	/* A player in it: the waveform of its whole mix, as the deck plays it. */
	if (!m_state.player.empty()) {
		const std::vector<snurra_tile_state> player = m_state.player;
		const int rate = m_deck->rate();
		m_peaks = std::make_unique<snurra_peaks>(
		        [player, rate](std::function<bool()> stopped) { return snurra_open_timeline(player, rate, std::move(stopped)); },
		        COLUMNS, piece, rate);
		return;
	}
	if (bytes) m_peaks = std::make_unique<snurra_peaks>(std::move(bytes), m_state.source, m_deck->rate(), COLUMNS, piece);
	else m_peaks = std::make_unique<snurra_peaks>(m_state.sound_source(), m_deck->rate(), COLUMNS, piece, m_state.audio_track);
}

snurra_tile::~snurra_tile() {
	m_chapters_stop.store(true);
	if (m_chapters_reader.joinable()) m_chapters_reader.join();
	hold_screen_awake(false);
	m_peaks.reset();   /* before the deck can go: the waveform first */
	m_player_beats.reset();
	m_video.reset();   /* its reader, joined */
	m_beats.reset();
	m_sections.reset();
	delete m_full.data();
	/* Drawers a window took out are the tile's still, and go with it. */
	if (m_drawers_out) {
		delete m_above.data();
		delete m_controls.data();
	}
	for (const row_t &row : m_rows)
		if (row.lent) delete row.widget.data();
	m_deck_kept.reset();   /* done with it: the engine may delete it */
	if (m_owner) m_owner->retire(m_deck);
}

namespace {
double scratch_seconds = 0;
bool stems_on_decks = false;
bool history_on_decks = false;
}

void snurra_tile::set_scratch_seconds(double seconds) {
	scratch_seconds = std::max(0.0, seconds);
}

void snurra_tile::set_stems_on_decks(bool on) {
	stems_on_decks = on;
}

void snurra_tile::set_history_on_decks(bool on) {
	history_on_decks = on;
}

QString snurra_tile::stems_for(const snurra_tile_state &state) {
	if (state.audio_track >= 0 || !state.player.empty()) return {};
	const QString source = state.sound_source();
#ifdef CONFIG_SNURRA_STEMS
	if (!snurra_stem_names(source).isEmpty()) return source;
	return QFileInfo(source).isFile() ? snurra_separation::kept(source) : QString();
#else
	(void)source;
	return QString();   /* built without stems: a stem file plays as its mix */
#endif
}

snurra_deck::start_t snurra_tile::start_for(const snurra_tile_state &state, int rate) {
	snurra_deck::start_t start;
	start.history_seconds = scratch_seconds;
	start.source = state.sound_source();
	start.rate = rate;
	start.fallback_length = snurra_us_to_frames(state.duration_us, rate);
	start.anchor_frame = snurra_us_to_frames(state.position_now(state.sampled_at_us), rate);
	start.anchor_us = state.sampled_at_us;
	start.playing = state.playing;
	start.level = float(state.level) / 100;
	start.audio_track = state.audio_track;
#ifdef CONFIG_SNURRA_STEMS
	if (stems_on_decks) {
		start.stems = stems_for(state);
		/* Room for those it may yet be given: a file of this computer's,
		 * which can be separated while it plays (attach_stems). */
		start.stems_room = start.stems.isEmpty() && state.audio_track < 0 && state.player.empty()
		                   && QFileInfo(state.sound_source()).isFile();
	}
#endif
	start.end_frame = state.end_us > 0 ? snurra_us_to_frames(state.end_us, rate) : 0;
	if (!state.player.empty()) {
		const std::vector<snurra_tile_state> player = state.player;
		start.open = [player](int rate, std::function<bool()> interrupted) {
			return snurra_open_timeline(player, rate, std::move(interrupted));
		};
	}
	return start;
}

QWidget *snurra_tile::play_button() const {
	return m_play;
}

void snurra_tile::retire_deck_at(int64_t at_us) {
	if (!m_owner) return;
	m_owner->retire(m_deck, at_us);
	m_owner = nullptr;
}

snurra_tile *snurra_tile::embedded(snurra_engine &engine, const snurra_tile_state &state,
                                   std::shared_ptr<snurra_bytes> bytes, QWidget *parent,
                                   std::shared_ptr<snurra_bytes> peak_bytes, bool taking, const snurra_deck *after) {
	snurra_deck::start_t start = start_for(state, engine.rate());
	if (bytes) start.source = state.source;   /* a hint at the bytes' kind */
	start.bytes = std::move(bytes);
	start.held = start.anchored = taking && state.playing;
	start.after = after;
	snurra_tile *tile = new snurra_tile(state, engine.add(start), parent);
	tile->m_owner = &engine;
	/* A second read the host allows: the waveform's, the picture's and
	 * the beats', each on its own thread. */
	if (peak_bytes) {
		tile->read_peaks(peak_bytes);
		tile->read_video(state.controls, peak_bytes);
		tile->read_beats(peak_bytes);
	}
	return tile;
}

/* The deck's frames as the shared clock's microseconds, and back. */
static qint64 frames_to_us(int64_t frames, int rate) {
	return qint64(snurra_frames_to_us(frames, rate));
}

static int64_t us_to_frames(qint64 us, int rate) {
	return snurra_us_to_frames(us, rate);
}

snurra_tile_state snurra_tile::state() const {
	/* The deck's own exact pair rather than a moment of this one's
	 * choosing, which would be rounded to a frame (deck.h). */
	snurra_tile_state now = m_state;
	int64_t frame = 0;
	int64_t at = 0;
	int64_t advanced = 0;
	m_deck->last_rendered(frame, at, advanced);
	now.position_us = frames_to_us(frame, m_deck->rate());
	now.sampled_at_us = advanced > 0 ? at : snurra_clock_us();
	/* Which of a file's several sounds it plays. Of one alone it stays
	 * "the file's own choice": said as track 0, what is kept of it -- its
	 * beat, its loudness, its hot cues, by name and track -- was not found
	 * by whoever took the state (2026-12-10). */
	if (m_deck->audio_track() >= 0 && !m_deck->audio_tracks().isEmpty()) now.audio_track = m_deck->audio_track();
	/* Its stems as heard, where it has them; else as it was given them,
	 * for a deck that gets them later. Nothing where all are up. */
	if (const int count = m_deck->stem_count(); count > 0) {
		now.stem_levels.clear();
		bool any = false;
		for (int k = 0; k < count; ++k) {
			now.stem_levels << m_deck->stem_level(k);
			any = any || m_deck->stem_level(k) != 1.0f;
		}
		if (!any) now.stem_levels.clear();
	}
	return now;
}

void snurra_tile::step_frame() {
	if (!m_video || !m_video->has_video()) return;
	if (m_state.playing) request_playing(false);
	const qint64 picture = qint64(snurra_frames_to_us(m_deck->position_at(snurra_clock_us()), m_deck->rate())) + m_sound_delay;
	const snurra_video_frame shown = m_video->frame_at(picture);
	/* A little into the frame, not on its first microsecond: a position
	 * goes through frames of sound and back, and rounding it down by one
	 * would show the frame before. */
	seek(m_video->next_frame_after(shown.valid() ? shown.pts_us : picture) + 1000 - m_sound_delay);
}

void snurra_tile::seek(qint64 position_us) {
	snurra_motion::shared().wake("a tile moved");   /* whoever asked it: shown (motion.h) */
	/* A live stream has nowhere to go: its three-minute stand-in is not a
	 * length, and a seek would only restart the reader where it is. */
	if (live()) return;
	/* Bounded by the deck's length as it is now: the tile learns it at its
	 * next tick, and a host's seek the moment the length is said was put
	 * at 0 by the stand-in before it. */
	const int64_t length = m_deck->length();
	const qint64 duration = length > 0 ? frames_to_us(length, m_deck->rate()) : m_state.duration_us;
	if (m_grouped) {
		emit seek_requested(this, qBound<qint64>(0, position_us, duration));
		return;
	}
	const int64_t frame = us_to_frames(qBound<qint64>(0, position_us, duration), m_deck->rate());
	/* Out of a loop by hand: let be until played back into (keep_loop). */
	if (m_looping) {
		m_loop_left = frame < m_loop_from || frame >= m_loop_to;
		arm_loop();
	}
	/* Playing, as a window's group does (start_group_at): the old place on
	 * until a moment a lead ahead, and the new one taken as far on, so a
	 * jump of bars lands on the beat with no gap (a DJ player's decks). */
	/* To its end, or within the lead of it, the plain way: an anchored
	 * start there has no frame to lock onto, so its clock ran on past the
	 * end and it never ended (a host's lock-screen bar dragged to the
	 * end, 2026-12-27). */
	const bool to_end = length > 0 && frame + m_deck->rate() / 5 >= length;
	if (to_end && m_state.playing && m_owner)
		qCDebug(tile_log, "%s: sought to %lld of %lld frames, its end: not anchored", qPrintable(QFileInfo(m_state.source).fileName()), (long long)frame,
		        (long long)length);
	if (m_state.playing && m_owner && !to_end) {
		const qint64 now = snurra_clock_us();
		const qint64 at = now + m_owner->latency_us() + 50000;
		const int64_t on = int64_t(std::llround(double(us_to_frames(at - now, m_deck->rate())) * m_deck->tempo()));
		/* Into a loop: read from its start, so the deck holds it whole and
		 * turns it on the first pass, not a tick late (a saved loop's pad
		 * ran past its end by up to 150 ms before, 2 times in 5). */
		const bool into = m_looping && frame >= m_loop_from && frame < m_loop_to;
		m_deck->start_at(std::min(frame + on, us_to_frames(m_state.duration_us, m_deck->rate())), at, into ? m_loop_from : -1);
		/* The old place shows until then: a loop's keeper waits for it. */
		if (m_looping) m_loop_switch_us = at;
	} else {
		m_deck->seek(frame);
	}
	tick();
}

void snurra_tile::set_eq(float low_db, float mid_db, float high_db) {
	snurra_eq eq = m_state.eq;
	eq.set_part(0, low_db);
	eq.set_part(1, mid_db);
	eq.set_part(2, high_db);
	set_eq(eq);
}

void snurra_tile::set_eq(const snurra_eq &asked) {
	snurra_eq eq = asked;
	eq.splits = quint16((eq.splits | snurra_eq::THREE) & snurra_eq::TWELVE);
	/* A knob -24 to +6 dB or the kill; a shape, what drawing over a knob
	 * leaves, as far again either way. */
	for (float &db : eq.part) db = std::isnan(db) ? 0.0f : db < -24.0f ? SNURRA_EQ_KILL : std::min(db, 6.0f);
	for (float &db : eq.db) db = std::isnan(db) ? 0.0f : db <= SNURRA_EQ_KILL ? SNURRA_EQ_KILL : std::clamp(db, -54.0f, 30.0f);
	m_state.eq = eq;
	if (m_eq) m_eq->show_eq(eq);
	/* The knobs where the parts stand, not told back. */
	if (m_eq_knobs) {
		const QDial *knobs[3] = { m_eq_knobs->low, m_eq_knobs->mid, m_eq_knobs->high };
		for (int part = 0; part < 3; ++part) {
			QDial *knob = const_cast<QDial *>(knobs[part]);
			const int step = snurra_eq_knobs::step_of(eq.part[part]);
			if (knob->value() == step || knob->isSliderDown()) continue;
			const QSignalBlocker quiet(knob);
			knob->setValue(step);
		}
		m_eq_knobs->show_kills(eq.kill);
	}
	m_deck->set_eq(eq);
}

void snurra_tile::set_kill(int part, bool on) {
	snurra_eq eq = m_state.eq;
	eq.set_kill(part, on);
	set_eq(eq);
}

bool snurra_tile::mend_balance() {
	snurra_eq eq;
	if (!snurra_balance_mend(snurra_balance_known(snurra_known_scans(m_state.sound_source())), eq)) return false;
	set_eq(eq);
	return true;
}

bool snurra_tile::eq_by_itself() const { return !m_state.eq.flat() && m_state.eq == m_mended; }

void snurra_tile::keep_mend(const snurra_tile &before) {
	if (!before.eq_by_itself()) return;
	m_mend_looked = true;
	set_eq(before.state().eq);
	m_mended = m_state.eq;
}

void snurra_tile::mend_itself() {
	/* Asked many times a second as the next tune's deck is set: not known
	 * yet, it is asked of the scan again only after a while. */
	constexpr int AGAIN_MS = 2000;
	if (m_mend_looked || (m_mend_asked.isValid() && m_mend_asked.elapsed() < AGAIN_MS)) return;
	m_mend_asked.start();
	const QString source = m_state.sound_source();
	if (source.isEmpty()) return;
	if (!m_state.eq.flat()) {
		qCInfo(tile_log, "%s keeps the EQ set by hand: not mended", qUtf8Printable(source));
		m_mend_looked = true;
		return;
	}
	const snurra_balance balance = snurra_balance_known(snurra_known_scans(source));
	if (!balance.known) {
		qCDebug(tile_log, "%s has no balance known: not mended until its scan has it", qUtf8Printable(source));
		return;
	}
	m_mend_looked = true;
	snurra_eq eq;
	if (!snurra_balance_mend(balance, eq)) return;
	set_eq(eq);
	m_mended = m_state.eq;
}

namespace {
const QString MEND_KEY = QStringLiteral("decks/mend");
/* Read once: asked at every look at a deck. The GUI thread's. */
bool &each_mended() {
	static bool each = QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(MEND_KEY, false).toBool();
	return each;
}
}

bool snurra_tile::mends_each() {
	return each_mended();
}

/* Off is the default, and kept as nothing. */
void snurra_tile::set_mends_each(bool on) {
	each_mended() = on;
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	if (on) settings.setValue(MEND_KEY, true);
	else settings.remove(MEND_KEY);
}

void snurra_tile::add_mend_menu(QMenu &menu) {
	const snurra_balance balance = snurra_balance_known(snurra_known_scans(m_state.sound_source()));
	const QString amiss = snurra_balance_said(balance);
	QAction *mend = menu.addAction(!balance.known ? tr("Mend the balance: not known until the tune is scanned")
	                               : amiss.isEmpty() ? tr("Mend the balance: nothing to mend")
	                                                 : tr("Mend the balance: %1").arg(amiss));
	mend->setObjectName(QStringLiteral("snurra-mend"));
	mend->setEnabled(!amiss.isEmpty());
	connect(mend, &QAction::triggered, this, [this] { mend_balance(); });
	if (on_mixer()) {
		QAction *each = menu.addAction(tr("Mend each tune as it is loaded"));
		each->setObjectName(QStringLiteral("snurra-mend-each"));
		each->setCheckable(true);
		each->setChecked(mends_each());
		connect(each, &QAction::triggered, this, [](bool on) { set_mends_each(on); });
	}
	menu.addSeparator();
}

void snurra_tile::cue() {
	snurra_motion::shared().wake("a tile moved");   /* whoever asked it: shown (motion.h) */
	if (m_state.playing) {
		if (m_state.cue_us < 0) return;
		request_playing(false);
		seek(m_state.cue_us);
		return;
	}
	m_state.cue_us = frames_to_us(frame_now(), m_deck->rate());
	show_cue();
}

void snurra_tile::hot_cue(int index) {
	snurra_motion::shared().wake("a tile moved");   /* whoever asked it: shown (motion.h) */
	if (index < 0 || index >= HOT_CUES) return;
	if (m_hot_cues[index] < 0) {
		move_hot_cue(index);
		return;
	}
	if (m_hot_loops[index] <= 0 || m_grouped || !m_owner) {
		seek(m_hot_cues[index]);
		return;
	}
	/* A saved loop: there, and looping it. */
	if (!m_looping) slip_begin();
	m_loop_from = us_to_frames(m_hot_cues[index], m_deck->rate());
	m_loop_to = m_loop_from + std::max<int64_t>(1, us_to_frames(m_hot_loops[index], m_deck->rate()));
	if (length_frames() > 0) m_loop_to = std::min(m_loop_to, length_frames());
	m_looping = true;
	m_loop_in = -1;
	m_loop_switch_us = INT64_MIN;
	m_loop_left = false;
	seek(m_hot_cues[index]);
	show_loop();
}

void snurra_tile::move_hot_cue(int index) {
	if (index < 0 || index >= HOT_CUES) return;
	int64_t frame = frame_now();
	/* On the beat, as a DJ program's quantize: where the grid has one. */
	if (const snurra_beat_grid grid = beats_at(frame); grid.valid()) frame = std::max<int64_t>(0, std::llround(grid.first + std::round((double(frame) - grid.first) / grid.period) * grid.period));
	m_hot_loops[index] = 0;
	/* Set while a loop plays: the loop, saved, from its start. */
	if (m_looping && m_loop_to > m_loop_from) {
		frame = m_loop_from;
		m_hot_loops[index] = frames_to_us(m_loop_to - m_loop_from, m_deck->rate());
	}
	m_hot_cues[index] = frames_to_us(frame, m_deck->rate());
	keep_hot_cues();
	show_hot_cues();
}

void snurra_tile::clear_hot_cue(int index) {
	if (index < 0 || index >= HOT_CUES || m_hot_cues[index] < 0) return;
	m_hot_cues[index] = -1;
	m_hot_loops[index] = 0;
	m_hot_names[index].clear();
	m_hot_colours[index] = 0;
	keep_hot_cues();
	show_hot_cues();
}

void snurra_tile::set_hot_cue_name(int index, const QString &name) {
	if (index < 0 || index >= HOT_CUES || m_hot_cues[index] < 0) return;
	m_hot_names[index] = name.simplified().left(40);
	keep_hot_cues();
	show_hot_cues();
}

void snurra_tile::set_hot_cue_colour(int index, QRgb colour) {
	if (index < 0 || index >= HOT_CUES || m_hot_cues[index] < 0) return;
	m_hot_colours[index] = colour;
	keep_hot_cues();
	show_hot_cues();
}

/* The eight places, then their names, then their colours: what was kept
 * before there were names is the first eight alone. */
void snurra_tile::keep_hot_cues() {
	if (!QFileInfo(m_state.source).isFile() && !snurra_name_lasts(m_state.source)) return;
	snurra_hot_cues cues;
	for (int i = 0; i < HOT_CUES; ++i) cues[size_t(i)] = { m_hot_cues[i], m_hot_names[i], m_hot_colours[i], m_hot_loops[i] };
	snurra_keep_hot_cues(m_state.source, m_state.audio_track, cues);
	m_cues_found = false;
	m_cues_kept = true;
}

bool snurra_tile::finds_hot_cues() {
	return QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("cues/auto"), true).toBool();
}

void snurra_tile::set_finds_hot_cues(bool on) {
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	if (on) kept.remove(QStringLiteral("cues/auto"));
	else kept.setValue(QStringLiteral("cues/auto"), false);
}

void snurra_tile::find_hot_cues() {
	m_cues_asked = true;
	look_for_cues();
}

/* Cues from its parts: asked for by a hand, or a deck's pads shown with
 * none of them kept or found yet. */
bool snurra_tile::cues_wanted() const {
	return m_cues_asked || (m_cue_pads && !m_cues_kept && !m_cues_found && finds_hot_cues());
}

/* Its parts looked for, or taken from what was kept, where they are
 * wanted and there is all they need: for its cues, or for the decks'
 * lanes to colour. */
void snurra_tile::look_for_cues() {
	if (!m_state.player.empty() || m_sections || !m_beats_known) return;
	if (!cues_wanted() && !(m_parts_wanted && !m_structure)) return;
	const QString source = m_state.sound_source();
	if (!QFileInfo(source).isFile() && !snurra_name_lasts(source)) return;
	const int track = m_state.audio_track;
	snurra_structure found;
	if (snurra_cached_structure(source, track, m_grid, found)) {
		took_structure(found);
		return;
	}
	qCDebug(tile_beats_log, "%s: its parts looked for, for %s", qUtf8Printable(m_state.source), cues_wanted() ? "its cues" : "its lane");
	QPointer<snurra_tile> self = this;
	m_sections = std::make_unique<snurra_sections>(source, track, m_grid, [self](const snurra_structure &found) {
		QMetaObject::invokeMethod(
		        qApp, [self, found] {
			        if (!self) return;
			        self->m_sections.reset();
			        self->took_structure(found);
		        },
		        Qt::QueuedConnection);
	});
}

/* Its parts kept for the lanes, and its cues taken from them where they
 * are wanted now -- asked for while the parts were looked for for the
 * lane, as much as before. */
void snurra_tile::took_structure(const snurra_structure &found) {
	m_structure = std::make_shared<const snurra_structure>(found);
	qCDebug(tile_beats_log, "%s: %zu parts known, %s", qUtf8Printable(m_state.source), found.parts.size(), qUtf8Printable(found.pattern()));
	if (cues_wanted()) take_cues(snurra_cues_of(found));
}

/* What a person said of a scan (snurra_scanner::again, refuse), taken up
 * by who plays the tune: its beats and key read again, its parts found
 * again, and the cues snurra set by them; those set by hand stay. */
void snurra_tile::corrected(const QString &path, const QString &name) {
	if (path != m_state.sound_source() || !m_state.player.empty()) return;
	const bool beats = name == QLatin1String("beats"), parts = name == QLatin1String("sections");
	if (beats || parts) {
		m_structure.reset();
		if (m_cues_found && !m_cues_kept) {
			for (int i = 0; i < HOT_CUES; ++i) {
				m_hot_cues[i] = -1;
				m_hot_names[i].clear();
				m_hot_colours[i] = 0;
				m_hot_loops[i] = 0;
			}
			m_cues_found = false;
			show_hot_cues();
		}
	}
	qCDebug(tile_beats_log, "%s: its %s corrected by a person, and taken up here", qUtf8Printable(path), qUtf8Printable(name));
	if (beats || name == QLatin1String("key") || name == QLatin1String("year") || name == QLatin1String("genre")) read_beats(nullptr);
	else if (parts) look_for_cues();
}

void snurra_tile::want_parts() {
	if (m_parts_wanted) return;
	m_parts_wanted = true;
	look_for_cues();
}

const std::vector<snurra_section> &snurra_tile::parts() const {
	static const std::vector<snurra_section> none;
	return m_structure ? m_structure->parts : none;
}

QColor snurra_tile::colour_of_part(int kind) {
	if (kind < 0 || kind >= SNURRA_SECTION_KINDS) return QColor::fromRgba(CUE_BLUE);
	const QRgb own = colour_of_section(snurra_section_kind(kind));
	return QColor::fromRgba(own ? own : CUE_BLUE);
}

void snurra_tile::take_cues(const std::vector<snurra_section> &found) {
	const bool asked = m_cues_asked;
	m_cues_asked = false;
	/* One set by hand while they were looked for: the person's way. */
	if (!asked && m_cues_kept) return;
	const bool over = asked && m_cues_kept;
	const double beat_us = m_grid.valid() && m_grid.rate > 0 ? m_grid.period * 1e6 / m_grid.rate : 500000;
	int pad = 0;
	bool any = false;
	for (const snurra_section &one : found) {
		if (std::any_of(std::begin(m_hot_cues), std::end(m_hot_cues), [&](qint64 at) { return at >= 0 && std::abs(double(at - one.at_us)) < beat_us; })) continue;
		while (pad < HOT_CUES && m_hot_cues[pad] >= 0) ++pad;
		if (pad == HOT_CUES) break;
		m_hot_cues[pad] = one.at_us;
		m_hot_names[pad] = one.name();
		m_hot_colours[pad] = colour_of_section(one.kind);
		m_hot_loops[pad] = 0;
		any = true;
	}
	if (over) {
		if (any) keep_hot_cues();
	} else {
		m_cues_found = any;
	}
	show_hot_cues();
}

/* What can be done with a cue that is set. */
/* The loop's size, halved and doubled, and a loop by hand: a CDJ's
 * buttons, in a menu so a phone's deck keeps its width. */
void snurra_tile::loop_menu(const QPoint &at) {
	if (m_grouped || !m_owner) return;
	QMenu *menu = new QMenu(this);
	menu->setObjectName(QStringLiteral("snurra-loop-menu"));
	menu->setAttribute(Qt::WA_DeleteOnClose);
	if (static_cast<hot_pad *>(m_loop)->touch) menu->setStyleSheet(QStringLiteral("QMenu::item { padding: 7px 24px; }"));
	QAction *halve = menu->addAction(tr("Halve"));
	halve->setEnabled(m_loop_size > loop_smallest() || m_looping);
	connect(halve, &QAction::triggered, this, [this] { change_loop(-1); });
	QAction *twice = menu->addAction(tr("Double"));
	twice->setEnabled(m_loop_size < LOOP_LARGEST || m_looping);
	connect(twice, &QAction::triggered, this, [this] { change_loop(1); });
	menu->addSeparator();
	/* Slip, a mode: in the loop's menu, not a button of its own -- by the
	 * loop or the key lock, a phone's deck had no width for it, asking 428
	 * px of the 412 two decks have upright. */
	QAction *slipping = menu->addAction(tr("Slip"));
	slipping->setCheckable(true);
	slipping->setChecked(m_slip);
	slipping->setToolTip(tr("A loop, a hand on the record or a hot cue held, and let go, it plays on from where the track got to beneath"));
	connect(slipping, &QAction::toggled, this, &snurra_tile::set_slip);
	menu->addSeparator();
	connect(menu->addAction(tr("Loop in here")), &QAction::triggered, this, &snurra_tile::loop_in);
	QAction *out = menu->addAction(tr("Loop out here"));
	out->setEnabled(m_loop_in >= 0 || m_looping);
	connect(out, &QAction::triggered, this, &snurra_tile::loop_out);
	/* The jump's size here too: held, a jump repeats, so a finger has
	 * this menu for it. */
	QMenu *jumps = menu->addMenu(tr("Jump: %1").arg(jump_step(false)));
	jumps->setEnabled(m_grid.valid());
	for (int size = JUMP_SMALLEST; size <= JUMP_LARGEST; ++size) {
		QAction *one = jumps->addAction(beats_said(1 << size));
		one->setCheckable(true);
		one->setChecked(size == m_jump_size);
		connect(one, &QAction::triggered, this, [this, size] { set_jump_size(size); });
	}
	menu->addSeparator();
	for (int size = loop_smallest(); size <= LOOP_LARGEST; ++size) {
		const QString name = size >= 0 ? QString::number(1 << size) : QStringLiteral("1/%1").arg(1 << -size);
		QAction *one = menu->addAction(m_grid.valid() ? tr("%1 beats").arg(name) : loop_seconds(loop_frames(size)));
		one->setCheckable(true);
		one->setChecked(size == m_loop_size);
		connect(one, &QAction::triggered, this, [this, size] { set_loop_size(size); });
	}
	snurra_popup_menu(menu, this, at);
}

void snurra_tile::hot_cue_menu(int index, const QPoint &at) {
	QMenu *menu = new QMenu(this);
	menu->setObjectName(QStringLiteral("snurra-hot-cue-menu"));
	menu->setAttribute(Qt::WA_DeleteOnClose);
	if (static_cast<hot_pad *>(m_pad[index])->touch) menu->setStyleSheet(QStringLiteral("QMenu::item { padding: 7px 24px; }"));
	/* On every pad, set or not: the cues found by themselves. */
	auto finding = [this, menu] {
		QAction *find = menu->addAction(tr("Find cues in this track"));
		find->setObjectName(QStringLiteral("snurra-find-cues"));
		find->setToolTip(tr("The first beat, the drops, the breakdowns, the hook and the outro, on the pads still empty"));
		find->setEnabled(m_beats_known && !m_sections && !m_cues_found);
		connect(find, &QAction::triggered, this, &snurra_tile::find_hot_cues);
		QAction *always = menu->addAction(tr("Find them by itself"));
		always->setObjectName(QStringLiteral("snurra-find-cues-always"));
		always->setToolTip(tr("For every track that comes onto a deck with no cues of its own"));
		always->setCheckable(true);
		always->setChecked(finds_hot_cues());
		connect(always, &QAction::toggled, this, [this](bool on) {
			set_finds_hot_cues(on);
			look_for_cues();
		});
	};
	if (m_hot_cues[index] < 0) {
		finding();
		snurra_popup_menu(menu, this, at);
		return;
	}
	connect(menu->addAction(tr("Name...")), &QAction::triggered, this, [this, index] {
		snurra_ask_line(this, tr("Hot cue %1").arg(index + 1), tr("Its name:"), m_hot_names[index],
		                [this, index](const QString &name) { set_hot_cue_name(index, name); });
	});
	connect(menu->addAction(tr("Move here")), &QAction::triggered, this, [this, index] { move_hot_cue(index); });
	connect(menu->addAction(tr("Clear")), &QAction::triggered, this, [this, index] { clear_hot_cue(index); });
	menu->addSeparator();
	auto colour = [&](const QString &name, QRgb rgb) {
		QPixmap shown(16, 16);
		shown.fill(QColor::fromRgb(rgb ? rgb : HOT_CUE_COLOUR));
		QAction *one = menu->addAction(QIcon(shown), name);
		one->setCheckable(true);
		one->setChecked(m_hot_colours[index] == rgb);
		connect(one, &QAction::triggered, this, [this, index, rgb] { set_hot_cue_colour(index, rgb); });
	};
	colour(tr("Blue (default)"), 0);
	for (const auto &one : HOT_COLOURS) colour(QObject::tr(one.name), one.colour);
	menu->addSeparator();
	finding();
	snurra_popup_menu(menu, this, at);
}

void snurra_tile::set_waveform_colour(const QColor &colour) {
	m_waveform->set_colour(colour);
}

void snurra_tile::set_waveform_window(double from, double to) {
	const double seconds = double(m_state.duration_us) / 1e6;
	if (seconds <= 0 || to <= from) m_waveform->set_window(0, 0);
	else m_waveform->set_window(from / seconds, to / seconds);
}

void snurra_tile::set_hot_cue_pads(bool shown) {
	if (m_pads) m_pads->setVisible(shown);
	m_cue_pads = shown;
	look_for_cues();
}

int snurra_tile::stem_count() const {
	return m_deck ? m_deck->stem_count() : 0;
}

float snurra_tile::stem_level(int stem) const {
	return m_deck ? m_deck->stem_level(stem) : 1;
}

bool snurra_tile::stem_fx(int stem) const {
	return m_deck && m_deck->stem_fx(stem);
}

void snurra_tile::set_stem_fx(int stem, bool on) {
	if (!m_deck || stem < 0 || stem >= snurra_deck::STEMS) return;
	m_deck->set_stem_fx(stem, on);
	const QSignalBlocker quiet(m_stem_fx[stem]);
	m_stem_fx[stem]->setChecked(on);
}

void snurra_tile::set_stem_level(int stem, float level) {
	if (!m_deck || stem < 0 || stem >= snurra_deck::STEMS) return;
	m_deck->set_stem_level(stem, level);
	const QSignalBlocker quiet(m_stem[stem]);
	m_stem[stem]->setChecked(m_deck->stem_level(stem) > 0);
}

/* The row as the deck has it: its stems named as their file names them,
 * each lit as its level is -- a new deck's every one. */
void snurra_tile::show_stems() {
	const int count = m_deck ? m_deck->stem_count() : 0;
	if (count == m_stems_known && m_deck == m_stems_deck) return;
	m_stems_known = count;
	m_stems_deck = m_deck;
	/* Its stems come: as it was given them, from a deck or a window that
	 * had them down (tile_state.h). */
	for (int k = 0; k < count && k < m_state.stem_levels.size(); ++k) m_deck->set_stem_level(k, m_state.stem_levels.at(k));
	const QStringList names = count ? snurra_stem_names(stems_for(m_state)) : QStringList();
	for (int k = 0; k < snurra_deck::STEMS; ++k) {
		QString name = names.value(k, tr("Stem %1").arg(k + 1));
		if (!name.isEmpty()) name[0] = name[0].toUpper();
		const QSignalBlocker quiet(m_stem[k]);
		m_stem[k]->setText(name);
		m_stem[k]->setToolTip(tr("%1: heard while lit; off, the track plays without it").arg(name));
		m_stem[k]->setChecked(m_deck && m_deck->stem_level(k) > 0);
		m_stem[k]->setVisible(k < count);
		const QSignalBlocker quiet_fx(m_stem_fx[k]);
		m_stem_fx[k]->setToolTip(tr("%1 alone through the deck's effects; the rest of the track goes by them dry").arg(name));
		m_stem_fx[k]->setChecked(m_deck && m_deck->stem_fx(k));
#ifdef CONFIG_SNURRA_FX
		m_stem_fx[k]->setVisible(k < count);
#else
		m_stem_fx[k]->setVisible(false);   /* built without effects */
#endif
	}
	/* None yet: made from its file -- not a stem file's, not a player's
	 * -- where Demucs is here, or opened where they were kept. */
	const QString file = m_state.sound_source();
	const bool plain = count == 0 && m_state.player.empty() && QFileInfo(file).isFile() && snurra_stem_names(file).isEmpty();
#ifdef CONFIG_SNURRA_STEMS
	const bool kept = plain && !snurra_separation::kept(file).isEmpty();
	const bool makes = plain && (kept || !snurra_separation::program().isEmpty());
#else
	(void)plain;
	const bool kept = false, makes = false;   /* built without stems */
#endif
	/* A word, so the row keeps its room for the key; said whole in its
	 * name and tip. */
	m_make_stems->setText(tr("stems"));
	m_make_stems->setAccessibleName(kept ? tr("Open its stems") : tr("Make stems"));
	m_make_stems->setToolTip(kept ? tr("Its stems, made before: drums, bass, other and vocals, each heard or not")
	                              : tr("Separate it into drums, bass, other and vocals with Demucs (minutes); then each is heard or not, here"));
	m_make_stems->setVisible(makes);
	m_stems->setVisible(count > 0);
}

void snurra_tile::leading_beat(const QList<snurra_tile *> &tiles, int64_t &at_us, double &seconds) {
	at_us = 0;
	seconds = 0;
	float loudest = 0;
	for (snurra_tile *tile : tiles) {
		if (!tile->playing()) continue;
		const snurra_beat_grid grid = tile->beats_here();
		snurra_deck *sound = tile->deck();
		if (!grid.valid() || grid.rate <= 0 || sound->heard_gain() <= loudest) continue;
		loudest = sound->heard_gain();
		const int64_t now = snurra_clock_us();
		const double rate = std::max(1, sound->rate());
		const double tempo = std::max(0.25, double(sound->tempo()));
		/* The grid in the deck's frames, and where the deck is in it. */
		const double period = double(grid.period) * rate / grid.rate;
		const double first = double(grid.first) * rate / grid.rate;
		const double into = (double(sound->position_at(now)) - first) / period;
		seconds = period / rate / tempo;
		at_us = now - int64_t(std::llround((into - std::floor(into)) * seconds * 1e6));
	}
}

double snurra_tile::beat_phase(qint64 now) const {
	if (!m_deck) return std::nan("");
	const int64_t frame = m_deck->position_at(now);
	const snurra_beat_grid grid = beats_at(frame);
	if (!grid.valid() || grid.rate <= 0) return std::nan("");
	const double rate = std::max(1, m_deck->rate());
	const double into = (double(frame) * grid.rate / rate - grid.first) / grid.period;
	return into - std::floor(into);
}

double snurra_tile::beats_apart(const snurra_tile *other, qint64 now) const {
	double mine = beat_phase(now), theirs = other ? other->beat_phase(now) : std::nan("");
	if (std::isnan(mine) || std::isnan(theirs)) return std::nan("");
	/* One at twice the other's tempo is on it at each half beat. */
	const double faster = std::log2(other->beats_here().bpm() * double(other->tempo()) / (beats_here().bpm() * double(tempo())));
	if (faster > 0.5) mine *= 2;
	if (faster < -0.5) theirs *= 2;
	const double apart = mine - theirs;
	return apart - std::floor(apart + 0.5);
}

QStringList snurra_tile::row_names() {
	return { QStringLiteral("bar"),   QStringLiteral("waveform"), QStringLiteral("jump"),
		 QStringLiteral("position"), QStringLiteral("pads"), QStringLiteral("stems"), QStringLiteral("level"),
		 QStringLiteral("speed"), QStringLiteral("keys"), QStringLiteral("eq") };
}

void snurra_tile::lend_row(const QString &name, QBoxLayout *to) {
	for (row_t &row : m_rows) {
		if (row.name != name || !row.widget || !to || (row.lent && to->indexOf(row.widget) >= 0)) continue;
		/* Shown or hidden as the tile had it, wherever it goes. */
		const bool shown = !row.widget->isHidden();
		if (!row.lent) row.home->removeWidget(row.widget);
		row.lent = true;
		to->addWidget(row.widget, row.stretch);
		row.widget->setVisible(shown);
	}
}

void snurra_tile::take_row_back(const QString &name) {
	for (row_t &row : m_rows) {
		if (row.name != name || !row.widget || !row.lent) continue;
		row.lent = false;
		const bool shown = !row.widget->isHidden();
		row.widget->setParent(row.home->parentWidget());
		/* Where it was: before the first of those after it still there. */
		int at = row.home->count();
		bool after = false;
		for (QWidget *one : m_order) {
			if (one == row.widget) after = true;
			else if (after && one && row.home->indexOf(one) >= 0) {
				at = row.home->indexOf(one);
				break;
			}
		}
		row.home->insertWidget(at, row.widget, row.stretch);
		row.widget->setVisible(shown);
	}
}

void snurra_tile::show_hot_cues() {
	QList<double> at;
	QList<QRgb> colours;
	for (int i = 0; i < HOT_CUES; ++i) {
		colours << hot_cue_colour(i);
		at << (m_hot_cues[i] >= 0 && m_state.duration_us > 0 ? double(m_hot_cues[i]) / double(m_state.duration_us) : -1.0);
		if (m_pads && m_pad[i]) {
			/* A set one lit, as a controller's pad. */
			QFont font = m_pad[i]->font();
			font.setBold(m_hot_cues[i] >= 0);
			m_pad[i]->setFont(font);
			hot_pad *pad = static_cast<hot_pad *>(m_pad[i]);
			const bool set = m_hot_cues[i] >= 0;
			pad->name = m_hot_names[i];
			pad->colour = set ? QColor::fromRgb(hot_cue_colour(i)) : QColor();
			pad->loop = set && m_hot_loops[i] > 0;
			const QString called = m_hot_names[i].isEmpty() ? tr("Hot cue %1").arg(i + 1) : tr("Hot cue %1, %2").arg(i + 1).arg(m_hot_names[i]);
			pad->setToolTip(!set                 ? tr("Hot cue %1: set it here; set while a loop plays, it saves the loop").arg(i + 1)
			                : m_hot_loops[i] > 0 ? tr("%1, a saved loop: into it, looping; a right-click, or a finger held, to name, colour, move or clear it").arg(called)
			                                     : tr("%1: go to it; a right-click, or a finger held, to name, colour, move or clear it").arg(called));
			pad->update();
		}
	}
	m_waveform->set_hot_cues(at, colours);
}

/*
 * A beat loop (a DJ's): from the beat at or before where it is heard --
 * where it is, with no beat -- the loop's size long. Kept by keep_loop
 * each tick. Only on its own, as a DJ player's deck: in a window a seek
 * is the group's, and a loop there would move every lane.
 */
void snurra_tile::set_loop(bool on) {
	snurra_motion::shared().wake("a tile moved");   /* whoever asked it: shown (motion.h) */
	if (on && !m_looping) slip_begin();
	m_looping = on && !m_grouped && m_owner;
	if (!m_looping) slip_end();
	if (m_looping) {
		const int64_t frame = frame_now();
		int64_t from = frame;
		if (const snurra_beat_grid grid = beats_at(frame); grid.valid()) from = int64_t(std::llround(grid.first + std::floor((double(frame) - grid.first) / grid.period) * grid.period));
		m_loop_from = std::max<int64_t>(0, from);
		m_loop_to = m_loop_from + loop_frames(m_loop_size, m_loop_from);
		if (length_frames() > 0) m_loop_to = std::min(m_loop_to, length_frames());
		m_loop_switch_us = INT64_MIN;
		m_loop_left = false;
	}
	m_loop_in = -1;
	show_loop();
}

/* 2 to the size's power beats, or the jump's step (16 beats' worth)
 * scaled as far from 4. */
int64_t snurra_tile::loop_frames(int size, int64_t from) const {
	if (from < 0) from = frame_now();
	if (beats_at(from).valid()) return std::max<int64_t>(1, beats_on(from, std::ldexp(1.0, size)));
	return std::max<int64_t>(1, std::llround(std::ldexp(double(us_to_frames(jump_us(false), m_deck->rate())), size - 4)));
}

void snurra_tile::set_loop_size(int size) {
	size = std::clamp(size, loop_smallest(), LOOP_LARGEST);
	if (m_looping) {
		m_loop_to = m_loop_from + loop_frames(size, m_loop_from);
		if (length_frames() > 0) m_loop_to = std::min(m_loop_to, length_frames());
		m_loop_switch_us = INT64_MIN;
		into_loop();
	}
	m_loop_size = size;
	show_loop();
}

/* Halved or doubled: a loop running by hand, of any length, as it is --
 * within the smallest and largest a size gives. */
void snurra_tile::change_loop(int direction) {
	const int size = std::clamp(m_loop_size + (direction > 0 ? 1 : -1), loop_smallest(), LOOP_LARGEST);
	if (m_looping) {
		const int64_t now = m_loop_to - m_loop_from;
		int64_t length = std::clamp<int64_t>(direction > 0 ? now * 2 : now / 2, loop_frames(loop_smallest(), m_loop_from), loop_frames(LOOP_LARGEST, m_loop_from));
		if (length_frames() > 0) length = std::min(length, length_frames() - m_loop_from);
		if (length != now && length > 0) {
			m_loop_to = m_loop_from + length;
			m_loop_switch_us = INT64_MIN;
			into_loop();
		}
	}
	m_loop_size = size;
	show_loop();
}

/* The nearest beat, as a quantised deck's in and out. */
void snurra_tile::loop_in() {
	if (m_grouped || !m_owner) return;
	const int64_t frame = frame_now();
	int64_t in = frame;
	if (const snurra_beat_grid grid = beats_at(frame); grid.valid()) in = int64_t(std::llround(grid.first + std::round((double(frame) - grid.first) / grid.period) * grid.period));
	m_loop_in = std::max<int64_t>(0, in);
	show_loop();
}

void snurra_tile::loop_out() {
	if (m_grouped || !m_owner) return;
	const int64_t frame = frame_now();
	const int64_t from = m_loop_in >= 0 ? m_loop_in : m_looping ? m_loop_from : -1;
	if (from < 0) return;
	int64_t length = frame - from;
	if (const snurra_beat_grid grid = beats_at(from + length / 2); grid.valid()) length = beats_on(from, std::max(1.0, std::round(double(length) / grid.period)));
	if (length <= 0) return;
	if (!m_looping) slip_begin();
	m_loop_from = from;
	m_loop_to = from + length;
	if (length_frames() > 0) m_loop_to = std::min(m_loop_to, length_frames());
	m_looping = true;
	m_loop_in = -1;
	m_loop_switch_us = INT64_MIN;
	m_loop_left = false;
	into_loop();
	show_loop();
}

/* Past a loop's end made shorter -- or a beat's rounding up to the out
 * -- back as far into it as it was past its start, at a seek's lead. */
void snurra_tile::into_loop(bool escaped) {
	if (!m_looping || !m_owner) return;
	/* The deck turns its own loop, a shorter one too, the moment it is
	 * heard past the end; asked of it only where it could not. */
	if (deck_loops() && !escaped) return;
	if (deck_loops() && m_state.playing) {
		const qint64 at = snurra_clock_us() + m_owner->latency_us() + 50000;
		m_deck->start_at(m_loop_from, at);
		m_loop_switch_us = at;
		return;
	}
	const int64_t length = std::max<int64_t>(1, m_loop_to - m_loop_from);
	if (!m_state.playing) {
		const int64_t frame = frame_now();
		if (frame >= m_loop_to) m_deck->seek(m_loop_from + (frame - m_loop_from) % length);
		return;
	}
	const qint64 at = snurra_clock_us() + m_owner->latency_us() + 50000;
	const int64_t frame = m_deck->position_at(at);
	if (frame < m_loop_to) return;
	m_deck->start_at(m_loop_from + (frame - m_loop_from) % length, at);
	m_loop_switch_us = at;
}

void snurra_tile::set_slip(bool on) {
	m_slip = on && !m_grouped && m_owner;
	/* Off while slipping: it stays where it is heard, as let go of. */
	if (!m_slip) {
		m_slipping = false;
		m_cue_held = false;
	}
	show_loop();
}

int64_t snurra_tile::slip_frame() {
	if (!m_slipping) return -1;
	slip_advance();
	return int64_t(std::llround(m_slip_at));
}

void snurra_tile::slip_begin() {
	if (!m_slip || m_slipping || m_grouped || !m_owner) return;
	m_slip_at = double(frame_now());
	m_slip_us = snurra_clock_us();
	m_slipping = true;
}

/* On at the tempo while playing; called before the tempo or play moves. */
void snurra_tile::slip_advance() {
	if (!m_slipping) return;
	const qint64 now = snurra_clock_us();
	if (m_state.playing) m_slip_at += double(now - m_slip_us) * m_deck->rate() / 1e6 * double(m_deck->tempo());
	m_slip_us = now;
}

/* The last of its causes let go: back where the track has got to, a
 * seek's lead on, so it lands on its own beat with no gap. */
void snurra_tile::slip_end() {
	if (!m_slipping || m_looping || m_cue_held || m_deck->held_by_hand()) return;
	slip_advance();
	m_slipping = false;
	const int64_t length = length_frames();
	if (!m_state.playing || !m_owner) {
		m_deck->seek(std::max<int64_t>(0, std::llround(m_slip_at)));
		return;
	}
	const qint64 lead = m_owner->latency_us() + 50000;
	int64_t to = std::llround(m_slip_at + double(lead) * m_deck->rate() / 1e6 * double(m_deck->tempo()));
	if (length > 0) to = std::min(to, length - 1);
	m_deck->start_at(std::max<int64_t>(0, to), snurra_clock_us() + lead);
}

void snurra_tile::hold_by_hand(bool on) {
	if (on) {
		slip_begin();
		m_deck->hold(true);
	} else {
		m_deck->hold(false);
		slip_end();
	}
}

void snurra_tile::hot_cue_pressed(int index) {
	if (index < 0 || index >= HOT_CUES) return;
	/* A saved loop is gone into whether or not slip is on: held, it
	 * would leave it at once. */
	if (!m_slip || m_hot_cues[index] < 0 || m_hot_loops[index] > 0) {
		hot_cue(index);
		return;
	}
	slip_begin();
	m_cue_held = true;
	seek(m_hot_cues[index]);
}

void snurra_tile::hot_cue_released() {
	if (!m_cue_held) return;
	m_cue_held = false;
	slip_end();
}

/* Without a beat, a loop's length in seconds: "10 s", "0.31 s". */
QString snurra_tile::loop_seconds(int64_t frames) const {
	const double seconds = double(frames) / std::max(1, m_deck->rate());
	return tr("%1 s").arg(QString::number(seconds, 'g', seconds < 1 ? 2 : 3));
}

/* The button says the size -- "loop 16", "loop 1/4" -- or a loop's beats
 * when made by hand, and an in marked as "in". */
void snurra_tile::show_loop() {
	if (!m_loop) return;
	QString size;
	if (m_looping && m_grid.valid()) {
		const double beats = double(m_loop_to - m_loop_from) / beats_at((m_loop_from + m_loop_to) / 2).period;
		const double whole = std::round(beats);
		if (std::abs(beats - whole) < 0.01 && whole >= 1) size = QString::number(int(whole));
		/* Not for a loop of no length yet, as it is set: 1 / 0 (UBSan). */
		else if (beats > 0 && beats < 1 && std::abs(1 / beats - std::round(1 / beats)) < 0.01) size = QStringLiteral("1/%1").arg(int(std::round(1 / beats)));
		else size = QString::number(beats, 'f', 1);
	} else if (m_grid.valid()) {
		size = m_loop_size >= 0 ? QString::number(1 << m_loop_size) : QStringLiteral("1/%1").arg(1 << -m_loop_size);
	} else {
		size = loop_seconds(m_looping ? m_loop_to - m_loop_from : loop_frames(m_loop_size));
	}
	m_loop->blockSignals(true);
	m_loop->setChecked(m_looping);
	m_loop->blockSignals(false);
	m_loop->setText(m_loop_in >= 0 ? tr("loop in") : tr("loop %1").arg(size));
	/* Slip on, said on the loop's button underlined, its one place. */
	QFont font = m_loop->font();
	font.setUnderline(m_slip);
	m_loop->setFont(font);
	const QString unit = m_grid.valid() ? tr("%1 beats").arg(size) : size;
	/* Its name stays "Loop": a controller is learned onto it by that. */
	m_loop->setAccessibleName(tr("Loop"));
	m_loop->setAccessibleDescription(unit);
	m_loop->setToolTip(tr("Loop %1 from the beat just played; again, play on. The wheel, or a right-click or a finger held, for its size and a loop by hand").arg(unit));
	const double length = double(length_frames());
	if (m_looping && length > 0) m_waveform->set_loop(double(m_loop_from) / length, double(m_loop_to) / length);
	else if (m_loop_in >= 0 && length > 0) m_waveform->set_loop(double(m_loop_in) / length, double(m_loop_in) / length);
	else m_waveform->set_loop(0, 0);
	arm_loop();
}

/*
 * The way back to the loop's start, asked of the deck for the moment its
 * end will be heard -- the old place on until then, the start from then
 * (start_at), so it is seamless -- once each pass, when that moment is
 * within a seek's lead and a tick. Asked late, it goes back as far past
 * the start as it was past the end, so the beat holds.
 */
void snurra_tile::set_grouped(bool grouped) {
	m_grouped = grouped;
	if (m_loop) m_loop->setEnabled(!grouped);
	if (grouped && m_looping) set_loop(false);
	if (grouped && m_slip) set_slip(false);
	/* A window's tracks have their fades' handles: an arrangement's. */
	m_waveform->set_handles(grouped);
	/* And its trims' at the foot, and a range drawn with Shift: an
	 * arrangement's too, the window's to act on. */
	if (grouped) {
		m_waveform->on_trim = [this](bool start, double pixels, bool done, bool snap) { emit trim_requested(this, start, pixels, done, snap); };
		m_waveform->on_range = [this](double from_x, double to_x, bool done) { emit range_requested(this, from_x, to_x, done); };
		m_waveform->on_height = [this](double pixels, bool done) { emit height_requested(this, pixels, done); };
		m_waveform->on_cross = [this](double fraction, bool done) { emit cross_requested(this, qint64(std::llround(fraction * double(m_state.duration_us))), done); };
	} else {
		m_waveform->on_cross = nullptr;
		m_waveform->on_trim = nullptr;
		m_waveform->on_range = nullptr;
		m_waveform->on_height = nullptr;
	}
	m_waveform->update();
}

/* Its lane's look (sec 3b, "Lanes' heights"): the waveform as high as
 * asked, or as usual; folded, a strip a line high -- a finger's press on a
 * touch screen -- so a lane put aside takes little room. */
int snurra_tile::usual_wave_height() const {
	return m_waveform->fontMetrics().height() * 3;
}

int snurra_tile::folded_height() const {
	return qtkit_finger() ? snurra_tile::TOUCH : m_waveform->fontMetrics().height() + 8;
}

void snurra_tile::set_lane_look(int height, bool folded) {
	m_lane_height = std::max(0, height);
	m_lane_folded = folded;
	const int wanted = folded ? folded_height() : m_lane_height > 0 ? m_lane_height : usual_wave_height();
	if (m_waveform->height() == wanted && m_waveform->minimumHeight() == wanted) return;
	m_waveform->setFixedHeight(wanted);
	qCDebug(tile_log, "%s: its waveform %d px high%s", qPrintable(QFileInfo(m_state.source).fileName()), wanted, folded ? ", folded" : "");
}

int snurra_tile::wave_height() const {
	return m_waveform->height();
}

QRect snurra_tile::end_trim_reach() const {
	if (!m_waveform || !m_waveform->isVisible()) return {};
	const QRectF reach = m_waveform->end_trim_reach();
	if (reach.isEmpty()) return {};
	return reach.toAlignedRect().translated(m_waveform->mapTo(this, QPoint(0, 0)));
}

/* A start trimmed (sec 3b): where in its file the track begins, and the
 * waveform shown from there. */
void snurra_tile::set_from_us(qint64 us) {
	us = std::max<qint64>(0, us);
	if (us == m_state.from_us) return;
	qCDebug(tile_log, "%s: its start trimmed to %.3f s of its file", qPrintable(QFileInfo(m_state.source).fileName()), double(us) / 1e6);
	m_state.from_us = us;
	show_start();
	emit timing_changed(this);
}

void snurra_tile::show_start() {
	m_waveform->set_start(m_state.duration_us > 0 ? double(m_state.from_us) / double(m_state.duration_us) : 0);
}

/* What is shown of it, in microseconds: from its start, trimmed or not, to
 * its end. */
qint64 snurra_tile::shown_us() const {
	return std::max<qint64>(1, m_state.duration_us - m_state.from_us);
}

/*
 * A fade by its handle (snurra_waveform::on_fade), as envelope points: the
 * old fade's points taken away, and over the new one's length a quarter
 * sine from silence (or to it at the end), equal power, five points;
 * what the envelope has between the two fades stays.
 */
qint64 snurra_tile::fade_in_us() const {
	return qint64(m_waveform->fade_of(true) * double(shown_us()));
}

qint64 snurra_tile::fade_out_us() const {
	return qint64(m_waveform->fade_of(false) * double(shown_us()));
}

/* From its start shown -- a start trimmed -- to its end. */
void snurra_tile::set_fade(bool in, qint64 length_us) {
	const qint64 duration = m_state.duration_us;
	if (duration <= 0) return;
	const qint64 from = std::clamp<qint64>(m_state.from_us, 0, duration - 1);
	length_us = qBound<qint64>(0, length_us, duration - from);
	const double old = m_waveform->fade_of(in) * double(shown_us());
	QList<QPair<qint64, float>> kept;
	for (const auto &point : m_state.envelope) {
		const bool in_old = in ? double(point.first) <= double(from) + old + 1 : double(point.first) >= double(duration) - old - 1;
		const bool in_new = in ? point.first <= from + length_us : point.first >= duration - length_us;
		if (!(in_old && old > 0) && !in_new) kept << point;
	}
	QList<QPair<qint64, float>> made;
	constexpr int STEPS = 4;
	if (length_us > 0)
		for (int k = 0; k <= STEPS; ++k) {
			const double t = double(k) / STEPS;
			const qint64 at = in ? from + qint64(t * double(length_us)) : duration - length_us + qint64(t * double(length_us));
			made << qMakePair(at, float(in ? std::sin(M_PI / 2 * t) : std::cos(M_PI / 2 * t)));
		}
	QList<QPair<qint64, float>> all = in ? made + kept : kept + made;
	std::stable_sort(all.begin(), all.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
	qCDebug(tile_log, "%s: faded %s over %.2f s", qPrintable(QFileInfo(m_state.source).fileName()), in ? "in" : "out", double(length_us) / 1e6);
	set_envelope(all);
}

int snurra_tile::loop_smallest() const {
	return m_deck->history_frames() > 0 ? LOOP_SMALLEST : LOOP_SMALLEST_TICKED;
}

/* Three quarters of the history at most: what the deck reads ahead into it
 * and a period's frames need room besides. */
bool snurra_tile::deck_loops() const {
	return m_looping && m_deck->history_frames() > 0 && (m_loop_to - m_loop_from) * 4 < m_deck->history_frames() * 3;
}

/* The deck told where the loop is, or that there is none for it to keep:
 * after every change of the loop, and after a seek by hand out of it. */
void snurra_tile::arm_loop() {
	if (deck_loops() && !m_loop_left) m_deck->set_loop(m_loop_from, m_loop_to);
	else m_deck->set_loop(0, 0);
}

void snurra_tile::keep_loop() {
	if (!m_looping || !m_state.playing || !m_owner || m_deck->held_by_hand()) return;
	const qint64 now = snurra_clock_us();
	if (now < m_loop_switch_us + 10000) return;   /* this pass's is asked */
	const int64_t frame = m_deck->position_at(now);
	/* Kept by the deck: only where it says it went past the end, its
	 * history not yet holding it all -- the loop begun before a seek's
	 * place -- back to its very start, which the history then holds from. */
	if (deck_loops()) {
		if (frame >= m_loop_from && frame < m_loop_to && m_loop_left) {
			m_loop_left = false;
			arm_loop();
		} else if (frame >= m_loop_to && !m_loop_left && m_deck->loop_missed()) {
			/* Said by the deck, not read off a frame: one published just
			 * before the loop was halved reads past its new end. */
			into_loop(true);
		}
		return;
	}
	/* Outside it by a seek by hand, the person's choice: it plays on, and
	 * is caught again coming into it. Past its end otherwise -- a tick
	 * late on a loaded machine: a half-beat loop at 120 BPM got away 2
	 * times in 3 at a load of 40, and played on with the loop said to be
	 * on -- back into it, a glitch rather than a loop lost. */
	if (frame >= m_loop_from && frame < m_loop_to) m_loop_left = false;
	else if (frame >= m_loop_to && !m_loop_left) into_loop();
	if (frame < m_loop_from || frame >= m_loop_to) return;
	const double tempo = double(m_deck->tempo());
	const qint64 until_end = qint64(double(frames_to_us(m_loop_to - frame, m_deck->rate())) / tempo);
	const qint64 lead = m_owner->latency_us() + 50000;
	constexpr qint64 TICK = 100000;
	if (until_end > lead + TICK + 20000) return;
	const qint64 at = now + std::max(until_end, lead);
	const int64_t past = int64_t(std::llround(double(us_to_frames(at - now - until_end, m_deck->rate())) * tempo));
	m_deck->start_at(m_loop_from + past % std::max<int64_t>(1, m_loop_to - m_loop_from), at);
	m_loop_switch_us = at;
}

int snurra_tile::chapter_at(qint64 us) const {
	int found = -1;
	for (size_t i = 0; i < m_chapters.size(); ++i)
		if (m_chapters[i].start_us <= us + 1000) found = int(i);
	return found;
}

QString snurra_tile::chapter_title() const {
	return m_chapter_shown >= 0 ? m_chapters[size_t(m_chapter_shown)].title : QString();
}

/* mplayer's ! and @: the chapter before or after the one playing, from
 * its start; before the first, the track's start. */
void snurra_tile::step_chapter(int direction) {
	if (m_chapters.empty()) return;
	const int now = chapter_at(frames_to_us(frame_now(), m_deck->rate()));
	const int to = now + direction;
	if (to >= int(m_chapters.size())) return;
	seek(to < 0 ? 0 : m_chapters[size_t(to)].start_us);
}

void snurra_tile::show_chapters() {
	QList<double> starts;
	QStringList names;
	if (m_state.duration_us > 0)
		for (const snurra_chapter &chapter : m_chapters) {
			starts << double(chapter.start_us) / double(m_state.duration_us);
			names << chapter.title;
		}
	m_waveform->set_chapters(starts, names, double(m_state.duration_us) / 1e6);
}

void snurra_tile::show_cue() {
	m_waveform->set_cue(m_state.cue_us >= 0 && m_state.duration_us > 0 ? double(m_state.cue_us) / double(m_state.duration_us) : -1);
}

void snurra_tile::set_listen_available(bool available) {
	if (m_listen) m_listen->setVisible(available);
	fit_bar();
}

/* The title row only while something on it is: in a window, where the
 * window's bar has its buttons, it would be a gap above the waveform. */
void snurra_tile::fit_bar() {
	m_bar->setVisible(m_bar_shown || (m_listen && !m_listen->isHidden()));
}

void snurra_tile::set_show_heard(bool show) {
	if (m_heard) m_heard->setVisible(show);
}

void snurra_tile::set_listened(bool listened) {
	if (!m_listen) return;
	m_listen->blockSignals(true);
	m_listen->setChecked(listened);
	m_listen->blockSignals(false);
}

void snurra_tile::set_sync_available(bool available) {
	m_sync_available = available;
	if (m_sync) m_sync->setEnabled(m_grid.valid() && (m_grouped || m_sync_available));
	if (m_key_sync) m_key_sync->setEnabled((m_grid.key >= 0 || !m_grid.key_parts.empty()) && (m_grouped || m_sync_available));
}

/*
 * Sync (project.md sec 4): this tile's tempo set so its beat runs at the
 * leader's -- a grid's BPM at its tile's tempo; off by more than a DJ's
 * range, the double or the half is the beat meant, 87.5 and 175 being one
 * tempo -- and how far its phase is from the leader's now, the shorter way
 * round, for the caller to bend out. 0 where either has no beat.
 */
namespace {
/* The choice as last read, and when: each deck's head asks ten times a
 * second, and a QSettings made for each was a sixth of what the GUI thread
 * did with the decks idle (simpleperf, the emulator, 2026-12-28). Read
 * again after a second, for another snurra's choice. */
struct sync_kept_t {
	QString value;
	bool holds = false;
	QElapsedTimer read;
};
sync_kept_t &sync_kept() {
	static sync_kept_t kept;   /* the GUI thread's */
	return kept;
}
}

snurra_tile::sync_t snurra_tile::chosen_sync() {
	sync_kept_t &kept = sync_kept();
	if (!kept.read.isValid() || kept.read.elapsed() > 1000) {
		const QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
		kept.value = settings.value(QStringLiteral("decks/sync")).toString();
		kept.holds = settings.value(QStringLiteral("decks/sync_holds"), false).toBool();
		kept.read.start();
	}
	return kept.value == QLatin1String("tempo") ? sync_tempo : kept.value == QLatin1String("place") ? sync_place : sync_all;
}

void snurra_tile::choose_sync(sync_t sync) {
	sync_kept().read.invalidate();
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	if (sync == sync_all) settings.remove(QStringLiteral("decks/sync"));
	else settings.setValue(QStringLiteral("decks/sync"), sync == sync_tempo ? QStringLiteral("tempo") : QStringLiteral("place"));
}

/* On a button, a word as short as "sync". */
QString snurra_tile::sync_said(sync_t sync, bool button) {
	if (button) return sync == sync_tempo ? tr("bpm") : sync == sync_place ? tr("beat") : tr("sync");
	return sync == sync_tempo ? tr("Sync the tempo only") : sync == sync_place ? tr("Sync the place in the beat only") : tr("Sync the tempo and the place in the beat");
}

void snurra_tile::sync_menu(QWidget *over, const QPoint &at) {
	QMenu menu(over);
	menu.setObjectName(QStringLiteral("snurra-sync-menu"));
	for (const sync_t one : { sync_all, sync_tempo, sync_place }) {
		QAction *action = menu.addAction(sync_said(one, false));
		action->setCheckable(true);
		action->setChecked(one == chosen_sync());
		connect(action, &QAction::triggered, this, [this, one] {
			choose_sync(one);
			request_sync();
		});
	}
	/* In a window's lanes a sync moves the lane, for good. */
	if (!m_grouped) {
		menu.addSeparator();
		QAction *hold = menu.addAction(tr("Hold it until pressed again"));
		hold->setCheckable(true);
		hold->setChecked(sync_holds());
		connect(hold, &QAction::triggered, this, [](bool on) { set_sync_holds(on); });
	}
	snurra_exec_menu(&menu, over, at);
}

bool snurra_tile::sync_holds() {
	chosen_sync();
	return sync_kept().holds;
}

void snurra_tile::set_sync_holds(bool holds) {
	sync_kept().read.invalidate();
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	if (holds) settings.setValue(QStringLiteral("decks/sync_holds"), true);
	else settings.remove(QStringLiteral("decks/sync_holds"));
}

void snurra_tile::set_sync_held(bool held) {
	if (m_sync_held == held) return;
	m_sync_held = held;
	if (m_sync) snurra_show_active(m_sync, held);
}

void snurra_tile::start_on_beat_of(const snurra_tile *leader, qint64 ahead_us) {
	const snurra_beat_grid mine = beats_here();
	if (!leader || !mine.valid() || !leader->beats_here().valid()) {
		set_playing(true);
		return;
	}
	const snurra_beat_grid theirs = leader->beats_here();
	const int rate = leader->deck()->rate();
	const qint64 at = snurra_clock_us();
	const double into = (double(leader->deck()->position_at(at)) - theirs.first) / theirs.period;
	const double beat = theirs.period / rate / std::max(0.01, double(leader->tempo()));
	start_on_beat(at - qint64((into - std::floor(into)) * beat * 1e6), beat, ahead_us);
}

void snurra_tile::start_on_beat(int64_t at_us, double seconds, qint64 ahead_us) {
	const snurra_beat_grid mine = beats_here();
	const int64_t frame = frame_now();
	if (!mine.valid() || seconds <= 0) {
		set_playing(true);
		return;
	}
	/* Its next beat on one of theirs, or at twice their tempo between two
	 * of them: `own` its beat as heard, at half theirs two of them long. */
	const double beats = (double(frame) - mine.first) / mine.period, into = beats - std::floor(beats);
	const double own = mine.period / std::max(1, mine.rate) / std::max(0.01, double(tempo()));
	const double turn = std::min(seconds, beat_meant(seconds, mine));
	const double place = double(at_us) / 1e6 - (into > 0 ? 1 - into : 0) * own;
	const double soonest = double(snurra_clock_us() + ahead_us) / 1e6;
	const double at = place + std::max(0.0, std::ceil((soonest - place) / turn)) * turn;
	play_from(frame, qint64(std::llround(at * 1e6)));
}

qint64 snurra_tile::match_beat_of(const snurra_tile *leader, bool tempo_too) {
	if (!leader || !leader->beats_here().valid()) return 0;
	const snurra_beat_grid theirs = leader->beats_here();
	const int64_t now = snurra_clock_us();
	const double phase = leader->beat_phase(now), beat = 60 / theirs.bpm() / std::max(0.01, double(leader->tempo()));
	if (std::isnan(phase)) return 0;
	/* To the hair: a deck's beat is known so, and three in ten thousand
	 * off is 18 ms in a minute. */
	return qint64(std::llround(double(match_beat(now - int64_t(phase * beat * 1e6), beat, tempo_too, 1e-6)) * tempo()));
}

void snurra_tile::set_playing(bool playing) {
	/* However it was asked -- a key, a controller, the session's button,
	 * a train's next tune -- what shows it looks again. */
	snurra_motion::shared().wake(playing ? "a tile plays" : "a tile stops");
	slip_advance();
	const bool was = m_state.playing;
	m_state.playing = playing;
	m_deck->set_playing(playing);
	for (QToolButton *button : { m_play, m_bar_play }) {
		if (!button) continue;
		button->blockSignals(true);
		button->setChecked(playing);
		button->blockSignals(false);
		button->setIcon(style()->standardIcon(playing ? QStyle::SP_MediaPause : QStyle::SP_MediaPlay));
		button->setAccessibleName(playing ? tr("Pause") : tr("Play"));
	}
	if (was != playing) emit playing_changed(this, playing);
}

/* Made on first asking, into the title row before the controls' handle;
 * a tile that never asks has none. */
void snurra_tile::set_play_in_bar(bool shown) {
	m_play_in_bar = shown;
	if (shown && !m_bar_play) {
		m_bar_play = new QToolButton(this);
		m_bar_play->setObjectName(QStringLiteral("snurra-bar-play"));
		m_bar_play->setAutoRaise(true);
		m_bar_play->setCheckable(true);
		m_bar_play->setChecked(m_state.playing);
		m_bar_play->setIcon(style()->standardIcon(m_state.playing ? QStyle::SP_MediaPause : QStyle::SP_MediaPlay));
		m_bar_play->setAccessibleName(m_state.playing ? tr("Pause") : tr("Play"));
		connect(m_bar_play, &QToolButton::toggled, this, &snurra_tile::request_playing);
		QBoxLayout *top = qobject_cast<QBoxLayout *>(m_bar->layout());
		const int at = top ? top->indexOf(m_pull) : -1;
		if (at >= 0) top->insertWidget(at, m_bar_play);
	}
	if (m_bar_play) m_bar_play->setVisible(shown && !m_state.controls);
}

void snurra_tile::request_playing(bool playing) {
	if (!m_grouped) {
		set_playing(playing);
		return;
	}
	/* The button shows what is, not what was asked, until the group says. */
	m_play->blockSignals(true);
	m_play->setChecked(m_state.playing);
	m_play->blockSignals(false);
	emit play_requested(this, playing);
}

void snurra_tile::play_from(int64_t frame, qint64 at_us) {
	snurra_motion::shared().wake("a tile moved");   /* whoever asked it: shown (motion.h) */
	m_deck->fade(0, 0, 1, 1);
	m_deck->start_at(frame, at_us);   /* before playing: deck.h */
	set_playing(true);
	tick();
}

void snurra_tile::hold_at(int64_t frame) {
	set_playing(false);
	m_deck->fade(0, 0, 1, 1);
	m_deck->seek(frame);
	tick();
}

void snurra_tile::set_envelope(const QList<QPair<qint64, float>> &points) {
	m_state.envelope = points.mid(0, snurra_deck::ENVELOPE_POINTS);
	snurra_deck::envelope_t frames;
	for (const auto &point : m_state.envelope)
		frames.emplace_back(us_to_frames(point.first, m_deck->rate()), qBound(0.0f, point.second, 1.0f));
	m_deck->set_envelope(frames);
	show_envelope();
}

static_assert(int(SNURRA_AUTOMATIONS) == int(snurra_deck::AUTOMATIONS), "the state's curves are the deck's");

/* Its automation: kept as given, in order and in bounds, and heard by its
 * deck in its own frames. */
void snurra_tile::set_automation(int curve, const QList<QPair<qint64, float>> &points) {
	if (curve < 0 || curve >= SNURRA_AUTOMATIONS) return;
	QList<QPair<qint64, float>> kept;
	for (const auto &point : points) {
		if (kept.size() >= snurra_deck::ENVELOPE_POINTS) break;
		if (!kept.isEmpty() && point.first < kept.last().first) continue;
		kept << qMakePair(std::max<qint64>(0, point.first), snurra_automation_bounded(curve, point.second));
	}
	if (kept == m_state.automation[curve]) return;
	m_state.automation[curve] = kept;
	snurra_deck::envelope_t frames;
	for (const auto &point : kept) frames.emplace_back(us_to_frames(point.first, m_deck->rate()), point.second);
	m_deck->set_automation(curve, frames);
	qCDebug(tile_log, "%s: its automation %d has %lld points", qPrintable(QFileInfo(m_state.source).fileName()), curve, (long long)kept.size());
	/* The colour's curve is played by the deck while it has points, by the
	 * knob's own hand otherwise: given back to the knob as it stands. */
	if (curve == SNURRA_AUTO_COLOUR) {
#ifdef CONFIG_SNURRA_FX
		if (!kept.isEmpty() && m_colour != colour_filter) m_deck->fx(snurra_deck::COLOUR_UNIT);
#endif
		qCDebug(tile_log, "%s: its colour effect played by %s", qPrintable(QFileInfo(m_state.source).fileName()),
		        kept.isEmpty() ? "the knob" : "its curve and the knob");
		set_filter(m_knob);
	}
	if (curve == m_curve_shown) show_automation();
}

void snurra_tile::set_pencil(bool on) {
	m_waveform->set_pencil(on);
}

bool snurra_tile::pencil() const {
	return m_waveform->pencil();
}

void snurra_tile::set_pencil_shape(int shape) {
	m_waveform->set_pencil_shape(shape >= 0 && shape < PENCIL_SHAPES ? shape : int(PENCIL_HAND));
}

int snurra_tile::pencil_shape() const {
	return m_waveform->pencil_shape();
}

QMenu *snurra_tile::add_pencil_shapes(QMenu *menu, std::function<int()> now, std::function<void(int)> chosen) {
	QMenu *shapes = menu->addMenu(tr("The pencil draws"));
	shapes->setObjectName(QStringLiteral("snurra-pencil-shapes"));
	const QString said[PENCIL_SHAPES] = { tr("What the hand draws"), tr("A ramp, from the press to the release"), tr("A saw, one to each step of the snap"),
		                                  tr("A sine, one to each step of the snap"), tr("A square, one to each step of the snap") };
	for (int shape = 0; shape < PENCIL_SHAPES; ++shape) {
		QAction *one = shapes->addAction(said[shape]);
		one->setObjectName(QStringLiteral("snurra-pencil-shape-%1").arg(shape));
		one->setCheckable(true);
		connect(one, &QAction::triggered, shapes, [chosen, shape] { chosen(shape); });
	}
	connect(shapes, &QMenu::aboutToShow, shapes, [shapes, now] {
		const int ticked = now();
		const QList<QAction *> all = shapes->actions();
		for (int shape = 0; shape < all.size(); ++shape) all.at(shape)->setChecked(shape == ticked);
	});
	return shapes;
}

QString snurra_tile::curve_name(int which) {
	/* The lane strip's words, where they were first said. */
	auto said = [](const char *text, const char *about) { return QCoreApplication::translate("snurra_lane_strip", text, about); };
	switch (which) {
	case CURVE_LEVEL: return said("Level", "a lane's curve");
	case SNURRA_AUTO_LOW: return said("Low", "a lane's curve: the EQ's");
	case SNURRA_AUTO_MID: return said("Mid", "a lane's curve: the EQ's");
	case SNURRA_AUTO_HIGH: return said("High", "a lane's curve: the EQ's");
	case SNURRA_AUTO_FILTER: return said("Filter", "a lane's curve");
	case SNURRA_AUTO_LANE_LEVEL: return said("Lane level", "a lane's curve: its strip's level");
	case SNURRA_AUTO_PAN: return said("Pan", "a lane's curve: its strip's pan");
	case SNURRA_AUTO_MUTE: return said("Mute", "a lane's curve: its strip's mute");
	case SNURRA_AUTO_COLOUR: return said("Colour FX", "a lane's curve: the knob's colour effect");
	default: return said("None", "a lane's curve");
	}
}

double snurra_tile::curve_height(int curve, float value) {
	switch (curve) {
	case SNURRA_AUTO_LANE_LEVEL: return std::clamp(double(value), 0.0, 1.0);
	/* Heard at the top, as the strip's M is lit when it is not. */
	case SNURRA_AUTO_MUTE: return value >= 0.5f ? 0.0 : 1.0;
	case SNURRA_AUTO_FILTER:
	case SNURRA_AUTO_PAN:
	case SNURRA_AUTO_COLOUR: return (std::clamp(double(value), -1.0, 1.0) + 1) / 2;
	default: break;
	}
	if (value <= SNURRA_EQ_KILL) return 0;
	return 0.02 + 0.98 * (std::clamp(double(value), -24.0, 6.0) + 24) / 30;
}

float snurra_tile::curve_value(int curve, double height) {
	height = std::clamp(height, 0.0, 1.0);
	if (curve == SNURRA_AUTO_FILTER || curve == SNURRA_AUTO_PAN || curve == SNURRA_AUTO_COLOUR) {
		/* Near the middle is the middle: none, exactly. */
		const double position = 2 * height - 1;
		return std::abs(position) < 0.02 ? 0.0f : float(position);
	}
	/* The top is the whole of the strip's level, so a point put back
	 * there lands. */
	if (curve == SNURRA_AUTO_LANE_LEVEL) return height > 0.98 ? 1.0f : float(height);
	if (curve == SNURRA_AUTO_MUTE) return height < 0.5 ? 1.0f : 0.0f;
	if (height < 0.02) return SNURRA_EQ_KILL;
	const double db = -24 + (height - 0.02) / 0.98 * 30;
	/* Within a quarter dB of none is none, so a point put back lands. */
	return std::abs(db) < 0.25 ? 0.0f : float(db);
}

void snurra_tile::show_curve(int which) {
	if (which < CURVE_NONE || which >= SNURRA_AUTOMATIONS) which = CURVE_NONE;
	if (which == m_curve_shown) return;
	m_curve_shown = which;
	qCDebug(tile_log, "%s: shows %s", qPrintable(QFileInfo(m_state.source).fileName()),
	        which == CURVE_NONE ? "no curve" : which == CURVE_LEVEL ? "its level" : "a curve of its automation");
	show_automation();
	m_waveform->set_editing(which != CURVE_NONE || (m_shape && m_shape->isChecked()));
}

/* The curve shown, as heights on its waveform. */
void snurra_tile::show_automation() {
	if (m_curve_shown < 0) {
		m_waveform->set_curve(-1, {}, 0, false);
		return;
	}
	QList<QPointF> points;
	if (m_state.duration_us > 0)
		for (const auto &point : m_state.automation[m_curve_shown])
			points << QPointF(double(point.first) / double(m_state.duration_us), curve_height(m_curve_shown, point.second));
	m_waveform->set_curve(m_curve_shown, points, curve_height(m_curve_shown, snurra_automation_neutral(m_curve_shown)),
	                      snurra_automation_steps(m_curve_shown));
}

void snurra_tile::set_overlap_us(qint64 us) {
	m_state.overlap_us = us < 0 ? -1 : us;
	emit timing_changed(this);
}

void snurra_tile::set_hand_faded(bool faded) {
	m_state.hand_faded = faded;
	emit timing_changed(this);
}

void snurra_tile::set_end_us(qint64 us) {
	m_state.end_us = us < 0 ? -1 : us;
	m_deck->set_end(us < 0 ? 0 : us_to_frames(us, m_deck->rate()));
	tick();
	emit timing_changed(this);
}

void snurra_tile::set_lane_start_us(qint64 us) {
	m_state.lane_start_us = qMax<qint64>(0, us);
	emit timing_changed(this);
	/* To a tenth: a start on a beat is finer than a second. */
	const qint64 tenths = (m_state.lane_start_us + 50000) / 100000;
	m_waveform->set_note(m_state.lane_start_us > 0 ? QStringLiteral("+%1:%2.%3")
	                                                         .arg(tenths / 600)
	                                                         .arg(tenths / 10 % 60, 2, 10, QLatin1Char('0'))
	                                                         .arg(tenths % 10)
	                                               : QString());
}

void snurra_tile::set_cross_end(qint64 end_us) {
	m_waveform->set_cross_end(end_us < 0 || m_state.duration_us <= 0 ? -1.0 : std::clamp(double(end_us) / double(m_state.duration_us), 0.0, 1.0));
}

qint64 snurra_tile::cross_end_us() const {
	const double end = m_waveform->cross_end();
	return end < 0 ? -1 : qint64(std::llround(end * double(m_state.duration_us)));
}

void snurra_tile::set_crossfade(double in, double out) {
	m_crossfade = qMakePair(in, out);
	m_waveform->set_crossfade(in, out);
}

/* The title's tooltip: the whole of it, which the row may cut, and the
 * source it names where that says more. */
void snurra_tile::tip_title() {
	const QString whole = m_title->text();
	m_title->setToolTip(whole == m_state.source ? whole : whole + QLatin1Char('\n') + m_state.source);
}

void snurra_tile::set_lane_silenced(bool silenced) {
	if (silenced == m_lane_silenced) return;
	m_lane_silenced = silenced;
	m_waveform->set_silenced(silenced);
}

/* On the waveform, as fractions of the track: again whenever its length
 * becomes known, since a fraction of a length not yet said means nothing. */
void snurra_tile::show_envelope() {
	QList<QPointF> points;
	if (m_state.duration_us > 0)
		for (const auto &point : m_state.envelope)
			points << QPointF(double(point.first) / double(m_state.duration_us), point.second);
	m_waveform->set_envelope(points);
}

/* m:ss, or h:mm:ss from an hour, as a player's clock reads. */
QString snurra_tile::clock_text(qint64 us) {
	const qint64 seconds = qMax<qint64>(0, us) / 1000000;
	const qint64 h = seconds / 3600;
	const qint64 m = seconds / 60 % 60;
	const qint64 s = seconds % 60;
	if (h > 0) return QStringLiteral("%1:%2:%3").arg(h).arg(m, 2, 10, QLatin1Char('0')).arg(s, 2, 10, QLatin1Char('0'));
	return QStringLiteral("%1:%2").arg(m).arg(s, 2, 10, QLatin1Char('0'));
}

QString snurra_tile::drawer_style(const QString &name) {
	return QStringLiteral("#%1 { background: palette(window); border: 1px solid palette(mid); border-radius: 3px; }")
	        .arg(name);
}

void snurra_tile::take_drawers_out() {
	if (m_drawers_out) return;
	m_drawers_out = true;
	m_column->removeWidget(m_above);
	m_column->removeWidget(m_controls);
}

const char *snurra_tile::colour_word(int colour) {
	static const char *const words[COLOURS] = { "filter", "space", "dub_echo", "noise", "crush", "sweep", "pitch" };
	return colour >= 0 && colour < COLOURS ? words[colour] : "filter";
}

QString snurra_tile::colour_name(int colour) {
	const QString names[COLOURS] = { tr("filter"), tr("space"), tr("dub echo"), tr("noise"), tr("crush"), tr("sweep"), tr("pitch") };
	return colour >= 0 && colour < COLOURS ? names[colour] : names[0];
}

int snurra_tile::chosen_colour() {
	const QString word = QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("mixer/color_fx")).toString();
	for (int colour = 0; colour < COLOURS; ++colour)
		if (word == QLatin1String(colour_word(colour))) return colour;
	return -1;
}

void snurra_tile::choose_colour(int colour) {
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	if (colour >= 0 && colour < COLOURS) settings.setValue(QStringLiteral("mixer/color_fx"), QLatin1String(colour_word(colour)));
	else settings.remove(QStringLiteral("mixer/color_fx"));
}

void snurra_tile::set_colour(int colour) {
	colour = colour >= 0 && colour < COLOURS ? colour : colour_filter;
#ifndef CONFIG_SNURRA_FX
	colour = colour_filter;   /* built without effects: a filter only */
#endif
	if (colour == m_colour) return;
	/* The old one let go -- an echo or a room rings out -- and the knob,
	 * where it stands, given to the new. */
	if (m_colour == colour_filter) m_deck->set_filter(0);
#ifdef CONFIG_SNURRA_FX
	else m_deck->fx(snurra_deck::COLOUR_UNIT).set_on(false);
#endif
	m_colour = colour;
	if (m_filter_knob)
		m_filter_knob->setToolTip(colour == colour_filter ? tr("Filter: left cuts the highs, right the lows; held and moved up or down; a double-click puts it back")
		                                                  : tr("%1: more of it either way from the middle; a double-click puts it back").arg(colour_name(colour)));
	set_filter(m_knob);
}

/*
 * Either way from the middle, as far in as the knob is turned: a scene's
 * amount (fx.h), the sound untouched at none of it. A step either side
 * of the middle is none, as a controller's knob is caught there.
 */
void snurra_tile::set_filter(float position) {
	m_knob = std::clamp(position, -1.0f, 1.0f);
	m_deck->set_colour_knob(m_colour, m_knob);
	if (m_filter_knob && m_filter_knob->value() != int(std::lround(m_knob * 100))) {
		m_filter_knob->blockSignals(true);
		m_filter_knob->setValue(int(std::lround(m_knob * 100)));
		m_filter_knob->blockSignals(false);
	}
	if (m_colour == colour_filter) {
		m_deck->set_filter(m_knob);
		if (m_eq) m_eq->show_filter(snurra_eq_line_filter() ? m_knob : 0);
		return;
	}
	if (m_eq) m_eq->show_filter(0);
#ifdef CONFIG_SNURRA_FX
	static_assert(int(snurra_fx::colour_pitch) == int(colour_pitch) && snurra_fx::COLOURS == COLOURS, "the knob's colours are the unit's");
	/* Under its curve the deck plays it, the knob and the curve together,
	 * each period: played here too, the two would fight. */
	if (m_state.automation[SNURRA_AUTO_COLOUR].isEmpty()) m_deck->fx(snurra_deck::COLOUR_UNIT).play_colour(snurra_fx::colour_t(m_colour), m_knob);
	else m_deck->fx(snurra_deck::COLOUR_UNIT);
#endif
}

int snurra_tile::chosen_tempo_range() {
	const int tenths = QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("decks/tempo_range")).toInt();
	return std::find(std::begin(TEMPO_RANGES), std::end(TEMPO_RANGES), tenths) != std::end(TEMPO_RANGES) ? tenths : 0;
}

void snurra_tile::choose_tempo_range(int tenths) {
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	if (tenths > 0) settings.setValue(QStringLiteral("decks/tempo_range"), tenths);
	else settings.remove(QStringLiteral("decks/tempo_range"));
}

void snurra_tile::set_tempo_range(int tenths) {
	m_tempo_range = tenths > 0 ? tenths : TEMPO_RANGE;
	m_tempo->blockSignals(true);
	m_tempo->setRange(-m_tempo_range, m_tempo_range);
	m_tempo->blockSignals(false);
	set_tempo(m_state.tempo);
}

void snurra_tile::tempo_menu(const QPoint &at) {
	QMenu menu(this);
	menu.setObjectName(QStringLiteral("snurra-tempo-menu"));
	const int chosen = chosen_tempo_range();
	auto add = [&](const QString &name, int tenths) {
		QAction *one = menu.addAction(name);
		one->setCheckable(true);
		one->setChecked(chosen == tenths);
		connect(one, &QAction::triggered, this, [this, tenths] {
			choose_tempo_range(tenths);
			set_tempo_range(tenths);
			emit tempo_range_chosen(tenths);
		});
	};
	add(tr("Range: default (+-%1 %)").arg(TEMPO_RANGE / 10), 0);
	for (int tenths : TEMPO_RANGES) add(tr("+-%1 %").arg(tenths / 10), tenths);
	snurra_exec_menu(&menu, this, at);
}

void snurra_tile::set_tempo(float tempo) {
	snurra_motion::shared().wake("a tile moved");   /* whoever asked it: shown (motion.h) */
	slip_advance();
	m_state.tempo = std::clamp(tempo, 0.25f, 4.0f);
	m_deck->set_tempo(m_state.tempo);
	const int tenths = int(std::lround((m_state.tempo - 1) * 1000));
	m_tempo->blockSignals(true);
	m_tempo->setValue(tenths);
	m_tempo->blockSignals(false);
	m_tempo_label->setText(QStringLiteral("%1%2 %").arg(tenths > 0 ? QStringLiteral("+") : QString()).arg(tenths / 10.0, 0, 'f', 1));
	show_beat();
	emit timing_changed(this);
}

/* The key as heard against the track's: its shift, and without key lock
 * the tempo's too -- 6 % faster is a semitone up. */
int snurra_tile::key_shift() const {
	return m_state.key_shift + (m_state.key_lock ? 0 : int(std::lround(12 * std::log2(double(m_state.tempo)))));
}

int snurra_tile::key_here() const {
	if (m_grid.key_parts.empty() || !m_deck || m_deck->rate() <= 0 || m_grid.rate <= 0) return m_grid.key;
	return m_grid.key_at(double(m_deck->position_at(snurra_clock_us())) * m_grid.rate / m_deck->rate());
}

snurra_sound_parts::year_t snurra_tile::year_here() const {
	if (!m_deck || m_deck->rate() <= 0) return m_sound_parts.year_at(0);
	return m_sound_parts.year_at(double(m_deck->position_at(snurra_clock_us())) / m_deck->rate());
}

snurra_sound_parts::genre_t snurra_tile::genre_here() const {
	if (!m_deck || m_deck->rate() <= 0) return m_sound_parts.genre_at(0);
	return m_sound_parts.genre_at(double(m_deck->position_at(snurra_clock_us())) / m_deck->rate());
}

int snurra_tile::key_heard() const {
	return snurra_key_shifted(key_here(), key_shift());
}

/* What this deck's beat goes by, against one `seconds` long: that, or its
 * double or half, 87.5 and 175 being one tempo. The one its tempo is at
 * already, else the one nearest the track's own. */
double snurra_tile::beat_meant(double seconds, const snurra_beat_grid &mine) const {
	const double own = mine.period / std::max(1, mine.rate);
	double meant = seconds;
	for (double octave : { 1.0, 2.0, 0.5 }) {
		if (std::abs(std::log2(own / (seconds * octave) / double(tempo()))) < 0.03) return seconds * octave;
		if (std::abs(std::log2(own / (seconds * octave))) < std::abs(std::log2(own / meant))) meant = seconds * octave;
	}
	return meant;
}

qint64 snurra_tile::match_beat(int64_t at_us, double seconds, bool tempo_too, double near) {
	const snurra_beat_grid mine = beats_here();
	if (!mine.valid() || !m_deck || seconds <= 0) return 0;
	const double own = mine.period / std::max(1, mine.rate);
	const double beat = beat_meant(seconds, mine);
	const float wanted = float(own / beat);
	if (tempo_too && double(std::abs(wanted / tempo() - 1)) > near) set_tempo(wanted);
	const int64_t now = snurra_clock_us();
	const double frame = double(m_deck->position_at(now)) * mine.rate / std::max(1, m_deck->rate());
	/* Both as beats of this deck's gone by; at half the other's tempo,
	 * either of its beats is one. */
	double ahead = double(now - at_us) / 1e6 / beat - (frame - mine.first) / mine.period;
	const double turn = std::min(1.0, seconds / beat);
	ahead -= std::round(ahead / turn) * turn;
	return qint64(std::llround(ahead * beat * 1e6));
}

bool snurra_tile::match_key_of(const snurra_tile *leader) { return leader && match_key(leader->key_heard()); }

bool snurra_tile::match_key(int theirs) {
	const int mine = key_here();
	if (mine < 0 || theirs < 0) return false;
	const int by_tempo = key_shift() - m_state.key_shift;
	/* Each number is twelve semitones round, so one of these reaches it. */
	for (int shift : { 0, 1, -1, 2, -2, 3, -3, 4, -4, 5, -5, 6 })
		if (snurra_key_order(snurra_key_shifted(mine, by_tempo + shift)) / 2 == snurra_key_order(theirs) / 2) {
			set_key_shift(shift);
			return true;
		}
	return false;
}

/* The first beat brought into the track's first bar, shown, and kept for
 * the file. A bar, not a beat: the first beat is a bar's one, which the
 * lanes' bars and the head's count go by, and brought into [0, a beat)
 * it was the track's first beat again, whatever beat had been set as
 * the one. */
void snurra_tile::keep_beats(snurra_beat_grid grid) {
	if (!grid.valid()) return;
	const double bar = 4 * grid.period;
	grid.first = std::fmod(grid.first, bar);
	if (grid.first < 0) grid.first += bar;
	set_beats(grid);
	const QString source = m_state.sound_source();
	if (!QFileInfo(source).isFile()) return;
	snurra_keep_hand_beats(source, m_state.audio_track, grid);
	snurra_scanner::shared().found_elsewhere(source, { QStringLiteral("beats") });
}

void snurra_tile::set_grid_by_hand(double first_seconds, double beat_seconds) {
	if (beat_seconds <= 0 || !std::isfinite(first_seconds) || !std::isfinite(beat_seconds)) {
		qCWarning(tile_beats_log, "%s: a grid by hand refused, its beat %g s, its first %g s", qUtf8Printable(m_state.source), beat_seconds, first_seconds);
		return;
	}
	snurra_beat_grid grid = m_grid;
	if (grid.rate <= 0) grid.rate = std::max(1, m_deck->rate());
	grid.first = first_seconds * grid.rate;
	grid.period = beat_seconds * grid.rate;
	qCInfo(tile_beats_log, "%s: the grid set by hand on its lane, %.3f BPM, its first beat at %.4f s", qUtf8Printable(m_state.source), 60 / beat_seconds,
	       first_seconds);
	keep_beats(grid);
}

/* On the frame heard now, in the grid's own frames (its rate the deck's
 * where it was found at another). */
void snurra_tile::beat_here() {
	if (!m_grid.valid()) return;
	snurra_beat_grid grid = m_grid;
	const double scale = grid.rate > 0 ? double(grid.rate) / double(m_deck->rate()) : 1.0;
	grid.first = double(frame_now()) * scale;
	keep_beats(grid);
}

void snurra_tile::move_beats(double ms) {
	if (!m_grid.valid()) return;
	snurra_beat_grid grid = m_grid;
	grid.first += ms / 1000.0 * (grid.rate > 0 ? grid.rate : m_deck->rate());
	keep_beats(grid);
}

/* About the beat nearest where it is heard, so the beat under the hand
 * stays put while the rest close up or spread. */
void snurra_tile::scale_beats(double factor) {
	if (!m_grid.valid() || factor <= 0) return;
	snurra_beat_grid grid = m_grid;
	const double scale = grid.rate > 0 ? double(grid.rate) / double(m_deck->rate()) : 1.0;
	const double here = double(frame_now()) * scale;
	const double held = grid.first + std::round((here - grid.first) / grid.period) * grid.period;
	grid.period /= factor;
	/* The bar's one where it was, where it is a beat still -- twice the
	 * beats it always is; else on the beat held. */
	const double on = (held - grid.first) / grid.period;
	if (std::abs(on - std::round(on)) > 1e-6) grid.first = held;
	keep_beats(grid);
}

/* On a right-click on the BPM, as rekordbox's grid menu. */
void snurra_tile::beat_menu(const QPoint &at) {
	QMenu menu(this);
	menu.setObjectName(QStringLiteral("snurra-beat-menu"));
	const bool known = m_grid.valid();
	auto add = [&](const QString &name, std::function<void()> act) {
		QAction *one = menu.addAction(name);
		one->setEnabled(known);
		connect(one, &QAction::triggered, this, act);
	};
	if (!known) menu.addAction(tr("No beat known yet"))->setEnabled(false);
	add(tr("A beat here"), [this] { beat_here(); });
	add(tr("The grid 10 ms earlier"), [this] { move_beats(-10); });
	add(tr("The grid 10 ms later"), [this] { move_beats(10); });
	menu.addSeparator();
	add(tr("Twice the BPM"), [this] { scale_beats(2); });
	add(tr("Half the BPM"), [this] { scale_beats(0.5); });
	snurra_exec_menu(&menu, this, at);
}

void snurra_tile::show_beat() {
	if (!m_beat_label) return;
	QStringList said;
	if (m_grid.valid()) said << tr("%1 BPM").arg(m_grid.bpm() * double(m_state.tempo), 0, 'f', 1);
	m_shown_key = key_here();
	const QString key = snurra_key_name(m_shown_key, key_shift());
	if (!key.isEmpty()) said << key.section(QLatin1Char(' '), 0, 0);
	m_beat_label->setText(said.join(QLatin1Char(' ')));
	/* What it sounds like here, as the scan heard it: a guess, said so. */
	QStringList told;
	if (!key.isEmpty()) told << tr("Key %1 as heard").arg(key);
	const snurra_sound_parts::year_t year = year_here();
	const snurra_sound_parts::genre_t genre = genre_here();
	m_shown_sound = { year.from, genre.from };
	const QString where = m_sound_parts.moves() ? tr(" here") : QString();
	if (year.year > 0) told << tr("Sounds like music of %1%2, give or take %3 years").arg(year.year).arg(where).arg(year.spread);
	if (!genre.genre.isEmpty()) told << tr("Sounds like %1%2 (a guess, still being taught)").arg(genre.genre, where);
	m_beat_label->setToolTip(told.join(QLatin1Char('\n')));
}

void snurra_tile::set_key_lock(bool on) {
	m_state.key_lock = on;
	m_deck->set_key_lock(on);
	m_key_lock->blockSignals(true);
	m_key_lock->setChecked(on);
	m_key_lock->blockSignals(false);
	show_beat();
}

void snurra_tile::set_key_shift(int semitones) {
	m_state.key_shift = std::clamp(semitones, -12, 12);
	m_deck->set_key_shift(m_state.key_shift);
	m_key_shift->blockSignals(true);
	m_key_shift->setValue(m_state.key_shift);
	m_key_shift->blockSignals(false);
	show_beat();
}

int64_t snurra_tile::frame_now() const {
	return m_deck->position_at(snurra_clock_us());
}

bool snurra_tile::live() const {
	return m_deck->opened() && !m_deck->failed() && m_deck->length() <= 0;
}

int64_t snurra_tile::length_frames() const {
	const int64_t length = m_deck->length();
	return length > 0 ? length : us_to_frames(m_state.duration_us, m_deck->rate());
}

/*
 * On a deck beside the mixer (the holder, 2026-11-25: "there are quite a
 * few duplicated controls"): its play, cue and sync are on the deck's
 * head, its level and EQ on the mixer's strip, so they are shown nowhere
 * else -- what stays is what only the deck has, the seek, the jumps, the
 * loop, the tempo and the key. The drawn EQ comes back only when opened
 * by hand from the strip's EQ button (set_eq_open), as Traktor keeps its
 * rarely used things hidden until asked for.
 */
void snurra_tile::set_on_mixer(bool on) {
	m_on_mixer = on;
	/* What the head has too, then what the mixer does. */
	for (QWidget *twice : { static_cast<QWidget *>(m_play), static_cast<QWidget *>(m_cue), static_cast<QWidget *>(m_sync),
	                        static_cast<QWidget *>(m_beat_label) })
		if (twice) twice->setVisible(!on && !m_transport_elsewhere);
	for (QWidget *twice : { static_cast<QWidget *>(m_level), m_speaker, static_cast<QWidget *>(m_tempo), static_cast<QWidget *>(m_tempo_label) })
		if (twice) twice->setVisible(!on);
	show_eq();
}

void snurra_tile::set_transport_elsewhere(bool elsewhere) {
	m_transport_elsewhere = elsewhere;
	set_on_mixer(m_on_mixer);
}

/* Where it is and how long it is, close-set under the position on a
 * phone, where a deck may be 155 wide: "0:07 / 1:3" was cut. */
static QString time_said(qint64 now, qint64 duration, bool apart) {
	return snurra_tile::clock_text(now) + (apart ? QStringLiteral("/") : QStringLiteral(" / ")) + snurra_tile::clock_text(duration);
}

/*
 * The position's row: the slider, the time, the envelope's toggle and the
 * loop on one line; on a phone held upright, the slider on a line of its
 * own above the rest -- beside them a deck 155 wide (a fold's cover
 * screen) had it a few pixels, and the time cut to "1:30 / 1:".
 */
void snurra_tile::place_position(bool apart) {
	for (QWidget *one : { static_cast<QWidget *>(m_position), static_cast<QWidget *>(m_time), static_cast<QWidget *>(m_shape),
	                      static_cast<QWidget *>(m_loop) })
		m_where->removeWidget(one);
	m_position_apart = apart;
	/* Said in the new form at once: a tile standing still is not ticked
	 * (motion.h), and the old form's width held a phone's deck wider
	 * than its section once turned. */
	if (!m_time->text().isEmpty() && !live())
		m_time->setText(time_said(m_state.duration_us > 0 ? std::min(m_state.position_us, m_state.duration_us) : m_state.position_us, m_state.duration_us, apart));
	const int row = apart ? 1 : 0, from = apart ? 0 : 1;
	/* Apart, on a phone, in two columns: the slider over the time, the loop
	 * over the shape. All three in the row under the slider asked 145 px,
	 * where the Fold3's cover screen gives a deck 158, and with a font a
	 * little larger than the emulator's more than that (2026-12-18). */
	if (apart) {
		m_where->addWidget(m_position, 0, 0);
		m_where->addWidget(m_loop, 0, 1);
		m_where->addWidget(m_time, 1, 0);
		m_where->addWidget(m_shape, 1, 1, Qt::AlignRight);
	} else {
		m_where->addWidget(m_position, 0, 0);
		m_where->addWidget(m_time, row, from);
		m_where->addWidget(m_shape, row, from + 1);
		m_where->addWidget(m_loop, row, from + 2);
	}
	for (int column = 0; column < 4; ++column) m_where->setColumnStretch(column, 0);
	/* The slider, or apart the time under it, takes what is left. */
	m_where->setColumnStretch(0, 1);
}

void snurra_tile::set_touch(bool touch, bool wide) {
	place_position(touch && !wide);
	if (m_eq_row) static_cast<eq_row *>(m_eq_row)->set_may_wrap(touch);
	for (const row_t &row : m_rows) {
		if (!row.widget || row.name == QLatin1String("bar")) continue;
		for (QToolButton *one : row.widget->findChildren<QToolButton *>()) {
			one->setMinimumHeight(touch ? TOUCH : 0);
			snurra_take_fingers(one, touch);
			/* Framed: flat, a finger cannot tell one from a label. */
			if (one->parentWidget() != m_pads) one->setAutoRaise(!touch);
		}
	}
	for (QToolButton *one : { m_back, m_forward }) one->setSizePolicy(touch ? QSizePolicy::Expanding : QSizePolicy::Fixed, QSizePolicy::Fixed);
	for (QSlider *one : { m_level, m_tempo, m_position })
		if (one) {
			one->setMinimumHeight(touch ? TOUCH * 5 / 6 : 0);
			snurra_take_fingers(one, touch);
		}
	/* The pads in two rows, and the EQ as high as a finger draws on. */
	QGridLayout *pads = static_cast<QGridLayout *>(m_pads->layout());
	for (int i = 0; i < HOT_CUES; ++i) static_cast<hot_pad *>(m_pad[i])->touch = touch;
	static_cast<hot_pad *>(m_loop)->touch = touch;
	/* No kill switches on a phone: three under two knobs are less than a
	 * finger each. A knob all the way down kills, and a controller's
	 * switches work as ever. */
	for (QToolButton *kill : m_eq_knobs->kill) kill->setVisible(!touch);
	for (int i = 0; i < HOT_CUES; ++i) pads->addWidget(m_pad[i], touch && !wide ? i / 4 : 0, touch && !wide ? i % 4 : i);
	/* Their size asked again: moved while hidden, as a phone's cues are
	 * when its layout turns, the rows above kept two rows' height (87 px
	 * past a phone on its side) or one row's width (358 of 317). */
	m_pads->updateGeometry();
	if (m_eq) m_eq->setFixedHeight(touch ? (wide ? TOUCH * 2 : TOUCH * 9 / 4) : fontMetrics().height() * 3);
}

void snurra_tile::set_eq_open(bool open) {
	m_eq_open = open;
	show_eq();
}

/*
 * The EQ as chosen (eq_knobs.h, snurra_eq_shown): the line with the
 * filter's knob beside it, the knobs alone, or both. On the decks' mixer
 * the strip has the knobs, and the line shows only when its EQ opens it.
 */
void snurra_tile::show_eq() {
	const QString mode = snurra_eq_shown();
	const bool line = m_on_mixer ? m_eq_open : mode != QLatin1String("knobs");
	const bool bands = !m_on_mixer && mode != QLatin1String("line");
	if (m_eq) {
		m_eq->setVisible(line);
		m_eq->set_more_bands(snurra_eq_line_bands());
		m_eq->show_filter(snurra_eq_line_filter() && m_colour == colour_filter ? m_knob : 0);
	}
	if (m_eq_name) m_eq_name->setVisible(line || bands || !m_on_mixer);
	if (m_eq_knobs) {
		m_eq_knobs->show_bands(bands);
		/* Its name only beside its fellows: alone beside the line, the
		 * knob was always the filter, unnamed. */
		m_eq_knobs->filter_name->setVisible(bands);
		/* The strip has the filter where there is one. */
		m_eq_knobs->setVisible(!m_on_mixer);
	}
}

void snurra_tile::set_controls(bool out) {
	m_state.controls = out;
	m_controls->setVisible(out);
	if (!out) m_shape->setChecked(false);   /* the envelope is edited only from its control */
	m_pull->blockSignals(true);
	m_pull->setChecked(out);
	m_pull->blockSignals(false);
	m_pull->setArrowType(out ? Qt::UpArrow : Qt::DownArrow);
	m_pull->setAccessibleName(out ? tr("Push the controls in") : tr("Pull the controls out"));
	m_pull->setToolTip(m_pull->accessibleName());
	/* Pushed back in, a tile alone stops: what plays is what can be
	 * stopped. In a window the group decides (snurra_node). One with a
	 * play button in its title row can still be stopped, and plays on. */
	if (m_bar_play) m_bar_play->setVisible(m_play_in_bar && !out);
	if (!out && m_state.playing && !m_grouped && !m_play_in_bar) set_playing(false);
	emit controls_changed(this);
}

/*
 * In a window, the window's one bar has what a tile's title row had (the
 * holder, 2026-11-21: "a single top bar with all the close minimize
 * buttons"): the tile is its waveform, named in its corner, and dragged
 * by it. A plug's "listen" stays, shown where a listener is.
 */
void snurra_tile::set_bar_shown(bool shown) {
	m_bar_shown = shown;
	m_title->setVisible(shown);
	m_pull->setVisible(shown);
	m_close->setVisible(shown);
	if (m_video_toggle) m_video_toggle->setVisible(shown);
	fit_bar();
	m_waveform->set_name(shown ? QString() : m_title->text());
	if (shown) {
		m_waveform->on_drag = nullptr;
	} else {
		m_waveform->on_drag = [this](const QPoint &global, bool done) {
			emit touched(this);
			if (done) emit handle_released(this, global);
			else emit handle_moved(this, global);
		};
	}
}

QString snurra_tile::title() const {
	return m_title->text();
}

QString snurra_tile::title_tip() const { return m_title->toolTip(); }

void snurra_tile::set_place(int row, int column) {
	m_state.row = row;
	m_state.column = column;
}

/*
 * The grid of the track a player in this tile sounds now, in the player's
 * time: its beats where they fall on the timeline -- coming in at its
 * start, at its tempo, from its offset. In a crossfade the one coming in,
 * which is what goes on. Its loudness is not the tile's: the player's
 * tracks are matched inside it already.
 */
/*
 * A player's tracks never analysed -- never on a deck of their own -- are
 * analysed here, one after another on the analysis's thread, each kept as
 * a deck's would be (beats.h), and the tile's beat taken again as each
 * comes: so sync follows a prepared mix of tunes fresh from the folder.
 * A track kept already, or a name that is no file, is passed by.
 */
void snurra_tile::analyse_player_track() {
	const int rate = m_deck->rate();
	while (m_player_next < m_player_order.size()) {
		const size_t i = m_player_next++;
		const snurra_tile_state &track = m_player_order[i];
		snurra_beat_grid kept;
		if (snurra_cached_beats(track.sound_source(), track.audio_track, rate, kept)) continue;
		if (!track.player.empty() || !QFileInfo(track.sound_source()).isFile()) continue;
		QPointer<snurra_tile> self = this;
		m_player_beats = std::make_unique<snurra_beats>(
		        track.sound_source(), rate,
		        [self, i, file = track.sound_source()](const snurra_beat_grid &grid) {
			        if (grid.complete) snurra_scanner::shared().found_elsewhere(file, { QStringLiteral("beats"), QStringLiteral("key") });
			        QMetaObject::invokeMethod(
			                self,
			                [self, i, grid] {
				                if (!self || i >= self->m_player_grids.size()) return;
				                self->m_player_grids[i] = grid;
				                /* Taken at once, not at the next tick: a
				                 * paused player is not ticked (motion.h). */
				                self->m_player_track = -2;
				                self->follow_player_beat();
				                self->analyse_player_track();
			                },
			                Qt::QueuedConnection);
		        },
		        track.audio_track);
		return;
	}
}

void snurra_tile::follow_player_beat() {
	if (!m_player_timeline) return;
	const int64_t time = frame_now();
	int sounding = -1;
	for (int i = 0; i < int(m_player_grids.size()); ++i)
		if (m_player_timeline->start(i) <= time && time < m_player_timeline->end(i)
		    && (sounding < 0 || m_player_timeline->start(i) >= m_player_timeline->start(sounding)))
			sounding = i;
	if (sounding == m_player_track) return;
	m_player_track = sounding;
	snurra_beat_grid mapped;
	if (sounding >= 0 && m_player_grids[size_t(sounding)].valid()) {
		const snurra_beat_grid &grid = m_player_grids[size_t(sounding)];
		const snurra_timeline_track &track = m_player_timeline->tracks[size_t(sounding)];
		mapped = grid;
		mapped.period = grid.period / track.tempo;
		mapped.first = double(m_player_timeline->start(sounding)) + (grid.first - double(track.offset)) / track.tempo;
		mapped.loudness_known = false;
	}
	set_beats(mapped);
}

/*
 * A track counts as played (marks.h) once it has been heard -- playing,
 * and some of it reaching the mix, so a deck cued in headphones with its
 * fader down does not count -- for twenty seconds, or half of one
 * shorter: what a DJ program's history takes as played, near enough.
 * Once a tile; a player's whole mix is no one track.
 */
void snurra_tile::notice_played() {
	const bool heard = m_state.playing && m_state.player.empty() && m_deck->heard_gain() > 0.01f;
	if (heard && m_heard_since.isValid()) m_heard_ms += m_heard_since.elapsed();
	if (heard) m_heard_since.restart();
	else m_heard_since.invalidate();
	if (m_marked_played) return;
	const qint64 enough = m_state.duration_us > 0 ? std::min<qint64>(20000, m_state.duration_us / 2000) : 20000;
	if (m_heard_ms < enough) return;
	m_marked_played = true;
	snurra_mark_played(m_state.source);
	/* Into the night's history with when it came into the mix: heard
	 * for m_heard_ms by now, so as long ago as that. */
	if (history_on_decks) snurra_library::add_to_history(m_state.source, QDateTime::currentDateTime().addMSecs(-m_heard_ms));
}

/* Its stems being made, as far as they are (-1, not): from the view that
 * makes them, however that was begun; it moves while they are made
 * (motion.h). */
void snurra_tile::set_separating(int percent) {
	if (percent == m_separating) return;
	m_separating = percent;
	snurra_motion::shared().wake(percent >= 0 ? "a tile's stems made" : "a tile's stems done");
}

snurra_tile::loading_t snurra_tile::loading() const {
	if (!m_deck || m_deck->failed() || !m_settled) return {};
	if (!m_deck->opened()) return { tr("Opening"), -1 };
	if (m_separating >= 0) return { tr("Making its stems"), m_separating / 100.0 };
	if (m_peaks && !m_peaks->done()) return { tr("Reading its waveform"), m_waveform ? m_waveform->read_share() : -1 };
	if (m_beats && !m_beats->done()) return { tr("Finding its beats"), -1 };
	return {};
}

void snurra_tile::tick() {
	if (m_waveform) {
		const loading_t now = loading();
		m_waveform->set_loading(now.doing, now.share);
	}
	follow_player_beat();
	learn_beats();
	/* Into another part of the track, another key. */
	if (!m_grid.key_parts.empty() && key_here() != m_shown_key) show_beat();
	/* And another year or genre. */
	if (m_sound_parts.moves() && std::pair(year_here().from, genre_here().from) != m_shown_sound) show_beat();
	if (m_stems) show_stems();
	notice_played();
	/* Chosen on another deck's button, it is this one's too. */
	if (m_sync && m_sync->isVisible() && !(m_sync_seen++ % 5))
		if (const QString said = sync_said(chosen_sync(), true); said != m_sync->text()) m_sync->setText(said);
	if (m_heard && m_heard->isVisible()) m_heard->setValue(int(std::lround(100 * std::min(1.0f, m_deck->heard_gain()))));
	/* Off a mixer, the spectrum behind the EQ line (mixer.h,
	 * snurra_spectrum), at this tick: on a mixer its strip has the
	 * deck's. */
#ifdef CONFIG_SNURRA_EQ_LINE
	if (m_spectrum && !m_on_mixer) {
		const QString mode = snurra_spectrum_shown();
		/* Behind the line where it is shown, else behind the knobs, low to
		 * high across them, as on a mixer's strip. */
		QWidget *over = m_eq && m_eq->isVisible() ? static_cast<QWidget *>(m_eq) : m_eq_knobs && m_eq_knobs->high->isVisible() ? m_eq_knobs : nullptr;
		const bool shown = mode != QLatin1String("off") && over;
		m_deck->set_metered(shown);
		/* Beside it, wherever its row has put it, and under it. */
		if (shown && (m_spectrum->parentWidget() != over->parentWidget() || m_spectrum_over != over)) {
			m_spectrum->setParent(over->parentWidget());
			m_spectrum->stackUnder(over);
			m_spectrum_over = over;
		}
		if (shown && m_spectrum->geometry() != over->geometry()) m_spectrum->setGeometry(over->geometry());
		if (shown != m_spectrum->isVisible()) m_spectrum->setVisible(shown);
		if (shown) m_spectrum->show_deck(m_deck, mode == QLatin1String("full"));
	} else if (m_spectrum && m_spectrum->isVisible()) {
		m_spectrum->hide();
	}
#endif
	/* The length once the source has said it; a dummy until then. */
	const int64_t length = m_deck->length();
	if (length > 0 && frames_to_us(length, m_deck->rate()) != m_state.duration_us) {
		m_state.duration_us = frames_to_us(length, m_deck->rate());
		m_position->setRange(0, int(qMax<qint64>(1, m_state.duration_us / 100000)));
		show_start();
		show_envelope();
		show_automation();
		show_cue();
		show_chapters();
		show_hot_cues();
		set_beats(m_grid);
	}
	/* Ended early, as much of the waveform as it plays. */
	m_waveform->set_share(length > 0 ? double(length) / double(m_deck->whole_length()) : 1);
	/* The chapter playing, said after the name: a mix's track. */
	if (!m_chapters.empty()) {
		const int now = chapter_at(frames_to_us(frame_now(), m_deck->rate()));
		if (now != m_chapter_shown) {
			m_chapter_shown = now;
			const QString title = now >= 0 ? m_chapters[size_t(now)].title : QString();
			m_title->setText(title.isEmpty() ? m_title_base : m_title_base + QStringLiteral(" -- ") + title);
			tip_title();
			if (!m_bar_shown) m_waveform->set_name(m_title->text());
		}
	}
	if (m_state.playing && m_deck->ended()) {
		set_playing(false);
		emit ended(this);
	}
	keep_loop();
	/* No sound, and only then a failure if no picture either: a GIF or a
	 * screen recording has none, and was told it could not be played.
	 * The picture's reader opens later than the sound gives up, so wait
	 * for it to have looked. */
	const bool picture_known = m_settled && (!m_video || m_video->opened());
	const bool picture = m_video && m_video->has_video();
	if (!m_failed_said && m_deck->failed() && picture_known && picture) {
		/* A picture alone: not a failure, and as long as the picture --
		 * the stand-in silence's three minutes ran on past a 3 s GIF. */
		m_failed_said = true;
		if (m_video->length_us() > 0) m_deck->set_stand_in_length(us_to_frames(m_video->length_us(), m_deck->rate()));
	}
	if (!m_failed_said && m_deck->failed() && picture_known) {
		m_failed_said = true;
		/* Said, not stopped: the stand-in silence still behaves as a tile.
		 * From the event loop: a source that fails at once fails within
		 * the constructor's own tick, before anyone can be listening. */
		QMetaObject::invokeMethod(this, [this] { emit failed(this); }, Qt::QueuedConnection);
		/* And to the person, where they look: a silent tile with no word
		 * was all an unplayable file gave. */
		m_waveform->set_message(tr("snurra cannot play this: it is not sound or video it can read."));
	}
	qint64 now = frames_to_us(m_deck->position_at(snurra_clock_us()), m_deck->rate());
	m_state.position_us = now;
	m_state.sampled_at_us = snurra_clock_us();
	hold_screen_awake(m_state.playing && (m_full || video_open()));
	/* Nothing of it seen: the rest only draws. */
	if (m_quiet) return;
	/* Live, the time is only where it is, as mplayer shows a radio's, and
	 * the position has no end to be a fraction of. */
	const bool is_live = live();
	if (m_position->isEnabled() == is_live) {
		m_position->setEnabled(!is_live);
		if (is_live) m_position->setValue(0);
	}
	if (is_live) {
		m_time->setText(tr("%1 live").arg(clock_text(now)));
		m_waveform->set_fraction(0);
		return;
	}
	/* Never past its own end: a lane ended while the others play on said
	 * "1:16 / 0:40" (the evaluation of 2026-12-23). */
	if (m_state.duration_us > 0) now = std::min(now, m_state.duration_us);
	if (!m_position->isSliderDown()) m_position->setValue(int(now / 100000));
	m_time->setText(time_said(now, m_state.duration_us, m_position_apart));
	m_waveform->set_fraction(m_state.duration_us > 0 ? double(now) / m_state.duration_us : 0);
}

/* As narrow as the title's buttons and a few letters: in a window its
 * width is its time on the timeline (snurra_node::lay_out_timeline), and a
 * short track beside a long one is narrow. Alone, the window gives it the
 * width a person sets. */
QSize snurra_tile::sizeHint() const {
	return QSize(fontMetrics().averageCharWidth() * 10, QWidget::sizeHint().height());
}

QSize snurra_tile::minimumSizeHint() const {
	return QSize(fontMetrics().averageCharWidth() * 10, QWidget::minimumSizeHint().height());
}

/* From where the deck is -- or was just asked to go -- not from the tile's
 * last tick: two jumps in a row add up. */
void snurra_tile::seek_by(qint64 delta_us) {
	/* From where it is going: a jump asked a moment ago and not yet heard
	 * is gone on from, not undone. */
	seek(frames_to_us(m_deck->aimed_at(snurra_clock_us()), m_deck->rate()) + delta_us);
}

void snurra_tile::set_level(int level) {
	m_muted_from = -1;
	m_level->setValue(qBound(0, level, 100));   /* the slider tells the deck */
}

void snurra_tile::toggle_mute() {
	if (m_muted_from >= 0) {
		const int back = m_muted_from;
		set_level(back);
		return;
	}
	const int was = m_state.level;
	m_level->setValue(0);
	m_muted_from = was;
}

void snurra_tile::mousePressEvent(QMouseEvent *event) {
	emit touched(this);
	QWidget::mousePressEvent(event);
}

bool snurra_tile::eventFilter(QObject *watched, QEvent *event) {
	/* After the event, not in it: a height set inside the drawer's own
	 * resize is undone by its layout, which then handles the older size --
	 * the picture was left at half its drawer. */
	if (watched == m_above && event->type() == QEvent::Resize)
		QMetaObject::invokeMethod(this, [this] { fit_video_drawer(); }, Qt::QueuedConnection);
	if (watched == m_tempo && event->type() == QEvent::MouseButtonDblClick) {
		set_tempo(1);
		return true;
	}
	if (watched == m_key_shift && event->type() == QEvent::MouseButtonDblClick) {
		set_key_shift(0);
		return true;
	}
	if (event->type() == QEvent::MouseButtonPress) emit touched(this);
	if (watched != m_title) return QWidget::eventFilter(watched, event);
	switch (event->type()) {
	case QEvent::MouseButtonPress: {
		const QMouseEvent *press = static_cast<QMouseEvent *>(event);
		if (press->button() != Qt::LeftButton) break;
		m_press = press->globalPosition().toPoint();
		m_dragging = true;
		m_title->setCursor(Qt::ClosedHandCursor);
		return true;
	}
	case QEvent::MouseMove:
		if (!m_dragging) break;
		/* A drag and drop swallows the release: the button is up. */
		if (!(static_cast<QMouseEvent *>(event)->buttons() & Qt::LeftButton)) {
			m_dragging = false;
			m_title->setCursor(Qt::OpenHandCursor);
			break;
		}
		emit handle_moved(this, static_cast<QMouseEvent *>(event)->globalPosition().toPoint());
		return true;
	case QEvent::MouseButtonRelease:
		if (!m_dragging) break;
		m_dragging = false;
		m_title->setCursor(Qt::OpenHandCursor);
		emit handle_released(this, static_cast<QMouseEvent *>(event)->globalPosition().toPoint());
		return true;
	default:
		break;
	}
	return QWidget::eventFilter(watched, event);
}
