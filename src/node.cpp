#include "snurra/node.h"
#if SNURRA_GL
#include "snurra/video_gl.h"
#endif
#include "snurra/in_window.h"
#ifdef CONFIG_SNURRA_LYRICS
#ifdef CONFIG_SNURRA_LRCLIB
#include "snurra/lrclib.h"
#endif
#include "snurra/lyric_strip.h"
#endif
#include "snurra/names.h"
#ifdef CONFIG_SNURRA_FOLLOWERS
#include "snurra/follower_rack.h"
#endif
#include "snurra/controls.h"
#include "snurra/wave_style.h"
#ifdef CONFIG_SNURRA_FX
#include "snurra/fx_panel.h"
#endif
#include "snurra/mixer.h"
#include "qtkit/qtkit_style.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QCursor>
#include <QDrag>
#include <QDragEnterEvent>
#include <QFileInfo>
#include <QMimeData>
#include <QUrl>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QVariant>
#include <QPixmap>
#include <QCloseEvent>
#include <QContextMenuEvent>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QStyle>
#include <QToolButton>
#include <QMenu>
#include <QActionGroup>
#include <QLoggingCategory>
#include <QMessageBox>
#include <QScreen>
#include <QApplication>
#include <QGuiApplication>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMap>
#include <QProcess>
#include <QProgressDialog>
#include <QSettings>
#include <QThreadPool>
#include <QSizeGrip>
#include <QSignalBlocker>
#include <QSlider>
#include <QSet>
#include <QScrollBar>
#include <QWheelEvent>
#include <QFrame>
#include <QElapsedTimer>
#include <QDial>
#include <QDialog>
#include <QTimer>
#include <QUuid>
#include <QVBoxLayout>
#include <QWindow>

#include <algorithm>
#include <iterator>

#if SNURRA_XCB
#include <xcb/xcb.h>

#include <cstdlib>
#endif

#include "snurra/clock.h"
#include "snurra/deck.h"
#ifdef CONFIG_SNURRA_STEMS
#include "snurra/separate.h"
#endif
#include "snurra/engine.h"
#include "snurra/library.h"
#include "snurra/marker.h"
#include "snurra/record_button.h"
#include "snurra/recording.h"
#include "snurra/render.h"
#include "snurra/set_file.h"
#include "snurra/midi.h"
#include "snurra/sound_ends.h"
#include "snurra/source.h"
#include "snurra/tile.h"

using namespace snurra_wire::timing;
using snurra_wire::TILE_MIME;
using snurra_wire::PREVIEW_MIME;

Q_LOGGING_CATEGORY(node_log, "snurra.player", QtInfoMsg)

static QString &about_text() {
	static QString text;
	return text;
}

void snurra_set_about(const QString &rich_text) {
	about_text() = rich_text;
}

namespace {

QString new_token() {
	return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

bool can_place_windows() {
	/* X11 lets a program move its own windows and read others'; Wayland
	 * does neither, so there a drag is the compositor's (project.md 3b). */
	return QGuiApplication::platformName() == QLatin1String("xcb")
	       || QGuiApplication::platformName() == QLatin1String("offscreen");
}

/*
 * Tiles join by dragging one onto another -- a drag and drop, which the
 * compositor carries between programs -- where a program can neither
 * place its windows nor learn where the others are: Wayland (sec 3b).
 * $SNURRA_DRAG=dnd chooses it anywhere, which is how it is tested, on X11.
 */
bool tiles_join_by_drop() {
	return !can_place_windows() || qgetenv("SNURRA_DRAG") == "dnd";
}

}

/*
 * The look (project.md sec 3b): the normal one, drawers sticking out of a
 * window that is transparent around them, wherever the window system can
 * draw a window that is not a rectangle -- Wayland always, X11 when a
 * compositor holds its selection -- and otherwise the square one, the
 * same layout on an opaque window. $SNURRA_LAYOUT (--layout) decides it
 * outright: `drawers` or `square`.
 */
/* Whether the window can be seen through: a compositor draws what is
 * behind it -- Wayland always, X11 when one holds its selection. */
static bool see_through() {
	if (qgetenv("SNURRA_LAYOUT") == "drawers") return true;
	const QString platform = QGuiApplication::platformName();
	if (platform == QLatin1String("wayland")) return true;
#if SNURRA_XCB
	if (platform == QLatin1String("xcb")) {
		auto *x11 = qGuiApp->nativeInterface<QNativeInterface::QX11Application>();
		xcb_connection_t *connection = x11 ? x11->connection() : nullptr;
		if (!connection) return false;
		static const char name[] = "_NET_WM_CM_S0";
		xcb_intern_atom_reply_t *atom
		        = xcb_intern_atom_reply(connection, xcb_intern_atom(connection, 1, sizeof name - 1, name), nullptr);
		if (!atom) return false;
		xcb_get_selection_owner_reply_t *owner
		        = xcb_get_selection_owner_reply(connection, xcb_get_selection_owner(connection, atom->atom), nullptr);
		const bool composited = owner && owner->owner != XCB_NONE;
		free(owner);
		free(atom);
		return composited;
	}
#endif
	return false;
}

/*
 * The normal look, everywhere a window can have a shape: seen through
 * where a compositor draws behind it, and cut to the tiles and their open
 * drawers (reshape) either way -- X11's shape needs no compositor. Square
 * only when asked, or where nothing can say (offscreen). The holder,
 * 2026-11-13: "we should not have a large square window around the
 * players", on X11 with no compositor, where it had been square.
 */
static bool look_with_drawers() {
	const QByteArray asked = qgetenv("SNURRA_LAYOUT");
	if (asked == "square") return false;
	if (asked == "drawers") return true;
	const QString platform = QGuiApplication::platformName();
	return platform == QLatin1String("wayland") || platform == QLatin1String("xcb");
}

/*
 * The beats and bars along the top of a window's lanes (the holder,
 * 2026-11-21: "a timeline at the top, below the top bar with
 * beats/bars"): drawn on the lanes' own scale -- each tile's span of the
 * timeline where the tile is -- from the first track's beat at its tempo,
 * a tick a beat, a longer one and its number a bar of four; where no beat
 * is known, seconds. A mark where the window is in its timeline. What it
 * draws it is asked for at each paint (`fill`), so it is never stale.
 */
class snurra_ruler : public snurra_drawn {
public:
	struct segment {
		int64_t from, to;    /* timeline frames */
		double left, right;  /* where, across this widget */
	};
	std::vector<segment> segments;
	double period = 0;   /* timeline frames a beat; 0: no beat */
	double first = 0;    /* a beat's timeline frame: bar 1's first */
	int rate = 48000;
	int64_t now = -1;
	QString clock;   /* the set's time and length, at the right; empty: none */
	QString clock_heard;   /* the same as a screen reader says it */
	QString place;   /* where in it, as bar.beat.sixteenth, in the clock; empty: no beats */
	QString clock_said;   /* as last painted: where a press is on the clock */
	std::function<void(snurra_ruler &)> fill;
	std::function<void()> on_double_click;   /* the timeline fitted again */
	std::function<void(int x)> on_press;     /* the group sought to there, x across the window */
	/* Pressed and dragged along it: a range between the two, x across the
	 * window (sec 3b); and pressed and let go without a drag. */
	std::function<void(int from_x, int to_x, bool done)> on_drag;
	std::function<void()> on_click;
	int64_t range_from = -1, range_to = -1;   /* the range, shaded; none where not to > from */
	/* The set's markers, a flag each with its name (sec 3b, "Markers"). */
	struct mark {
		int64_t at;   /* timeline frames */
		QString name;
	};
	std::vector<mark> marks;
	/* A marker's flag found at x across the window, -1 none; and told of
	 * a press on it (0), a drag (1), a release after one (2), a click (3). */
	std::function<int(int x)> marker_under;
	std::function<void(int index, int x, int phase)> on_marker;
	/* Buttons at its right end, the rightmost first (the snap's, the
	 * loop's), the clock left of them. */
	QList<QWidget *> rights;

	/* For a finger (`touch`, qtkit_finger): as high as a finger presses,
	 * so the button at its right is a finger's size and a range is drawn
	 * along it by one (the evaluation of 2026-12-24: "snap" was 18 px high
	 * on a phone, where the menu was the only way to it). */
	explicit snurra_ruler(QWidget *parent, bool touch) : snurra_drawn(parent), m_touch(touch) {
		setObjectName(QStringLiteral("snurra-ruler"));
		QFont small = font();
		snurra_scale_font(small, 0.8);
		setFont(small);
		setFixedHeight(touch ? std::max(fontMetrics().height() + 4, snurra_tile::TOUCH) : fontMetrics().height() + 4);
		setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		setAttribute(Qt::WA_StyledBackground);
		setStyleSheet(QStringLiteral("#snurra-ruler { background: palette(window); }"));
	}
	bool touch() const { return m_touch; }
	/* Where the clock's box ends: at the buttons at the right, if shown. */
	int clock_right() const {
		int left = width();
		for (QWidget *one : rights)
			if (!one->isHidden()) left = std::min(left, one->x());
		return left;
	}
	/* Across, where timeline frame `at` is; -1 off every tile. */
	double x_of(double at) const {
		for (const segment &one : segments)
			if (at >= double(one.from) && at <= double(one.to) && one.to > one.from)
				return one.left + (at - double(one.from)) / double(one.to - one.from) * (one.right - one.left);
		return -1;
	}
	/* As x_of, and past the last segment at its scale: a range or a marker
	 * may stand where no track is laid. */
	double x_at(double at) const {
		const double x = x_of(at);
		if (x >= 0 || segments.empty()) return x;
		const segment *last = &segments.front();
		for (const segment &one : segments)
			if (one.to > last->to) last = &one;
		if (last->to <= last->from) return -1;
		return last->right + (at - double(last->to)) / double(last->to - last->from) * (last->right - last->left);
	}

protected:
	/* A press on the ruler seeks there, as an arranger's timeline does
	 * (the evaluation of 2026-12-24: only a track's own waveform did, so
	 * a set's silence before its first lane could not be gone to). Not
	 * on the clock, which says the time and is no place on it. */
	void mousePressEvent(QMouseEvent *event) override {
		const int x = int(event->position().x());
		const int clock_left = clock_said.isEmpty() ? clock_right() : clock_right() - (fontMetrics().horizontalAdvance(clock_said) + 8);
		/* On a marker's flag: it is moved, or gone to. */
		if (marker_under && on_marker && event->button() == Qt::LeftButton && x < clock_left) {
			const int index = marker_under(mapToParent(QPoint(x, 0)).x());
			if (index >= 0) {
				m_marker = index;
				m_pressed_x = x;
				m_dragging = false;
				on_marker(index, mapToParent(QPoint(x, 0)).x(), 0);
				event->accept();
				return;
			}
		}
		m_marker = -1;
		if (on_press && event->button() == Qt::LeftButton && x < clock_left) {
			m_pressed_x = x;
			m_dragging = false;
			on_press(mapToParent(QPoint(x, 0)).x());
			event->accept();
			return;
		}
		m_pressed_x = -1;
		QWidget::mousePressEvent(event);
	}
	/* Dragged past a drag's distance: a range from where it was pressed. */
	void mouseMoveEvent(QMouseEvent *event) override {
		if (m_pressed_x < 0 || !(event->buttons() & Qt::LeftButton) || !on_drag) return QWidget::mouseMoveEvent(event);
		const int x = int(event->position().x());
		if (!m_dragging && std::abs(x - m_pressed_x) < QApplication::startDragDistance()) return;
		m_dragging = true;
		if (m_marker >= 0) on_marker(m_marker, mapToParent(QPoint(x, 0)).x(), 1);
		else on_drag(mapToParent(QPoint(m_pressed_x, 0)).x(), mapToParent(QPoint(x, 0)).x(), false);
		event->accept();
	}
	void mouseReleaseEvent(QMouseEvent *event) override {
		if (m_pressed_x < 0 || event->button() != Qt::LeftButton) return QWidget::mouseReleaseEvent(event);
		const int from = m_pressed_x, x = int(event->position().x());
		m_pressed_x = -1;
		if (m_marker >= 0) {
			const int index = std::exchange(m_marker, -1);
			on_marker(index, mapToParent(QPoint(x, 0)).x(), m_dragging ? 2 : 3);
			m_dragging = false;
			event->accept();
			return;
		}
		if (m_dragging && on_drag) on_drag(mapToParent(QPoint(from, 0)).x(), mapToParent(QPoint(x, 0)).x(), true);
		else if (!m_dragging && on_click) on_click();
		m_dragging = false;
		event->accept();
	}
	void resizeEvent(QResizeEvent *event) override {
		QWidget::resizeEvent(event);
		int edge = width();
		for (QWidget *one : rights) {
			if (one->isHidden()) continue;
			const int wide = one->sizeHint().expandedTo(one->minimumSize()).width();
			edge -= wide;
			one->setGeometry(edge, 0, wide, height());
		}
	}
	void mouseDoubleClickEvent(QMouseEvent *event) override {
		if (on_double_click && event->button() == Qt::LeftButton) {
			on_double_click();
			event->accept();
			return;
		}
		QWidget::mouseDoubleClickEvent(event);
	}
	void paintEvent(QPaintEvent *event) override {
		QWidget::paintEvent(event);
		segments.clear();
		period = 0;
		now = -1;
		range_from = range_to = -1;
		marks.clear();
		clock.clear();
		clock_heard.clear();
		place.clear();
		if (fill) fill(*this);
		setProperty("clock", clock);
		setProperty("place", place);
		clock_said = clock;
		if (segments.empty()) return;
		int64_t from = segments.front().from, to = segments.front().to;
		for (const segment &one : segments) {
			from = std::min(from, one.from);
			to = std::max(to, one.to);
		}
		QPainter painter(this);
		QColor ink = palette().color(QPalette::WindowText);
		QColor faint = ink;
		faint.setAlphaF(0.45f);
		const int h = height();
		/* The range under the marks, the highlight's colour, faint, its
		 * edges whole. */
		if (range_to > range_from && range_from >= 0) {
			const double left = x_at(range_from), right_edge = x_at(range_to);
			QColor shade = palette().color(QPalette::Highlight);
			shade.setAlphaF(0.3f);
			painter.fillRect(QRectF(left, 0, std::max(1.0, right_edge - left), h), shade);
			painter.setPen(palette().color(QPalette::Highlight));
			painter.drawLine(QPointF(left, 0), QPointF(left, h));
			painter.drawLine(QPointF(right_edge, 0), QPointF(right_edge, h));
			setProperty("range_x", QPointF(left, right_edge));
		} else {
			setProperty("range_x", QVariant());
		}
		const QFontMetrics metrics = fontMetrics();
		QVariantList bars, labels, long_ticks;
		/* Nothing said under the set's clock, which covers the right. */
		const int clock_left = clock.isEmpty() ? clock_right() : clock_right() - (metrics.horizontalAdvance(clock) + 8);
		double free_from = -1e9;
		/* The marks not said start under the numbers' line, so a number
		 * runs over none of them. */
		const double under_text = std::min(h - 3.0, metrics.ascent() + 2.0);
		/* A long mark for what is said, a middle one for a bar not said,
		 * a short one for a beat: a long mark is never through a number
		 * (2026-12-24, Xvfb: at two bars a number, every bar's long mark
		 * crossed the number before it, "1|4"). */
		auto mark = [&](double x, int length, const QString &said) {
			/* One that cannot be said where it is -- the one before it
			 * still there, a lane's scale closer than the average, or the
			 * clock -- is a bar's middle mark. */
			const double right = said.isEmpty() ? x : x + 2 + metrics.horizontalAdvance(said);
			if (length == 2 && (said.isEmpty() || x < free_from || right > clock_left)) length = 1;
			painter.setPen(length == 2 ? ink : faint);
			painter.drawLine(QPointF(x, length == 2 ? 0 : length == 1 ? under_text : (under_text + h) / 2.0), QPointF(x, h));
			if (length != 2) return;
			long_ticks << x;
			painter.drawText(QPointF(x + 2, metrics.ascent() + 1), said);
			labels << QPointF(x + 2, right);
			free_from = right + 4;
		};
		/* Said every `each` marks, the fewest that leave room for the
		 * widest number between one said and the next. */
		auto said_each = [](double apart, int wide, std::initializer_list<int> strides) {
			int last = 1;
			for (int stride : strides) {
				last = stride;
				if (apart * stride >= wide) break;
			}
			return last;
		};
		if (period > 0) {
			const double pixels = (x_of(double(to)) - x_of(double(from))) / std::max(1.0, double(to - from)) * period;
			const int each = pixels >= 3 ? 1 : 4;   /* beats too close: bars only */
			const int64_t k0 = int64_t(std::ceil((double(from) - first) / period));
			const int64_t k1 = int64_t(std::floor((double(to) - first) / period));
			const int widest = metrics.horizontalAdvance(QString::number(std::max(std::abs(k0), std::abs(k1)) / 4 + 1)) + 6;
			const int stride = said_each(pixels * 4, widest, { 1, 2, 4, 8, 16, 32, 64, 128, 256 });
			for (int64_t k = k0; k <= k1 && k - k0 < 20000; ++k) {
				const bool bar = ((k % 4) + 4) % 4 == 0;
				if (!bar && (k % each) != 0) continue;
				const double x = x_of(first + double(k) * period);
				if (x < 0) continue;
				if (bar) bars << x;
				const int64_t number = k / 4 + (k >= 0 ? 1 : 0);
				const bool said = bar && ((number - 1) % stride + stride) % stride == 0;
				/* Bars a pixel or two apart and not said: none drawn. */
				if (bar && !said && pixels * 4 < 3) continue;
				mark(x, said ? 2 : bar ? 1 : 0, said ? QString::number(number) : QString());
			}
		} else {
			const double pixels = (x_of(double(to)) - x_of(double(from))) / std::max(1.0, double(to - from)) * rate;
			int step = 1;
			for (int s : { 1, 5, 10, 30, 60, 300 })
				if (pixels * s >= 8) {
					step = s;
					break;
				}
			const int widest = metrics.horizontalAdvance(QStringLiteral("00:00")) + 6;
			const int every = step * said_each(pixels * step, widest, { 1, 2, 6, 12, 60 });
			for (int64_t s = 0; s * rate <= to && s < 100000; s += step) {
				const double x = x_of(double(s * rate));
				if (x < 0) continue;
				const bool said = s % every == 0;
				mark(x, said ? 2 : 0, said ? QStringLiteral("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QLatin1Char('0')) : QString());
			}
		}
		setProperty("labels", labels);
		setProperty("long_ticks", long_ticks);
		setProperty("bars", bars);
		/* The markers: a line its height and its name on a flag at the
		 * top, in an orange that stands off the ground, as Ableton's
		 * locators and rekordbox's memory cues stand on their rulers. */
		QVariantList flags;
		if (!marks.empty()) {
			const QColor flag = snurra_mark_on(QColor(0xe6, 0x7e, 0x22), palette().color(QPalette::Window));
			for (size_t i = 0; i < marks.size(); ++i) {
				const double x = x_at(double(marks[i].at));
				if (x < 0 || x > clock_left) continue;
				const double next = i + 1 < marks.size() ? x_at(double(marks[i + 1].at)) : clock_left;
				painter.setPen(QPen(flag, 2));
				painter.drawLine(QPointF(x, 0), QPointF(x, h));
				const int room = int(std::max(0.0, std::min(next, double(clock_left)) - x - 4));
				const QString said = metrics.elidedText(marks[i].name, Qt::ElideRight, room);
				if (!said.isEmpty()) {
					const QRectF box(x + 1, 0, metrics.horizontalAdvance(said) + 4, metrics.height());
					painter.fillRect(box, flag);
					painter.setPen(snurra_ink_on(flag));
					painter.drawText(box, Qt::AlignCenter, said);
				}
				flags << QPointF(x, double(i));
			}
		}
		setProperty("marker_flags", flags);
		/* The set's clock at the right, over the marks under it
		 * and under the marker, which stands there at the set's end. */
		if (!clock.isEmpty()) {
			const int w = metrics.horizontalAdvance(clock) + 8;
			const QRect box(clock_right() - w, 0, w, h);
			painter.fillRect(box, palette().color(QPalette::Window));
			painter.setPen(ink);
			painter.drawText(box, Qt::AlignCenter, clock);
		}
		if (now >= 0) {
			const double x = x_of(double(now));
			if (x >= 0) {
				painter.setRenderHint(QPainter::Antialiasing);
				painter.setPen(Qt::NoPen);
				painter.setBrush(palette().color(QPalette::Highlight));
				const double r = h * 0.35;
				painter.drawPolygon(QPolygonF({ QPointF(x - r, h - r * 1.6), QPointF(x + r, h - r * 1.6), QPointF(x, h) }));
			}
		}
	}

private:
	bool m_touch = false;
	int m_pressed_x = -1;      /* a press that may become a range, across it */
	int m_marker = -1;         /* a marker's flag pressed */
	bool m_dragging = false;
};

/*
 * The whole set while the timeline is zoomed (the evaluation of
 * 2026-12-24: zoomed in, a scroll bar was all that said where the view
 * was; rekordbox has an overview above its zoomed waveform, Ableton one
 * above its arrangement): a thin strip across the window, every lane's
 * tracks a bar in its own band from the set's start to its end, the part
 * in view outlined, and the playhead. A press or a drag there brings the
 * view to that time, centred on it. What it draws it is asked for at
 * each paint (`fill`), as the ruler is.
 */
class snurra_overview : public QWidget {
public:
	struct span {
		int lane;
		int64_t from, to;   /* timeline frames */
		bool silenced;      /* its lane muted, or left out by a solo */
	};
	std::vector<span> spans;
	int lanes = 0;
	int64_t end = 0;              /* the set's end, or the view's if later */
	int64_t view_from = 0, view_to = 0;
	int64_t now = -1;
	std::function<void(snurra_overview &)> fill;
	std::function<void(int64_t time)> on_press;   /* the view to there */

	explicit snurra_overview(QWidget *parent, bool touch) : QWidget(parent) {
		setObjectName(QStringLiteral("snurra-overview"));
		setAttribute(Qt::WA_StyledBackground);
		setStyleSheet(QStringLiteral("#snurra-overview { background: palette(window); }"));
		setFixedHeight(touch ? snurra_tile::TOUCH * 2 / 3 : fontMetrics().height());
		setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		setCursor(Qt::PointingHandCursor);
		setAccessibleName(QCoreApplication::translate("snurra_node", "The whole set"));
		setToolTip(QCoreApplication::translate("snurra_node", "The whole set, the part in view outlined: press or drag to look there"));
	}
	int64_t time_at(double x) const { return end <= 0 || width() <= 0 ? 0 : int64_t(std::llround(std::clamp(x / width(), 0.0, 1.0) * double(end))); }

protected:
	void mousePressEvent(QMouseEvent *event) override {
		if (event->button() != Qt::LeftButton || !on_press) return QWidget::mousePressEvent(event);
		on_press(time_at(event->position().x()));
		event->accept();
	}
	void mouseMoveEvent(QMouseEvent *event) override {
		if (!(event->buttons() & Qt::LeftButton) || !on_press) return QWidget::mouseMoveEvent(event);
		on_press(time_at(event->position().x()));
		event->accept();
	}
	void paintEvent(QPaintEvent *event) override {
		QWidget::paintEvent(event);
		spans.clear();
		lanes = 0;
		end = 0;
		view_from = view_to = 0;
		now = -1;
		if (fill) fill(*this);
		QVariantList seen;
		for (const span &one : spans) seen << QPointF(double(one.from), double(one.to));
		setProperty("spans", seen);
		setProperty("view", end > 0 ? QPointF(double(view_from) / double(end), double(view_to) / double(end)) : QPointF());
		if (end <= 0 || lanes <= 0) return;
		QPainter painter(this);
		const double w = width(), h = height();
		auto x_of = [&](int64_t at) { return double(at) / double(end) * w; };
		painter.fillRect(rect(), palette().color(QPalette::Base));
		const double band = (h - 2) / lanes;
		/* The text's colour, faint: Mid on Base was all but unseen on a
		 * dark desktop (Xvfb, 2026-12-24). */
		QColor track = palette().color(QPalette::Text), dim = track;
		track.setAlphaF(0.45f);
		dim.setAlphaF(0.15f);
		for (const span &one : spans) {
			const QRectF place(x_of(one.from), 1 + band * one.lane + (band >= 4 ? 0.5 : 0), std::max(1.0, x_of(one.to) - x_of(one.from)),
			                   std::max(1.0, band - (band >= 4 ? 1 : 0)));
			painter.fillRect(place, one.silenced ? dim : track);
		}
		/* The view: shaded and outlined. */
		QColor shade = palette().color(QPalette::Highlight);
		shade.setAlphaF(0.25f);
		const QRectF view(x_of(view_from), 0, std::max(2.0, x_of(view_to) - x_of(view_from)), h);
		painter.fillRect(view, shade);
		painter.setPen(palette().color(QPalette::Highlight));
		painter.drawRect(view.adjusted(0.5, 0.5, -0.5, -0.5));
		if (now >= 0) {
			painter.setPen(palette().color(QPalette::Text));
			painter.drawLine(QPointF(x_of(now), 0), QPointF(x_of(now), h));
		}
	}
};

/*
 * The lanes' grid, held by a layout of its own so the window can say where
 * its lanes have landed: every time the grid is laid out its tiles have
 * their places, and `placed` puts each lane's strip beside its lane
 * (place_strips). One item, the grid.
 *
 * And the timeline's zoom (the evaluation of 2026-12-24: a long set's
 * beats were a pixel apart, with no way to look closer): the grid laid
 * out `zoom` times as wide as the room it has, `scroll` pixels of it to
 * the left of the room -- so the window keeps its width and the lanes
 * move inside it. The tiles stay the window's own children where they
 * were, every place on them still in the window's coordinates, so a drag,
 * a fade and a drop measure as they did; what is outside the room is cut
 * away by the window's edge, the strips' column and, in the drawers look,
 * the shape (reshape).
 */
class snurra_lanes_layout : public QLayout {
public:
	std::function<void()> placed;
	double zoom = 1;   /* 1: fitted to the room */
	int scroll = 0;    /* pixels of the timeline left of the room */
	int held = 0;      /* laid this wide while a lane is dragged; 0: by the room */
	int room = 0;      /* the room it was last given, which invalidate() leaves */
	/* And down (sec 3b, "Lanes' heights"): no taller than `most_height`
	 * where that is set -- the lanes past a screen -- `vscroll` pixels of
	 * them above the room. */
	int most_height = 0;
	int vscroll = 0;
	int full_height() const { return m_grid ? std::max(m_grid->sizeHint().height(), m_grid->minimumSize().height()) : 0; }
	int most_vscroll() const { return std::max(0, full_height() - geometry().height()); }
	/* How wide the timeline is laid out in `room` pixels, and how far it
	 * can be scrolled there. */
	int laid_width(int room) const {
		if (held > 0 && m_grid) return std::max(m_grid->minimumSize().width(), held);
		if (zoom <= 1 || !m_grid) return room;
		return std::max(m_grid->minimumSize().width(), int(std::lround(double(room) * zoom)));
	}
	int most_scroll() const { return std::max(0, laid_width(geometry().width()) - geometry().width()); }

	explicit snurra_lanes_layout(QGridLayout *grid) : m_grid(grid) { addChildLayout(grid); }
	~snurra_lanes_layout() override { delete m_grid; }
	void addItem(QLayoutItem *) override {}
	int count() const override { return m_grid ? 1 : 0; }
	QLayoutItem *itemAt(int index) const override { return index == 0 ? m_grid : nullptr; }
	QLayoutItem *takeAt(int index) override {
		if (index != 0 || !m_grid) return nullptr;
		QLayoutItem *taken = m_grid;
		m_grid = nullptr;
		return taken;
	}
	QSize sizeHint() const override {
		if (!m_grid) return QSize();
		QSize wanted = m_grid->sizeHint();
		if (most_height > 0) wanted.setHeight(std::min(wanted.height(), most_height));
		return wanted;
	}
	QSize minimumSize() const override {
		if (!m_grid) return QSize();
		QSize least = m_grid->minimumSize();
		if (most_height > 0) least.setHeight(std::min(least.height(), most_height));
		return least;
	}
	QSize maximumSize() const override { return QSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX); }
	Qt::Orientations expandingDirections() const override { return Qt::Horizontal; }
	bool hasHeightForWidth() const override { return false; }
	void setGeometry(const QRect &place) override {
		QLayout::setGeometry(place);
		room = place.width();
		if (!m_grid) return;
		const int across = laid_width(place.width());
		scroll = std::clamp(scroll, 0, std::max(0, across - place.width()));
		/* Laid out from the room's left and then moved along by the
		 * scroll: a grid given a place left of its widget's edge puts its
		 * widgets no further left than that edge, narrowed (seen at
		 * -96: the first track at 0, 96 px short). Moved back first, so
		 * whether the grid places them again or not, they move from
		 * where it put them. */
		const int down = most_height > 0 ? std::max(place.height(), full_height()) : place.height();
		vscroll = most_height > 0 ? std::clamp(vscroll, 0, std::max(0, down - place.height())) : 0;
		auto along = [this](const QPoint &by) {
			if (by.isNull()) return;
			for (int i = 0; i < m_grid->count(); ++i)
				if (QWidget *one = m_grid->itemAt(i)->widget()) one->move(one->pos() + by);
		};
		along(m_scrolled);
		m_grid->setGeometry(QRect(place.x(), place.y(), across, down));
		along(QPoint(-scroll, -vscroll));
		m_scrolled = QPoint(scroll, vscroll);
		if (placed) placed();
	}

private:
	QGridLayout *m_grid;
	QPoint m_scrolled;   /* how far its widgets were moved along, and up, last */
};

/*
 * A lane's strip, at its left (the evaluation of 2026-12-24: a mix of
 * lanes had no way to hear one alone, or to take one out, short of each
 * track's own level): its first track's name, mute, solo and the lane's
 * level over every track's own -- an arranger's channel head, as
 * Audacity's track panel and Ardour's have them. Outside the timeline's
 * columns, so it never takes from the scale a drag measures by.
 */
static QString strip_said(const char *text, const char *about = nullptr) {
	return QCoreApplication::translate("snurra_lane_strip", text, about);
}

/*
 * A lane's meter, at its strip's right edge, top to bottom (the evaluation
 * of 2026-12-24: every arranger's track head has one, and a lane's could
 * only be heard): the loudest of what its tracks add to the mix, as heard
 * -- the strip's level, mute and pan in it -- from -48 dBFS to 0, green,
 * then yellow from -9 and red from -3, as the master's drawer and a DJ
 * mixer's channel read; the peak held a second and a half as a line, the
 * bar falling 24 dB a second. Shown from the node's tick.
 */
class snurra_lane_meter : public snurra_drawn {
public:
	static constexpr float FLOOR = -48;
	explicit snurra_lane_meter(QWidget *parent, int across) : snurra_drawn(parent) {
		setObjectName(QStringLiteral("snurra-lane-meter"));
		setFixedWidth(across);
		setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
		setAccessibleName(strip_said("The lane's meter"));
		/* Its level for a screen reader, as a desk's meter reads. */
		snurra_say_state(this, QAccessible::ProgressBar, [this] {
			return m_level <= FLOOR ? strip_said("silent") : strip_said("%1 dB").arg(double(m_level), 0, 'f', 0);
		});
		m_clock.start();
	}
	/* The loudest sample since the last, 0 for none. */
	void show_peak(float peak) {
		const qint64 now = m_clock.elapsed();
		const float since = float(now - m_last) / 1000.0f;
		m_last = now;
		const float db = peak > 0 ? std::max(FLOOR, std::min(0.0f, 20.0f * std::log10(peak))) : FLOOR;
		m_level = std::max(db, m_level - 24.0f * since);
		if (db >= m_hold || now - m_held_at > 1500) {
			m_hold = db;
			m_held_at = now;
		}
		setProperty("level_db", double(m_level));
		setProperty("hold_db", double(m_hold));
		update();
	}

protected:
	void paintEvent(QPaintEvent *) override {
		QPainter painter(this);
		const QRect inside = rect();
		QColor ground = palette().color(QPalette::Base);
		painter.fillRect(inside, ground);
		const int h = inside.height();
		auto y_of = [h](float db) { return int(std::lround(double(h) * double(-db) / double(-FLOOR))); };
		/* Each at 3 to 1 on its ground at least: the yellow and the green
		 * were 2.2 and 2.9 on a light one. */
		auto colour = [ground](float db) {
			return snurra_mark_on(db >= -3 ? QColor(0xc0, 0x39, 0x2b) : db >= -9 ? QColor(0xd4, 0xac, 0x0d) : QColor(0x27, 0xae, 0x60), ground);
		};
		/* Each zone's part of the bar, in its colour. */
		const float zones[][2] = { { FLOOR, -9 }, { -9, -3 }, { -3, 0 } };
		for (const auto &zone : zones) {
			if (m_level <= zone[0]) break;
			const int top = y_of(std::min(m_level, zone[1])), bottom = y_of(zone[0]);
			painter.fillRect(QRect(0, top, width(), bottom - top), colour(zone[0]));
		}
		if (m_hold > FLOOR) {
			const int y = std::min(h - 1, y_of(m_hold));
			painter.fillRect(QRect(0, y, width(), 2), colour(m_hold));
		}
	}

private:
	QElapsedTimer m_clock;
	qint64 m_last = 0, m_held_at = 0;
	float m_level = FLOOR, m_hold = FLOOR;
};

class snurra_lane_strip : public QFrame {
public:
	QLabel *name;
	QToolButton *mute, *solo;
	QSlider *level;
	QDial *pan;
	snurra_lane_meter *meter;
	QToolButton *fold;
	QLabel *folded_name;
	QToolButton *curve;   /* which curve the lane shows and edits */
	QAction *pencil;      /* on its menu: the window's pencil */
	std::function<void()> changed;   /* by the hand */
	std::function<void(int which)> on_curve;
	std::function<void(bool on)> on_pencil;
	/* Folded or unfolded by the hand; its lower edge dragged so many
	 * pixels down the screen (sec 3b, "Lanes' heights"). */
	std::function<void(bool folded)> on_fold;
	std::function<void(double pixels, bool done)> on_height;

	/* For a finger (`touch`, qtkit_finger: Android, or a screen that
	 * takes touch): M and S as large as a finger's press, framed, the
	 * level as high as one pulls -- about 16 px each, they were less than
	 * half a fingertip (the evaluation of 2026-12-24). Under a mouse, as
	 * compact as before. */
	explicit snurra_lane_strip(QWidget *parent, bool touch) : QFrame(parent), m_touch(touch) {
		setObjectName(QStringLiteral("snurra-lane-strip"));
		setAttribute(Qt::WA_StyledBackground);
		setStyleSheet(QStringLiteral("#snurra-lane-strip { background: palette(window); border: 1px solid palette(mid); border-radius: 3px; }"));
		QFont small = font();
		snurra_scale_font(small, 0.85);
		setFont(small);
		/* The meter at the right edge, the rest beside it. */
		QHBoxLayout *across = new QHBoxLayout(this);
		across->setContentsMargins(3, 1, 1, 1);
		across->setSpacing(2);
		QVBoxLayout *column = new QVBoxLayout;
		column->setSpacing(0);
		across->addLayout(column, 1);
		meter = new snurra_lane_meter(this, m_touch ? 8 : 5);
		across->addWidget(meter);
		/* The name, and the pan beside it: a knob, Audacity's and
		 * Ardour's track head's, its middle as it is. */
		QHBoxLayout *top = new QHBoxLayout;
		top->setSpacing(1);
		/* Folded to a strip and back, as Ableton's and Ardour's track
		 * heads fold their tracks: first in the row of buttons, which a
		 * lane too low for its name keeps. */
		fold = new QToolButton(this);
		fold->setObjectName(QStringLiteral("snurra-lane-fold"));
		fold->setCheckable(true);
		fold->setAutoRaise(!m_touch);
		fold->setFocusPolicy(Qt::TabFocus);
		if (m_touch) {
			fold->setFixedSize(snurra_tile::TOUCH, snurra_tile::TOUCH);
			snurra_take_fingers(fold, true);
		} else {
			fold->setFixedSize(fontMetrics().height() + 2, fontMetrics().height() + 2);
		}
		connect(fold, &QToolButton::toggled, this, [this](bool folded) {
			show_fold();
			if (on_fold) on_fold(folded);
		});
		name = new QLabel(this);
		name->setObjectName(QStringLiteral("snurra-lane-name"));
		name->setMinimumWidth(1);
		top->addWidget(name, 1);
		pan = new QDial(this);
		pan->setObjectName(QStringLiteral("snurra-lane-pan"));
		pan->setRange(-100, 100);
		pan->setValue(0);
		pan->setNotchesVisible(false);
		pan->setWrapping(false);
		pan->setFocusPolicy(Qt::TabFocus);
		pan->setAccessibleName(strip_said("The lane's pan"));
		pan->setFixedSize(m_touch ? QSize(snurra_tile::TOUCH, snurra_tile::TOUCH) : QSize(fontMetrics().height() + 4, fontMetrics().height() + 4));
		if (m_touch) snurra_take_fingers(pan, true);
		pan->installEventFilter(this);
		connect(pan, &QDial::valueChanged, this, [this] {
			say_pan();
			if (changed) changed();
		});
		top->addWidget(pan);
		/* Which curve its waveforms show and edit (sec 3b, "Automation"):
		 * none, the level, the EQ's low, mid or high, or the filter --
		 * Ableton's automation chooser in its track head. */
		curve = new QToolButton(this);
		curve->setObjectName(QStringLiteral("snurra-lane-curve"));
		curve->setPopupMode(QToolButton::InstantPopup);
		curve->setAutoRaise(!m_touch);
		curve->setFocusPolicy(Qt::TabFocus);
		curve->setAccessibleName(strip_said("The curve the lane shows and edits"));
		curve->setToolTip(curve->accessibleName());
		/* As high as the pan beside it, so the row is no higher. */
		if (m_touch) {
			curve->setMinimumSize(snurra_tile::TOUCH, snurra_tile::TOUCH);
			curve->setFixedHeight(snurra_tile::TOUCH);
			snurra_take_fingers(curve, true);
		} else {
			curve->setFixedHeight(fontMetrics().height() + 4);
		}
		QMenu *curves = new QMenu(curve);
		for (int which = snurra_tile::CURVE_NONE; which < SNURRA_AUTOMATIONS; ++which) {
			QAction *one = curves->addAction(curve_name(which));
			one->setObjectName(QStringLiteral("snurra-lane-curve-%1").arg(which + 2));
			one->setCheckable(true);
			connect(one, &QAction::triggered, this, [this, which] {
				show_curve(which);
				if (on_curve) on_curve(which);
			});
		}
		curves->addSeparator();
		pencil = curves->addAction(strip_said("Pencil: a drag draws through many points"));
		pencil->setObjectName(QStringLiteral("snurra-lane-pencil"));
		pencil->setCheckable(true);
		pencil->setShortcut(QKeySequence(Qt::Key_B));
		pencil->setShortcutContext(Qt::WidgetShortcut);   /* the window's key; shown here */
		connect(pencil, &QAction::triggered, this, [this](bool on) {
			if (on_pencil) on_pencil(on);
		});
		curve->setMenu(curves);
		top->addWidget(curve);
		column->addLayout(top);
		QHBoxLayout *row = new QHBoxLayout;
		row->setSpacing(1);
		row->addWidget(fold);
		/* Folded, its name beside the way back, in the one row there is. */
		folded_name = new QLabel(this);
		folded_name->setObjectName(QStringLiteral("snurra-lane-folded-name"));
		folded_name->setMinimumWidth(1);
		folded_name->hide();
		row->addWidget(folded_name, 1);
		auto button = [this, row](const char *object, const QString &text, const QString &said) {
			QToolButton *made = new QToolButton(this);
			made->setObjectName(QLatin1String(object));
			made->setCheckable(true);
			made->setAutoRaise(true);
			made->setText(text);
			made->setAccessibleName(said);
			made->setToolTip(said);
			made->setFocusPolicy(Qt::TabFocus);
			if (m_touch) {
				made->setMinimumSize(snurra_tile::TOUCH, snurra_tile::TOUCH);
				made->setAutoRaise(false);   /* flat, a finger cannot tell it from a label */
				snurra_take_fingers(made, true);
			}
			connect(made, &QToolButton::toggled, this, [this] {
				show_lit();
				if (changed) changed();
			});
			row->addWidget(made);
			return made;
		};
		mute = button("snurra-lane-mute", strip_said("M", "a lane's mute"), strip_said("Mute this lane"));
		solo = button("snurra-lane-solo", strip_said("S", "a lane's solo"), strip_said("Solo: only the lanes soloed are heard"));
		level = new QSlider(Qt::Horizontal, this);
		level->setObjectName(QStringLiteral("snurra-lane-level"));
		level->setRange(0, 100);
		level->setValue(100);
		level->setFocusPolicy(Qt::TabFocus);
		level->setAccessibleName(strip_said("The lane's level"));
		level->setToolTip(strip_said("The lane's level, over each of its tracks' own"));
		level->setMinimumWidth(fontMetrics().averageCharWidth() * 7);
		if (m_touch) {
			level->setMinimumHeight(snurra_tile::TOUCH * 5 / 6);
			snurra_take_fingers(level, true);
		}
		connect(level, &QSlider::valueChanged, this, [this] {
			if (changed) changed();
		});
		row->addWidget(level, 1);
		column->addLayout(row);
		column->addStretch(1);
		say_pan();
		show_fold();
		setFixedWidth(std::max(fontMetrics().averageCharWidth() * 16, sizeHint().width()));
		setMouseTracking(true);
	}
	/* A curve's name: what the chooser says it shows. */
	static QString curve_name(int which) { return snurra_tile::curve_name(which); }
	void show_curve(int which) {
		curve->setText(which == snurra_tile::CURVE_NONE ? QStringLiteral("~") : curve_name(which));
		for (QAction *one : curve->menu()->actions()) one->setChecked(one->objectName() == QStringLiteral("snurra-lane-curve-%1").arg(which + 2));
	}
	/* As the lane's first track says, the hand's signals held. */
	void show_lane(const QString &title, int at, bool muted, bool soloed, int panned, bool folded) {
		const QSignalBlocker hold_mute(mute), hold_solo(solo), hold_level(level), hold_pan(pan), hold_fold(fold);
		fold->setChecked(folded);
		m_title = title;
		show_fold();
		pan->setValue(panned);
		say_pan();
		name->setText(name->fontMetrics().elidedText(title, Qt::ElideRight, std::max(1, width() - 8)));
		name->setToolTip(title);
		mute->setChecked(muted);
		solo->setChecked(soloed);
		level->setValue(at);
		show_lit();
	}

protected:
	void resizeEvent(QResizeEvent *event) override {
		QFrame::resizeEvent(event);
		/* A lane too low for two lines keeps its buttons, not its name --
		 * the margins and the frame counted, which a finger's 42 px
		 * buttons under the name left clipped by two (Xvfb, a 57 px lane). */
		/* The pan goes with the name: a finger's knob is as high as the
		 * buttons, and both fit only where the lane is two fingers tall. */
		const QMargins around = layout()->contentsMargins() + contentsMargins();
		const int top = std::max(name->sizeHint().height(), pan->height());
		const bool room = height() >= top + mute->sizeHint().expandedTo(mute->minimumSize()).height() + around.top() + around.bottom();
		/* Folded: its name and the way back, in one row. */
		const bool folded = fold->isChecked();
		name->setVisible(room && !folded);
		pan->setVisible(room && !folded);
		/* The curve's chooser goes with them; the window's menu over a
		 * track chooses it where the lane is too low. */
		curve->setVisible(room && !folded);
		folded_name->setText(folded_name->fontMetrics().elidedText(m_title, Qt::ElideRight, std::max(1, folded_name->width())));
		name->setText(name->fontMetrics().elidedText(m_title, Qt::ElideRight, std::max(1, width() - 8)));
	}

	/* Its lower edge pressed and dragged: the lane's height. A few pixels
	 * at its foot, a finger's more. */
	bool at_lower_edge(const QPointF &at) const { return at.y() >= height() - (m_touch ? 12 : 5); }
	void mousePressEvent(QMouseEvent *event) override {
		if (event->button() == Qt::LeftButton && on_height && at_lower_edge(event->position())) {
			m_sizing = true;
			m_size_y = event->globalPosition().y();
			event->accept();
			return;
		}
		QFrame::mousePressEvent(event);
	}
	void mouseMoveEvent(QMouseEvent *event) override {
		if (m_sizing) {
			on_height(event->globalPosition().y() - m_size_y, false);
			return;
		}
		setCursor(at_lower_edge(event->position()) ? Qt::SizeVerCursor : Qt::ArrowCursor);
		QFrame::mouseMoveEvent(event);
	}
	void mouseReleaseEvent(QMouseEvent *event) override {
		if (m_sizing) {
			m_sizing = false;
			on_height(event->globalPosition().y() - m_size_y, true);
			return;
		}
		QFrame::mouseReleaseEvent(event);
	}
	/* A double-click on the pan puts it back in the middle. */
	bool eventFilter(QObject *watched, QEvent *event) override {
		if (watched == pan && event->type() == QEvent::MouseButtonDblClick) {
			pan->setValue(0);
			return true;
		}
		return QFrame::eventFilter(watched, event);
	}

private:
	QString m_title;
	bool m_touch = false;
	bool m_sizing = false;
	double m_size_y = 0;
	void show_fold() {
		const bool folded = fold->isChecked();
		fold->setText(folded ? QStringLiteral("\u25b8") : QStringLiteral("\u25be"));
		fold->setAccessibleName(folded ? strip_said("Unfold the lane") : strip_said("Fold the lane to a strip"));
		fold->setToolTip(fold->accessibleName());
		for (QWidget *one : { static_cast<QWidget *>(mute), static_cast<QWidget *>(solo), static_cast<QWidget *>(level), static_cast<QWidget *>(meter) })
			one->setVisible(!folded);
		folded_name->setVisible(folded);
		folded_name->setText(m_title);
		folded_name->setToolTip(m_title);
		if (folded) {
			pan->hide();
			name->hide();
			curve->hide();
		}
	}
	void say_pan() {
		const int at = pan->value();
		const QString where = at == 0 ? strip_said("the middle") : at < 0 ? strip_said("%1 left").arg(-at) : strip_said("%1 right").arg(at);
		pan->setToolTip(strip_said("Pan: %1. A double-click puts it in the middle.").arg(where));
	}
	void show_lit() {
		mute->setStyleSheet(mute->isChecked() ? QStringLiteral("QToolButton { background: #c0392b; color: white; border-radius: 2px; }") : QString());
		solo->setStyleSheet(solo->isChecked() ? QStringLiteral("QToolButton { background: #d4ac0d; color: black; border-radius: 2px; }") : QString());
	}
};

snurra_node::snurra_node(QWidget *parent) : QWidget(parent) {
#if SNURRA_GL
	/* Its films' pictures on the card (video_gl.h): made ready before it
	 * is shown, as a window of its own. */
	if (!parent) snurra_video_gl_prepare(this);
#endif
	/* Its size is its own (widen_for_timeline, fit_to_drawers): as wide as
	 * its timeline asks up to the screen's, and taller than the screen
	 * with its top shown (keep_on_screen). qtkit's bound on every window
	 * as it is shown (qtkit 8d2bed8) would cut a tall one at the screen's
	 * height and squeeze its tiles. */
	setProperty("qtkit_own_size", true);
	m_drawers_look = look_with_drawers();
	if (m_drawers_look && see_through()) setAttribute(Qt::WA_TranslucentBackground);
	qCDebug(node_log, "the %s look", m_drawers_look ? "drawers" : "square");
	m_engine = new snurra_engine(this);
	/* The last fade heard out: an empty window goes -- not one following
	 * the decks, empty only until the player it gave them has spread
	 * across them (open_decks). */
	connect(m_engine, &snurra_engine::idle, this, [this] {
		if (!follows_decks()) leave_if_empty();
	});
	setWindowFlag(Qt::FramelessWindowHint);
	setWindowTitle(QStringLiteral("snurra"));
	/* Names shown another way (names.h): once the tiles have their own. */
	connect(&snurra_names::changes(), &snurra_names::changed, this, [this] {
		QTimer::singleShot(0, this, [this] { retitle(); });
	});
	QVBoxLayout *outer = new QVBoxLayout(this);
	outer->setContentsMargins(2, 2, 2, 2);
	outer->setSpacing(0);
	/*
	 * One bar for the window (the holder, 2026-11-21: "Each player only
	 * has one control panel ... with a single top bar with all the close
	 * minimize buttons etc"): what it plays, the controls' handle, the way
	 * to the decks, minimise and close. Held, it moves the window -- a
	 * lone tile's as that tile, so it snaps to another as a title did
	 * (sec 3d); the tiles themselves are dragged by their waveforms.
	 */
	m_bar = new QWidget(this);
	m_bar->setObjectName(QStringLiteral("snurra-bar"));
	m_bar->setAttribute(Qt::WA_StyledBackground);
	m_bar->setStyleSheet(QStringLiteral(
	        "#snurra-bar { background: palette(window); border: 1px solid palette(mid); border-radius: 3px; }"));
	QHBoxLayout *bar = new QHBoxLayout(m_bar);
	bar->setContentsMargins(6, 1, 2, 1);
	bar->setSpacing(2);
	m_bar_title = new QLabel(QStringLiteral("snurra"), m_bar);
	m_bar_title->setObjectName(QStringLiteral("snurra-bar-title"));
	m_bar_title->setCursor(Qt::OpenHandCursor);
	m_bar_title->setMinimumWidth(1);
	m_bar_title->installEventFilter(this);
	bar->addWidget(m_bar_title, 1);
	m_bar_controls = new QToolButton(m_bar);
	m_bar_controls->setObjectName(QStringLiteral("snurra-bar-controls"));
	m_bar_controls->setAutoRaise(true);
	m_bar_controls->setCheckable(true);
	m_bar_controls->setArrowType(Qt::DownArrow);
	m_bar_controls->setAccessibleName(tr("Pull the controls out"));
	m_bar_controls->setToolTip(m_bar_controls->accessibleName());
	connect(m_bar_controls, &QToolButton::toggled, this, [this](bool out) {
		if (out) {
			if (snurra_tile *tile = panel_tile()) tile->set_controls(true);
		} else {
			for (snurra_tile *tile : m_tiles) tile->set_controls(false);
		}
	});
	bar->addWidget(m_bar_controls);
	m_bar_picture = new QToolButton(m_bar);
	m_bar_picture->setObjectName(QStringLiteral("snurra-bar-picture"));
	m_bar_picture->setAutoRaise(true);
	m_bar_picture->setCheckable(true);
	m_bar_picture->setText(tr("video"));
	m_bar_picture->setAccessibleName(tr("Show the video"));
	m_bar_picture->setToolTip(m_bar_picture->accessibleName());
	m_bar_picture->hide();   /* until a tile has a picture */
	connect(m_bar_picture, &QToolButton::toggled, this, [this](bool open) {
		m_picture_open = open;
		if (snurra_tile *tile = picture_tile()) tile->set_video_open(open);
	});
	bar->addWidget(m_bar_picture);
	QToolButton *decks = new QToolButton(m_bar);
	decks->setObjectName(QStringLiteral("snurra-bar-decks"));
	decks->setAutoRaise(true);
	decks->setText(tr("decks"));
	decks->setAccessibleName(tr("Open in the decks"));
	decks->setToolTip(tr("This player onto a DJ's decks, each track on its deck"));
	connect(decks, &QToolButton::clicked, this, &snurra_node::open_decks);
	bar->addWidget(decks);
	m_bar_decks = decks;
	/* The master section (the holder, 2026-11-25: "In the player we mess
	 * around mostly with the master section"): the window's engine's
	 * level, EQ and limiter, with a meter, in a small window of its own
	 * beside this one, opened and closed here. */
	QToolButton *master = new QToolButton(m_bar);
	master->setObjectName(QStringLiteral("snurra-bar-master"));
	master->setAutoRaise(true);
	master->setCheckable(true);
	master->setText(tr("master"));
	master->setAccessibleName(tr("The master section"));
	master->setToolTip(tr("The master: level, EQ and limiter of all that is sent out, with a meter"));
	connect(master, &QToolButton::toggled, this, [this](bool open) { show_master(open); });
	bar->addWidget(master);
	m_bar_master = master;
	/* Stems for the track shown, where it has none yet: in a window the
	 * tile's own title row is the bar, so its "stems" is here (the
	 * holder, 2026-12-14: "Still no idea how to control stems"); they
	 * come as lanes, each with its own level. */
	m_bar_stems = new QToolButton(m_bar);
	m_bar_stems->setObjectName(QStringLiteral("snurra-bar-stems"));
	m_bar_stems->setAutoRaise(true);
	m_bar_stems->setText(tr("stems"));
	m_bar_stems->hide();
#ifdef CONFIG_SNURRA_STEMS
	connect(m_bar_stems, &QToolButton::clicked, this, [this] {
		if (snurra_tile *tile = panel_tile()) separate(tile);
	});
#endif
	bar->addWidget(m_bar_stems);
	/* All this window plays, as it is played (recording.h): on the bar,
	 * where the time it has run is in sight. */
	m_bar_record = new snurra_record_button([this](bool) { return m_engine; }, m_bar);
	m_bar_record->setAutoRaise(true);
	m_bar_record->setObjectName(QStringLiteral("snurra-bar-record"));
	bar->addWidget(m_bar_record);
	/* A recording going is kept in sight: it says how long it has run. */
	connect(m_bar_record, &QToolButton::toggled, this, [this] { fit_bar(); });
	m_bar_more = new QToolButton(m_bar);
	m_bar_more->setObjectName(QStringLiteral("snurra-bar-more"));
	m_bar_more->setAutoRaise(true);
	m_bar_more->setText(QStringLiteral("\u22ef"));
	m_bar_more->setAccessibleName(tr("More"));
	m_bar_more->setToolTip(tr("What the bar has no room for"));
	m_bar_more->hide();
	connect(m_bar_more, &QToolButton::clicked, this, &snurra_node::bar_more_menu);
	bar->addWidget(m_bar_more);
	QToolButton *minimise = new QToolButton(m_bar);
	minimise->setAutoRaise(true);
	minimise->setIcon(style()->standardIcon(QStyle::SP_TitleBarMinButton));
	minimise->setAccessibleName(tr("Minimise"));
	minimise->setToolTip(minimise->accessibleName());
	connect(minimise, &QToolButton::clicked, this, &QWidget::showMinimized);
	bar->addWidget(minimise);
	QToolButton *close = new QToolButton(m_bar);
	close->setObjectName(QStringLiteral("snurra-bar-close"));
	close->setAutoRaise(true);
	close->setIcon(style()->standardIcon(QStyle::SP_TitleBarCloseButton));
	close->setAccessibleName(tr("Close"));
	close->setToolTip(close->accessibleName());
	connect(close, &QToolButton::clicked, this, &snurra_node::close_all);
	bar->addWidget(close);
	m_bar_fixed = { m_bar_controls, minimise, close };
	snurra_tab_only(m_bar);
	outer->addWidget(m_bar);
#ifdef CONFIG_SNURRA_LYRICS
	/* The words sung, under the bar: of the track heard most; no room
	 * taken without any (lyric_strip.h). */
	outer->addWidget(new snurra_lyric_strip([this] { return m_tiles; }, this));
#endif
	snurra_ruler *bars = new snurra_ruler(this, qtkit_finger());
	bars->fill = [this](snurra_ruler &made) { fill_ruler(made); };
	/* For a screen reader the set's clock: where it is, of how long, and
	 * in which bar -- asked afresh, as a paint does. */
	bars->setAccessibleName(tr("The set's timeline"));
	snurra_say_state(bars, QAccessible::Clock, [bars] {
		bars->segments.clear();
		bars->period = 0;
		bars->now = -1;
		bars->clock.clear();
		bars->clock_heard.clear();
		bars->place.clear();
		if (bars->fill) bars->fill(*bars);
		return bars->place.isEmpty() ? bars->clock_heard : tr("%1, bar %2").arg(bars->clock_heard, bars->place);
	});
	bars->on_double_click = [this] { fit_timeline(); };
	bars->on_press = [this](int x) {
		if (m_tiles.isEmpty()) return;
		const int64_t at = time_at_x(x);
		qCDebug(node_log, "the ruler pressed at x %d: the group to %.2f s", x, double(at) / m_engine->rate());
		seek_timeline(at);
	};
	m_ruler = bars;
	/* Snapping said and chosen by the ruler, as an arranger's grid
	 * button is by its timeline (the evaluation of 2026-12-24: Shift held
	 * was the only way to place a lane off the beat, and nothing said a
	 * lane would snap). */
	m_snap = snap_kept();
	m_snap_button = new QToolButton(bars);
	m_snap_button->setObjectName(QStringLiteral("snurra-snap-button"));
	m_snap_button->setCheckable(true);
	m_snap_button->setAutoRaise(true);
	m_snap_button->setFocusPolicy(Qt::TabFocus);
	m_snap_button->setFont(bars->font());
	m_snap_button->setText(tr("snap", "the ruler's button: snapping to beats"));
	m_snap_button->setAccessibleName(tr("Snap to beats"));
	m_snap_button->setToolTip(tr("Snap to beats: a lane moved or a track dropped comes in on a beat of the lanes under it. Shift held while dragging does the other. Held down: what it snaps to, a bar, a beat, half a beat or a sixteenth."));
	m_snap_button->setChecked(m_snap);
	/* For a finger, a finger's size, framed -- flat, a finger cannot tell
	 * it from the ruler's numbers -- and pressed by a finger of its own. */
	if (bars->touch()) {
		m_snap_button->setMinimumSize(snurra_tile::TOUCH, snurra_tile::TOUCH);
		m_snap_button->setAutoRaise(false);
		snurra_take_fingers(m_snap_button, true);
		qCDebug(node_log, "the ruler and its snap button a finger's size, %d px", snurra_tile::TOUCH);
	}
	connect(m_snap_button, &QToolButton::toggled, this, [this](bool on) { set_snap(on, true); });
	/* Its grid held down, as a tool button's menu is: a click turns
	 * snapping on and off, a hold -- a mouse's or a finger's -- chooses
	 * what it snaps to. */
	QMenu *grids = new QMenu(m_snap_button);
	grids->setObjectName(QStringLiteral("snurra-snap-grids"));
	connect(grids, &QMenu::aboutToShow, this, [this, grids] {
		grids->clear();
		add_snap_grids(grids);
	});
	m_snap_button->setMenu(grids);
	m_snap_button->setPopupMode(QToolButton::DelayedPopup);
	m_snap_grid = snap_grid_kept();
	show_snap();
	/* Looping the range, by the snap: Ableton's loop switch by its
	 * arrangement's ruler, Audacity's by its transport. */
	m_loop_button = new QToolButton(bars);
	m_loop_button->setObjectName(QStringLiteral("snurra-loop-button"));
	m_loop_button->setCheckable(true);
	m_loop_button->setAutoRaise(true);
	m_loop_button->setFocusPolicy(Qt::TabFocus);
	m_loop_button->setFont(bars->font());
	m_loop_button->setText(tr("loop", "the ruler's button: looping the range"));
	m_loop_button->setAccessibleName(tr("Loop the range"));
	m_loop_button->setToolTip(tr("Loop the range: drawn along the ruler, or with Shift on the lanes, it plays again from its start as its end is reached."));
	if (bars->touch()) {
		m_loop_button->setMinimumSize(snurra_tile::TOUCH, snurra_tile::TOUCH);
		m_loop_button->setAutoRaise(false);
		snurra_take_fingers(m_loop_button, true);
	}
	connect(m_loop_button, &QToolButton::toggled, this, [this](bool on) { set_looping(on); });
	bars->rights = { m_snap_button, m_loop_button };
	/* Dragged along, a range; pressed and let go, none -- the press has
	 * put the playhead there, as Audacity's click on its timeline does. */
	bars->on_drag = [this](int from_x, int to_x, bool done) { draw_range(from_x, to_x, done); };
	bars->on_click = [this] {
		if (has_range()) set_range(-1, -1);
	};
	bars->marker_under = [this](int x) { return marker_at(x); };
	bars->on_marker = [this](int index, int x, int phase) { marker_pressed(index, x, phase); };
	/* Its own menu -- the markers', and the window's -- for a right
	 * click, and for a finger held on it. */
	bars->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(bars, &QWidget::customContextMenuRequested, this, [this, bars](const QPoint &at) {
		const QPoint local = bars->mapToParent(at);
		QContextMenuEvent asked(QContextMenuEvent::Mouse, local, bars->mapToGlobal(at));
		contextMenuEvent(&asked);
	});
	if (bars->touch()) snurra_menu_on_hold(bars);
	/* Over the lanes, the range shaded as on the ruler; no press of its
	 * own. */
	m_range_shade = new QWidget(this);
	m_range_shade->setObjectName(QStringLiteral("snurra-range-shade"));
	m_range_shade->setAttribute(Qt::WA_TransparentForMouseEvents);
	m_range_shade->setAttribute(Qt::WA_StyledBackground);
	m_range_shade->hide();
	/* The lanes' strips at the left, the timeline beside them: the ruler
	 * and the lanes start where the strips end, so its scale is the
	 * lanes' alone. Room kept for the strips by a spacer in each row, the
	 * strips themselves placed beside their lanes (place_strips). */
	m_overview = new snurra_overview(this, qtkit_finger());
	m_overview->fill = [this](snurra_overview &made) { fill_overview(made); };
	m_overview->on_press = [this](int64_t at) { look_at(at); };
	m_overview->hide();   /* while zoomed */
	outer->addWidget(m_overview);
	QHBoxLayout *ruler_row = new QHBoxLayout;
	ruler_row->setSpacing(0);
	m_strip_room_ruler = new QWidget(this);
	m_strip_room_ruler->hide();
	ruler_row->addWidget(m_strip_room_ruler);
	ruler_row->addWidget(m_ruler, 1);
	outer->addLayout(ruler_row);
	m_grid = new QGridLayout;
	m_grid->setHorizontalSpacing(2);
	m_grid->setVerticalSpacing(0);   /* drawers meet their tiles */
	QHBoxLayout *body = new QHBoxLayout;
	body->setSpacing(0);
	/* The strips' column as high as the lanes, over the tiles: a lane
	 * scrolled to the left goes under it. */
	m_strip_room = new QWidget(this);
	m_strip_room->setObjectName(QStringLiteral("snurra-strip-room"));
	m_strip_room->setAttribute(Qt::WA_StyledBackground);
	m_strip_room->setStyleSheet(QStringLiteral("#snurra-strip-room { background: palette(window); }"));
	m_strip_room->hide();
	body->addWidget(m_strip_room);
	/* The lanes, and under them the scroll bar while zoomed, the
	 * timeline's width. */
	QVBoxLayout *timeline = new QVBoxLayout;
	timeline->setSpacing(0);
	m_lanes = new snurra_lanes_layout(m_grid);
	m_lanes->placed = [this] { place_strips(); };
	timeline->addLayout(m_lanes);
	m_scroll_bar = new QScrollBar(Qt::Horizontal, this);
	m_scroll_bar->setObjectName(QStringLiteral("snurra-timeline-scroll"));
	m_scroll_bar->setFocusPolicy(Qt::NoFocus);
	m_scroll_bar->hide();
	connect(m_scroll_bar, &QScrollBar::valueChanged, this, [this](int to) {
		if (to == m_lanes->scroll) return;
		m_lanes->scroll = to;
		relay_timeline();
	});
	timeline->addWidget(m_scroll_bar);
	body->addLayout(timeline, 1);
	/* At the lanes' right, while they pass the screen: down the lanes; a
	 * finger's width on a touch screen, where it is what a finger moves. */
	m_vscroll_bar = new QScrollBar(Qt::Vertical, this);
	m_vscroll_bar->setObjectName(QStringLiteral("snurra-lanes-scroll"));
	m_vscroll_bar->setFocusPolicy(Qt::NoFocus);
	m_vscroll_bar->setAccessibleName(tr("The lanes, scrolled down"));
	if (qtkit_finger()) m_vscroll_bar->setFixedWidth(snurra_tile::TOUCH * 2 / 3);
	m_vscroll_bar->hide();
	connect(m_vscroll_bar, &QScrollBar::valueChanged, this, [this](int to) {
		if (to == m_lanes->vscroll) return;
		m_lanes->vscroll = to;
		relay_timeline();
	});
	body->addWidget(m_vscroll_bar);
	outer->addLayout(body);
	/* Under the lanes and their strips, the window's width: the control
	 * panel and the master's drawer. Beside the strips' column, as they
	 * were, a phone's panel lost a third of its width to the column's
	 * empty room under the strips (Xvfb, 380 px: 240 for the panel), and
	 * no arranger puts its editor beside its tracks' heads. */
	m_under = new QVBoxLayout;
	m_under->setSpacing(0);
	outer->addLayout(m_under);
	outer->addStretch(1);
	/* Resizeable, though frameless: the grip in the corner. */
	/* Over the bottom right corner rather than in a row of its own: a row
	 * the tiles do not fill was a strip of nothing under them, cut away
	 * by the shape, where a drop by the bottom edge then landed. */
	QSizeGrip *grip = new QSizeGrip(this);
	grip->resize(grip->sizeHint());

	setFocusPolicy(Qt::StrongFocus);
	/* The window's keys from the first: with the focus left to Qt, the
	 * first control Tab reaches would have it, and space press it. */
	setFocus();
	m_trains = new QTimer(this);
	m_trains->setInterval(100);
	connect(m_trains, &QTimer::timeout, this, &snurra_node::run_trains);
	m_trains->start();

	setAcceptDrops(true);
	/* Where a tile dropped here would go: a strip along that edge, over the
	 * tiles, taking no input so the drag goes on through it. */
	m_drop_hint = new QWidget(this);
	m_drop_hint->setAttribute(Qt::WA_TransparentForMouseEvents);
	m_drop_hint->setAttribute(Qt::WA_StyledBackground);
	m_drop_hint->setStyleSheet(QStringLiteral("background: palette(highlight);"));
	m_drop_hint->hide();
}

snurra_node::~snurra_node() {
	/* First: the sockets are children, deleted by QWidget's destructor after
	 * this one has destroyed m_taking -- and a socket going says
	 * disconnected, whose handler here read m_taking (ThreadSanitizer: a
	 * use after free, at every exit with a take open). */
	for (QLocalSocket *socket : findChildren<QLocalSocket *>()) socket->disconnect(this);
#ifdef CONFIG_SNURRA_FOLLOWERS
	/* While the engine, a child as it is, is here: its followers leave it. */
	delete m_rack;
#endif
	delete m_marker;
	if (m_server) {
		m_server->close();
		QLocalServer::removeServer(m_path);
	}
}

bool snurra_node::listen() {
	m_path = snurra_wire::runtime_directory() + QStringLiteral("/%1.sock").arg(QCoreApplication::applicationPid());
	QLocalServer::removeServer(m_path);
	m_server = new QLocalServer(this);
	m_server->setSocketOptions(QLocalServer::UserAccessOption);
	if (!m_server->listen(m_path)) {
		m_listen_error = QStringLiteral("cannot listen at %1: %2").arg(m_path, m_server->errorString());
		return false;
	}
	connect(m_server, &QLocalServer::newConnection, this, &snurra_node::accept);
	/* Whether a deck view has headphones a tile here could be heard in:
	 * asked now and every two seconds -- not while a drag asks for itself. */
	m_listener_poll = new QTimer(this);
	m_listener_poll->setInterval(2000);
	connect(m_listener_poll, &QTimer::timeout, this, [this] {
		if (m_drag_from.isNull()) ask_where();
	});
	m_listener_poll->start();
	QTimer::singleShot(0, this, [this] { ask_where(); });
	return true;
}

bool snurra_node::take_controllers(const QString &player) {
	if (m_controller) return true;
	m_controller = new snurra_controller(
	        player,
	        [this](const QString &control, snurra_control_kind, const snurra_midi_event &event) {
		        /* Buttons, on their press. */
		        if (event.kind == snurra_midi_event::note_off || (event.kind == snurra_midi_event::cc && event.value < 64)) return;
		        if (m_tiles.isEmpty()) return;
		        bool playing = false;
		        for (snurra_tile *tile : m_tiles) playing = playing || tile->playing();
		        if (control == QLatin1String("play")) play_group(m_tiles.first(), !playing);
		        else if (control == QLatin1String("stop") && playing) play_group(m_tiles.first(), false);
	        },
	        this);
	if (!m_controller->open()) {
		delete m_controller;
		m_controller = nullptr;
		return false;
	}
	for (snurra_tile *tile : m_tiles) name_controls(tile);
	return true;
}

void snurra_node::name_controls(snurra_tile *tile) {
	if (m_controller) m_controller->name_widget(tile->play_button(), QStringLiteral("play"));
}

void snurra_node::show_sockets() {
	for (snurra_tile *tile : m_tiles) tile->set_listen_available(!m_peer_listeners.isEmpty());
}

/* The plug into this tile (project.md sec 3f): the deck view with
 * headphones is asked to mirror it, as it mirrors a deck of its own. */
void snurra_node::listen_at(snurra_tile *tile, bool on) {
	if (m_peer_listeners.isEmpty()) return;
	for (snurra_tile *other : m_tiles)
		if (other != tile) other->set_listened(false);
	snurra_wire::message listen;
	listen.type = snurra_wire::LISTEN;
	listen.path = m_path;
	listen.index = on ? int(m_tiles.indexOf(tile)) : -1;
	QLocalSocket *socket = new QLocalSocket(this);
	connect(socket, &QLocalSocket::connected, this, [socket, listen] {
		socket->write(snurra_wire::encode(listen));
		socket->disconnectFromServer();
	});
	connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
	connect(socket, &QLocalSocket::errorOccurred, socket, &QObject::deleteLater);
	socket->connectToServer(m_peer_listeners.constBegin().key());
}

void snurra_node::accept() {
	while (QLocalSocket *socket = m_server->nextPendingConnection()) watch(socket);
}

void snurra_node::watch(QLocalSocket *socket) {
	auto buffer = std::make_shared<QByteArray>();
	connect(socket, &QLocalSocket::readyRead, this, [this, socket, buffer] {
		buffer->append(socket->readAll());
		for (const snurra_wire::message &m : snurra_wire::decode(*buffer)) handle(socket, m);
	});
	connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
}

void snurra_node::send(QLocalSocket *socket, const snurra_wire::message &m) {
	if (socket && socket->state() == QLocalSocket::ConnectedState) socket->write(snurra_wire::encode(m));
}

snurra_tile *snurra_node::add_tile(const snurra_tile_state &state, bool held) {
	/*
	 * A stem file is a stack of its own (project.md sec 3e, step 1): a lane
	 * a stem, the mix left out, from the start of the timeline -- below
	 * what is here, since a lane cannot yet start later than the
	 * timeline does (sec 3b). Played or paused together, as lanes are;
	 * the first holds the controls. The first stem's tile is returned.
	 */
#ifdef CONFIG_SNURRA_STEMS
	const QStringList stems = state.audio_track < 0 ? snurra_stem_names(state.source) : QStringList();
#else
	const QStringList stems;   /* built without stems: a stem file plays as its mix */
#endif
	if (!stems.isEmpty()) {
		int row = state.row;
		if (!m_tiles.isEmpty()) {
			row = 0;
			for (snurra_tile *tile : m_tiles) row = qMax(row, tile->row() + 1);
		}
		snurra_tile *first = nullptr;
		for (int i = 0; i < stems.size(); ++i) {
			snurra_tile_state stem = state;
			stem.audio_track = i + 1;
			stem.row = row + i;
			stem.column = 0;
			stem.controls = state.controls && i == 0;
			snurra_tile *tile = add_tile(stem, held);
			if (!first) first = tile;
		}
		return first;
	}
	snurra_deck::start_t start = snurra_tile::start_for(state, m_engine->rate());
	start.held = held;
	start.anchored = held;   /* in step with a giver: only a handover's taker */
	snurra_tile *tile = new snurra_tile(state, m_engine->add(start), this);
	tile->take_drawers_out();
	tile->set_bar_shown(false);
	name_controls(tile);
	connect(tile, &snurra_tile::listen_requested, this, [this](snurra_tile *asking, bool on) { listen_at(asking, on); });
	tile->set_listen_available(!m_peer_listeners.isEmpty());
	connect(tile, &snurra_tile::handle_moved, this, &snurra_node::handle_moved);
	connect(tile, &snurra_tile::handle_released, this, &snurra_node::handle_released);
	connect(tile, &snurra_tile::touched, this, [this](snurra_tile *touched) {
		m_current = touched;
		/* The arrangement before whatever the press goes on to do. */
		m_pressed = arrangement();
		/* The panel follows the hand: out, it moves to the tile touched. */
		if (!touched->controls())
			for (snurra_tile *other : m_tiles)
				if (other->controls()) {
					touched->set_controls(true);
					break;
				}
		show_bar();
	});
	tile->set_grouped(true);
	connect(tile, &snurra_tile::play_requested, this, &snurra_node::play_group);
	connect(tile, &snurra_tile::drawers_changed, this, [this] {
		fit_to_drawers();
		/* A picture found or opened that is not the window's: closed
		 * once it has said so -- one picture to a window. */
		QTimer::singleShot(0, this, [this] { show_picture(); });
	});
	connect(tile, &snurra_tile::timing_changed, this, &snurra_node::timing_changed);
	connect(tile, &snurra_tile::nudge_requested, this, &snurra_node::nudge_lane);
	connect(tile, &snurra_tile::sync_requested, this, [this](snurra_tile *asking) { sync(asking); });
	connect(tile, &snurra_tile::key_sync_requested, this, [this](snurra_tile *asking) { sync_key(asking); });
#ifdef CONFIG_SNURRA_STEMS
	connect(tile, &snurra_tile::stems_requested, this, [this](snurra_tile *asking) { separate(asking); });
#endif
	connect(tile, &snurra_tile::seek_requested, this, &snurra_node::seek_group);
	connect(tile, &snurra_tile::shift_requested, this, &snurra_node::shift_lane);
	connect(tile, &snurra_tile::trim_requested, this, &snurra_node::trim);
	connect(tile, &snurra_tile::height_requested, this, [this](snurra_tile *sizing, double pixels, bool done) { size_lane(sizing->row(), pixels, done); });
	connect(tile, &snurra_tile::range_requested, this, [this](snurra_tile *, double from_x, double to_x, bool done) {
		draw_range(mapFromGlobal(QPointF(from_x, 0)).x(), mapFromGlobal(QPointF(to_x, 0)).x(), done);
	});
	connect(tile, &snurra_tile::cross_requested, this, &snurra_node::cross_out);
	/* A curve's points onto the snap's grid, and the pencil as the
	 * window has it. */
	tile->set_point_snap([this, held = QPointer<snurra_tile>(tile)](qint64 track_us) { return held ? snapped_track_us(held, track_us) : track_us; });
	/* A step of that grid in the track's own time, for the pencil's shapes. */
	tile->set_point_step([this, held = QPointer<snurra_tile>(tile)]() -> qint64 {
		double first = 0, period = 0;
		if (!m_snap || !held || !ruler_grid(first, period)) return 0;
		return snurra_frames_to_us(std::llround(period * snap_beats() * std::max(0.01, double(held->deck()->tempo()))), m_engine->rate());
	});
	tile->set_pencil(m_pencil);
	tile->set_pencil_shape(m_pencil_shape);
	connect(tile, &snurra_tile::automation_edited, this, [this](snurra_tile *edited_on, int curve) {
		qCInfo(node_log, "%s: its automation's curve %d drawn, %lld points", qPrintable(QFileInfo(edited_on->state().source).fileName()), curve,
		       (long long)edited_on->automation(curve).size());
		edited("a lane's automation");
	});
	connect(tile, &snurra_tile::fade_set, this, [this](snurra_tile *fading, bool in, qint64 length_us, bool done) {
		cross_fade(fading, in, length_us, done);
		if (done) edited(in ? "a fade in" : "a fade out");
	});
	/* Dropped on the full-screen picture, where nothing else of the window
	 * shows -- no place along the timeline to drop at: lanes of their
	 * own, coming in where it ends, as the library's play (2026-12-12). */
	connect(tile, &snurra_tile::files_dropped, this,
	        [this](const QStringList &files) { add_lanes(files, timeline_end()); });
	connect(tile, &snurra_tile::controls_changed, this, [this](snurra_tile *changed) {
		if (m_moving_panel) return;
		/* One panel (the holder, 2026-11-21: "Each player only has one
		 * control panel"): out on this tile, in on every other. */
		m_moving_panel = true;
		if (changed->controls())
			for (snurra_tile *other : m_tiles)
				if (other != changed && other->controls()) other->set_controls(false);
		m_moving_panel = false;
		show_bar();
		setUpdatesEnabled(false);
		lay_out_timeline();
		setUpdatesEnabled(true);
		/* What plays is what can be stopped (sec 3c): with no controls
		 * out anywhere, the group stops. */
		fit_to_drawers();
		for (snurra_tile *other : m_tiles)
			if (other->controls()) return;
		for (snurra_tile *other : m_tiles)
			if (other->playing()) other->set_playing(false);
	});
	connect(tile, &snurra_tile::close_requested, this, [this](snurra_tile *closing) {
		remove_tile(closing);
		leave_if_empty();
	});
	m_tiles.append(tile);
	m_track_ids.insert(tile, m_next_track_id++);
	if (!m_restoring) forget_edits("a track came");
	place_tiles();
	return tile;
}

void snurra_node::place_tiles() {
	/*
	 * Rows and columns renumbered to close the gaps a tile leaving makes,
	 * in their order, and the grid laid out again in one go with updates
	 * held, so a merge is one repaint rather than one per tile.
	 */
	QMap<int, int> rows;
	QMap<int, int> columns;
	for (snurra_tile *tile : m_tiles) {
		rows.insert(tile->row(), 0);
		columns.insert(tile->column(), 0);
	}
	int n = 0;
	for (auto it = rows.begin(); it != rows.end(); ++it) it.value() = n++;
	n = 0;
	for (auto it = columns.begin(); it != columns.end(); ++it) it.value() = n++;

	/* Each lane three rows of the grid: its upward drawers, its tiles,
	 * its downward drawers (project.md sec 3b) -- so every waveform of a
	 * lane is on one line whatever is open, and a row of drawers all
	 * closed takes no room. Spare height goes below the last lane. */
	setUpdatesEnabled(false);
	for (snurra_tile *tile : m_tiles) tile->set_place(rows.value(tile->row()), columns.value(tile->column()));
	/* One panel: tiles joined with their controls out keep them out on
	 * one -- the one last touched, else the first. */
	m_moving_panel = true;
	snurra_tile *keep = nullptr;
	for (snurra_tile *tile : ordered())
		if (tile->controls() && (!keep || tile == m_current)) keep = tile;
	for (snurra_tile *tile : m_tiles)
		if (tile != keep && tile->controls()) tile->set_controls(false);
	m_moving_panel = false;
	lay_out_timeline();
	setUpdatesEnabled(true);
	/* As wide as it was, or as the tiles ask -- a few lines a tile -- and
	 * never wider than the screen: what a long lane needs is room, and the
	 * scale gives it (the holder, 2026-11-18: proportional "without going
	 * off screen"). */
	/* Narrower only where something went -- a track taken out, a preview
	 * given up -- or before it is shown: fitted down at every layout, a
	 * window went 192 px, 220, 192 again as the panel moved between two
	 * tracks whose panels say their jumps and tempos in other words, and
	 * after a drop it was 241 or 223 at random (2026-12-23). Wider wherever
	 * the timeline needs it. */
	const bool narrow = m_may_narrow || !isVisible();
	m_may_narrow = false;
	const int kept = width();
	fit_lanes_height();
	m_resizing_self = true;
	adjustSize();
	if (m_width_chosen) resize(kept, height());
	else if (!narrow) resize(std::max(kept, width()), height());
	m_resizing_self = false;
	widen_for_timeline(narrow);

	retitle();
	reshape();
}

/* Titled by what it plays -- the first tile's file, and how many more --
 * so a taskbar or a window switcher tells windows apart; and the bar. */
void snurra_node::retitle() {
	snurra_tile *first = nullptr;
	for (snurra_tile *tile : m_tiles)
		if (!first || tile->row() < first->row() || (tile->row() == first->row() && tile->column() < first->column()))
			first = tile;
	QString title = QStringLiteral("snurra");
	if (first) {
		title = snurra_title_of(first->state().source);
		if (m_tiles.size() > 1) title += QStringLiteral(" +%1").arg(m_tiles.size() - 1);
	}
	setWindowTitle(title);
	show_bar();
}

/* The bar says what the window plays -- the tile last touched, else the
 * first -- and whether the controls are out. */
void snurra_node::show_bar() {
	snurra_tile *shown = panel_tile();
	QString said = shown ? shown->title() : QStringLiteral("snurra");
	if (m_tiles.size() > 1) said += QStringLiteral("  (%1)").arg(tr("%n tracks", nullptr, int(m_tiles.size())));
	m_bar_title->setText(said);
	/* Stems to make, or kept to open, for the track shown. */
	m_offer_stems = false;
#ifdef CONFIG_SNURRA_STEMS
	if (shown && QFileInfo(shown->state().source).isFile() && shown->state().audio_track < 0 && shown->state().player.empty()
	    && snurra_stem_names(shown->state().source).isEmpty()) {
		const bool kept = !snurra_separation::kept(shown->state().source).isEmpty();
		m_offer_stems = kept || !snurra_separation::program().isEmpty();
		m_bar_stems->setAccessibleName(kept ? tr("Open its stems") : tr("Make stems"));
		m_bar_stems->setToolTip(kept ? tr("Its stems, made before, as lanes: drums, bass, other and vocals, each with its own level")
		                             : tr("Separate it into drums, bass, other and vocals with Demucs (minutes); they come as lanes, each with its own level"));
	}
#endif
	fit_bar();
	m_bar_title->setToolTip(shown ? shown->state().source : QString());
	bool out = false;
	for (snurra_tile *tile : m_tiles) out = out || tile->controls();
	m_bar_controls->blockSignals(true);
	m_bar_controls->setChecked(out);
	m_bar_controls->blockSignals(false);
	m_bar_controls->setArrowType(out ? Qt::UpArrow : Qt::DownArrow);
	m_bar_controls->setAccessibleName(out ? tr("Push the controls in") : tr("Pull the controls out"));
	m_bar_controls->setToolTip(m_bar_controls->accessibleName());
}

/* The tile the window's controls act on: the one last touched, else the
 * first with its controls out, else the first. */
snurra_tile *snurra_node::panel_tile() const {
	if (m_current && m_tiles.contains(m_current)) return m_current;
	for (snurra_tile *tile : ordered())
		if (tile->controls()) return tile;
	const QList<snurra_tile *> all = ordered();
	return all.isEmpty() ? nullptr : all.first();
}

/* Closed by the window system -- its close button, Alt+F4, the taskbar --
 * as by the bar's: the tiles go with it. Only hidden, they played on with
 * nothing to stop them while the library stayed open, and kept the
 * process when it closed. */
void snurra_node::closeEvent(QCloseEvent *event) {
	if (!m_tiles.isEmpty()) {
		qCInfo(node_log, "the window closed with %lld tiles: they close with it", (long long)m_tiles.size());
		close_all();
	}
	QWidget::closeEvent(event);
}

/* The bar's close: every tile, and so the window. */
void snurra_node::close_all() {
	for (snurra_tile *tile : QList<snurra_tile *>(m_tiles)) remove_tile(tile);
	leave_if_empty();
}

bool snurra_node::eventFilter(QObject *watched, QEvent *event) {
	/* The master's own window closed: back as the drawer it came from. */
	if (watched == m_master_window && event->type() == QEvent::Close && m_master_apart) {
		m_master_apart = false;
		if (QToolButton *apart = m_master_drawer->findChild<QToolButton *>(QStringLiteral("snurra-master-apart"))) {
			apart->blockSignals(true);
			apart->setChecked(false);
			apart->blockSignals(false);
		}
		QTimer::singleShot(0, this, [this] { place_master(); });
	}
	if (watched != m_bar_title) return QWidget::eventFilter(watched, event);
	switch (event->type()) {
	case QEvent::MouseButtonPress: {
		const QMouseEvent *press = static_cast<QMouseEvent *>(event);
		if (press->button() != Qt::LeftButton) break;
		m_bar_held = true;
		m_bar_press = press->globalPosition().toPoint();
		m_bar_window_from = pos();
		m_bar_title->setCursor(Qt::ClosedHandCursor);
		/* Several tiles: the window moves as one, by the window system
		 * where it can -- on Wayland the only way. */
		if (m_tiles.size() != 1 && windowHandle() && windowHandle()->startSystemMove()) {
			m_bar_held = false;
			m_bar_title->setCursor(Qt::OpenHandCursor);
		}
		return true;
	}
	case QEvent::MouseMove: {
		if (!m_bar_held) break;
		const QMouseEvent *moved = static_cast<QMouseEvent *>(event);
		if (!(moved->buttons() & Qt::LeftButton)) {
			m_bar_held = false;
			m_bar_title->setCursor(Qt::OpenHandCursor);
			break;
		}
		const QPoint global = moved->globalPosition().toPoint();
		if (m_tiles.size() == 1) handle_moved(m_tiles.first(), global);
		else move(m_bar_window_from + (global - m_bar_press));
		return true;
	}
	case QEvent::MouseButtonRelease: {
		if (!m_bar_held) break;
		m_bar_held = false;
		m_bar_title->setCursor(Qt::OpenHandCursor);
		if (m_tiles.size() == 1) handle_released(m_tiles.first(), static_cast<QMouseEvent *>(event)->globalPosition().toPoint());
		return true;
	}
	default:
		break;
	}
	return QWidget::eventFilter(watched, event);
}

/*
 * The tiles along the timeline (the holder, 2026-11-18: "the tracklengths
 * probably need to be proportional for mixing (without going off
 * screen)"): a tile from where its lane starts it to where the next one
 * starts -- its whole length if it is last -- so every lane is on one
 * scale, a lane that begins later begins further right, and a train's
 * join is drawn where the next track comes in, on the beat the overlap
 * snapped to (snurra_train_overlap). The grid's columns are the spans
 * between every tile's start and end, each stretched by its time; a tile
 * and its drawers span its own. Each tile keeps a few letters' width, so
 * a short one beside a long one is narrow, not gone.
 */
void snurra_node::lay_out_timeline() {
	struct span_t {
		snurra_tile *tile;
		int64_t from, to;
	};
	std::vector<span_t> spans;
	std::vector<int64_t> edges;
	for (int row : rows()) {
		const QList<snurra_tile *> tiles = lane(row);
		for (int i = 0; i < tiles.size(); ++i) {
			const int64_t from = lane_start(tiles.at(i));
			const int64_t to = i + 1 < tiles.size() ? lane_start(tiles.at(i + 1)) : from + timeline_length(tiles.at(i));
			spans.push_back({ tiles.at(i), from, std::max(to, from + 1) });
			edges.push_back(from);
			edges.push_back(std::max(to, from + 1));
		}
	}
	/* From the set's start, where no lane begins there: else the timeline
	 * began with its earliest lane, and a train's head dragged later than
	 * the lane under it stood still on the screen while every other lane
	 * moved the other way (2026-12-24). */
	if (!spans.empty()) edges.push_back(0);
	/* A window dragged over this one, shown as the lane it would be
	 * (preview_join): a span of the timeline as a track's is. */
	const bool phantom = m_phantom_to > m_phantom_from && m_preview && !m_tiles.isEmpty();
	if (phantom) {
		edges.push_back(m_phantom_from);
		edges.push_back(m_phantom_to);
	}
	std::sort(edges.begin(), edges.end());
	edges.erase(std::unique(edges.begin(), edges.end()), edges.end());
	/* The scale at which the tile that asks most for its time -- a short
	 * one beside a long set -- has its least width, and so the width of
	 * the whole timeline at it. */
	double per_frame = 0;
	for (const span_t &span : spans) {
		const int least = span.tile->minimumSizeHint().width();
		per_frame = std::max(per_frame, double(least) / double(span.to - span.from));
	}
	if (phantom) per_frame = std::max(per_frame, double(m_tiles.first()->minimumSizeHint().width()) / double(m_phantom_to - m_phantom_from));
	m_timeline_wanted = edges.size() > 1 ? int(std::ceil(per_frame * double(edges.back() - edges.front()))) : 0;
	/*
	 * The window's one control panel (the holder, 2026-11-21: "Each
	 * player only has one control panel and once a tile is connected to
	 * it, it becomes a part of that player"): the controls of the tile
	 * they are out on, under every lane and the window's width -- not a
	 * drawer under that tile's own span.
	 */
	snurra_tile *panel = nullptr;
	for (const span_t &span : spans)
		if (!panel && span.tile->controls()) panel = span.tile;
	/* As wide as the widest panel any of its tracks would show, not the one
	 * out now: each says its jump, its BPM, its time in words of its own,
	 * and the window was as wide as the one out -- so a touch on another
	 * track, which takes the panel there, made the whole window jump
	 * (2026-12-23, 192 px to 220 at a touch, under Xvfb). */
	m_panel_wanted = 0;
	if (panel)
		for (const span_t &span : spans) m_panel_wanted = std::max(m_panel_wanted, span.tile->drawer_below()->minimumSizeHint().width());
	auto column_of = [&edges](int64_t at) { return int(std::lower_bound(edges.begin(), edges.end(), at) - edges.begin()); };
	for (const span_t &span : spans) {
		m_grid->removeWidget(span.tile);
		m_grid->removeWidget(span.tile->drawer_above());
		m_grid->removeWidget(span.tile->drawer_below());
	}
	if (m_preview) m_grid->removeWidget(m_preview);
	for (int column = 0; column < m_grid->columnCount(); ++column) m_grid->setColumnStretch(column, 0);
	for (int row = 0; row < m_grid->rowCount(); ++row) m_grid->setRowStretch(row, 0);
	/* Stretches in tenths of a second: an int, and finer than a pixel. */
	for (size_t i = 0; i + 1 < edges.size(); ++i)
		m_grid->setColumnStretch(int(i), std::max(1, int(snurra_frames_to_us(edges[i + 1] - edges[i], m_engine->rate()) / 100000)));
	/* Each lane as high as its first track says, every track of it. */
	for (int row : rows()) {
		const QList<snurra_tile *> tiles = lane(row);
		for (snurra_tile *tile : tiles) {
			tile->set_lane_look(tiles.first()->lane_height(), tiles.first()->lane_folded());
			tile->show_curve(tiles.first()->curve_shown());
		}
	}
	for (const span_t &span : spans) {
		const int lane = 3 * span.tile->row();
		const int column = column_of(span.from);
		const int across = std::max(1, column_of(span.to) - column);
		m_grid->addWidget(span.tile, lane + 1, column, 1, across);
		span.tile->show();
	}
	int lanes = int(rows().size());
	if (phantom) {
		int last = -1;
		for (int row : rows()) last = std::max(last, row);
		const int column = column_of(m_phantom_from);
		m_grid->addWidget(m_preview, 3 * (last + 1) + 1, column, 1, std::max(1, column_of(m_phantom_to) - column));
		m_preview->show();
		lanes = std::max(lanes, last + 2);
	}
	/* The panel and the master's under the lanes, the window's width
	 * whatever the timeline's zoom: out of the grid, which a zoom
	 * widens. */
	for (const span_t &span : spans) m_under->removeWidget(span.tile->drawer_below());
	if (panel) m_under->insertWidget(0, panel->drawer_below());
	/* The master's drawer, opened, under the panel and as wide. */
	if (m_master_drawer) {
		m_under->removeWidget(m_master_drawer);
		if (m_master_open && !m_master_apart && m_master_drawer->parentWidget() == this) m_under->addWidget(m_master_drawer);
	}
	if (edges.size() > 1) m_timeline_frames = edges.back() - edges.front();
	hold_scale();
	/* The zoom kept to what the tracks now allow: a long track taken out
	 * left a short timeline far closer than zoom_at would go; emptied, it
	 * is fitted. */
	if (m_tiles.isEmpty() && (m_lanes->zoom != 1 || m_lanes->scroll != 0)) {
		qCDebug(node_log, "the window emptied: its timeline fitted again, from %.2f times", m_lanes->zoom);
		m_lanes->zoom = 1;
		m_lanes->scroll = 0;
		QTimer::singleShot(0, this, [this] { relay_timeline(); });
	} else if (m_lanes->zoom > zoom_most()) {
		qCDebug(node_log, "the timeline from %.2f times to %.2f, as close as its tracks now go", m_lanes->zoom, zoom_most());
		m_lanes->zoom = zoom_most();
		QTimer::singleShot(0, this, [this] { relay_timeline(); });
	}
	/*
	 * One picture to a window (the holder, 2026-11-21: "maybe video still
	 * goes on top of top bar or below it, only one video window"): the
	 * picture tile's drawer on top, over the bar, the window's width;
	 * every other tile's drawer in no layout, and closed (show_picture).
	 */
	QVBoxLayout *outer = static_cast<QVBoxLayout *>(layout());
	snurra_tile *picture = picture_tile();
	for (const span_t &span : spans)
		if (span.tile != picture) outer->removeWidget(span.tile->drawer_above());
	if (picture && outer->indexOf(picture->drawer_above()) != 0) {
		outer->removeWidget(picture->drawer_above());
		outer->insertWidget(0, picture->drawer_above());
	}
	if (m_ruler) m_ruler->update();
	update_strips();
	apply_lanes();
}

/*
 * The lanes' strips (snurra_lane_strip): one a lane, shown while the
 * window has two lanes or more -- a lone track has its own level, and
 * nothing to be heard alone against -- or while a lane is not as it came,
 * so a lane muted never goes silent out of sight.
 */
bool snurra_node::strips_wanted() const {
	/* A lane shown coming (preview_join) counts: what is shown is what
	 * the drop will do, the strips' column with it. */
	const bool phantom = m_phantom_to > m_phantom_from && m_preview && !m_tiles.isEmpty();
	if (rows().size() + (phantom ? 1 : 0) >= 2) return true;
	for (int row : rows()) {
		const QList<snurra_tile *> tiles = lane(row);
		const snurra_tile *first = tiles.first();
		if (first->lane_muted() || first->lane_solo() || first->lane_level() != 100 || first->lane_pan() != 0) return true;
		/* Folded, or as high as a hand made it: its strip is the way back. */
		if (first->lane_folded() || first->lane_height() != 0) return true;
		/* A curve shown: its chooser is the way back. */
		if (first->curve_shown() != snurra_tile::CURVE_NONE) return true;
	}
	return false;
}

void snurra_node::update_strips() {
	const bool shown = strips_wanted();
	const int wanted = shown ? int(rows().size()) : 0;
	while (m_strips.size() > wanted) delete m_strips.takeLast();
	while (m_strips.size() < wanted) {
		snurra_lane_strip *strip = new snurra_lane_strip(this, qtkit_finger());
		const int index = int(m_strips.size());
		strip->changed = [this, index] { strip_changed(index); };
		strip->on_fold = [this, index](bool folded) {
			const QList<int> order = rows();
			if (index < order.size()) fold_lane(order.at(index), folded);
		};
		strip->on_height = [this, index](double pixels, bool done) {
			const QList<int> order = rows();
			if (index < order.size()) size_lane(order.at(index), pixels, done);
		};
		strip->on_curve = [this, index](int which) {
			const QList<int> order = rows();
			if (index < order.size()) show_lane_curve(order.at(index), which);
		};
		strip->on_pencil = [this](bool on) { set_pencil(on); };
		snurra_tile::add_pencil_shapes(strip->curve->menu(), [this] { return m_pencil_shape; }, [this](int shape) { set_pencil_shape(shape); });
		m_strips << strip;
	}
	const QList<int> order = rows();
	for (int i = 0; i < m_strips.size(); ++i) {
		const snurra_tile *first = lane(order.at(i)).first();
		m_strips.at(i)->show_lane(first->title(), first->lane_level(), first->lane_muted(), first->lane_solo(), first->lane_pan(), first->lane_folded());
		m_strips.at(i)->show_curve(first->curve_shown());
		m_strips.at(i)->pencil->setChecked(m_pencil);
	}
	const int room = shown && !m_strips.isEmpty() ? m_strips.first()->width() + 2 : 0;
	if (shown != !m_strip_room->isHidden()) {
		qCDebug(node_log, "the lanes' strips %s, %lld lanes", shown ? "shown" : "hidden", (long long)order.size());
		/* The column grows the window to the left, the lanes kept where
		 * they are on the screen: under a hand dragging a track in they
		 * jumped right by it, and the place pointed at with them. A width
		 * the person chose stays, the lanes giving the room. */
		const int across = shown ? room : m_strip_room->minimumWidth();
		/* Gone, the window stands where it stood before the column came,
		 * as wide: only the move given back, a preview given up left it
		 * further right at each one, past its old right edge. Not the
		 * width plus the column's, since the column's coming may have
		 * been met from room the window had, or the screen's edge. */
		/* Not under a drag and drop: there the window system finds the
		 * target window by where it is, and one moved and reshaped under
		 * the pointer lost the drag (a tile dragged onto another window
		 * did not join); and on Wayland a window cannot place itself. The
		 * column then grows the window to the right, by its width. */
		if (isWindow() && isVisible() && !m_width_chosen) {
			m_resizing_self = true;
			if (shown && m_preview_by_drag) {
				/* Grown to the right by the column, the lanes where they
				 * were on the screen: a window with room to spare -- its
				 * least width (least_width) -- gave the column its lanes'
				 * room, and they moved right under the pointer, the time
				 * pointed at with them. */
				m_before_strips = geometry();
				resize(width() + across, height());
				qCDebug(node_log, "the window grown right by the strips' %d px under a drag and drop: %dx%d", across, width(), height());
			} else if (shown) {
				/* Grown to the left by the column, the lanes where they
				 * were on the screen and the window's right edge too: a
				 * window let go over the player's end found the player
				 * moved from under it (the review's handover run). */
				m_before_strips = geometry();
				setGeometry(QRect(geometry().topLeft() - QPoint(across, 0), QSize(width() + across, height())));
				qCDebug(node_log, "the window grown left by the strips' %d px: %d,%d %dx%d, from %d,%d %dx%d", across, x(), y(), width(), height(),
				        m_before_strips.x(), m_before_strips.y(), m_before_strips.width(), m_before_strips.height());
				/* Its shape moved with what it holds at once, not when the
				 * next one is cut: under a drag and drop the window system
				 * finds the target by the shape, and the old one, short of
				 * where the pointer now was, ended the drag over it. */
				if (!mask().isEmpty()) setMask(mask().translated(across, 0));
			} else if (m_before_strips.isValid()) {
				const int back = x() - m_before_strips.x();
				setGeometry(QRect(QPoint(m_before_strips.x(), y()), QSize(std::max(minimumSizeHint().width(), m_before_strips.width()), height())));
				if (!mask().isEmpty()) setMask(mask().translated(back, 0));
			}
			m_resizing_self = false;
		}
		if (!shown) m_before_strips = QRect();
		m_strip_room->setFixedWidth(room);
		m_strip_room_ruler->setFixedWidth(room);
		m_strip_room->setVisible(shown);
		m_strip_room_ruler->setVisible(shown);
	}
	place_strips();
}

/* Each strip beside its lane: as high as the lane's tiles, where they
 * are -- once the grid has placed them. */
void snurra_node::place_strips() {
	show_range();
	if (!m_strip_room->isHidden()) m_strip_room->raise();
	/* Zoomed, the window's margins beside the lanes cover what is
	 * scrolled past them, as the strips' column does: a sliver of every
	 * track showed at the window's edges (seen on Xvfb). */
	const QRect room = m_lanes->geometry();
	const bool zoomed = m_lanes->zoom > 1 && room.isValid();
	for (int side = 0; side < 2; ++side) {
		QWidget *&cover = m_margin_cover[side];
		if (!zoomed) {
			if (cover) cover->hide();
			continue;
		}
		if (!cover) {
			cover = new QWidget(this);
			cover->setObjectName(QStringLiteral("snurra-margin-cover"));
			cover->setAttribute(Qt::WA_StyledBackground);
			cover->setStyleSheet(QStringLiteral("#snurra-margin-cover { background: palette(window); }"));
		}
		const int left = side == 0 ? 0 : room.right() + 1;
		const int right = side == 0 ? (m_strip_room->isHidden() ? room.left() : m_strip_room->x()) : width();
		cover->setGeometry(left, room.top(), std::max(0, right - left), room.height());
		cover->show();
		cover->raise();
	}
	const QList<int> order = rows();
	for (int i = 0; i < m_strips.size() && i < order.size(); ++i) {
		snurra_lane_strip *strip = m_strips.at(i);
		int top = -1, bottom = -1;
		for (snurra_tile *tile : lane(order.at(i))) {
			if (!tile->isVisible()) continue;
			const QRect place = tile->geometry();
			top = top < 0 ? place.top() : std::min(top, place.top());
			bottom = std::max(bottom, place.bottom());
		}
		if (top < 0 || bottom < top) {
			strip->hide();
			continue;
		}
		strip->setGeometry(m_strip_room->x(), top, strip->width(), bottom - top + 1);
		/* Scrolled out of the lanes' room: not there. */
		if (m_lanes->most_height > 0 && !strip->geometry().intersects(room)) {
			strip->hide();
			continue;
		}
		strip->show();
		strip->raise();
	}
	cover_lanes();
}

/*
 * The timeline zoomed by `factor` about `x` across the window (the
 * evaluation of 2026-12-24): the time under `x` stays under it -- read
 * from the tracks where they are, before and after, since a short track's
 * least width bends the scale. No narrower than fitted, and no closer than
 * some 400 pixels a second.
 */
void snurra_node::zoom_at(double factor, int x) {
	const QRect room = m_lanes->geometry();
	if (!room.isValid() || m_tiles.isEmpty()) return;
	x = std::clamp(x, room.left(), room.right());
	const int64_t at = time_at_x(x);
	const double zoom = std::clamp(m_lanes->zoom * factor, 1.0, zoom_most());
	if (zoom == m_lanes->zoom) {
		qCDebug(node_log, "the timeline stays at %.2f times: %s", zoom, factor > 1 ? "as close as it goes" : "fitted");
		return;
	}
	m_lanes->zoom = zoom;
	relay_timeline();
	const int now = x_at_time(at);
	if (now >= 0) {
		m_lanes->scroll += now - x;
		relay_timeline();
	}
	qCDebug(node_log, "the timeline at %.2f times its fit, %.2f s under x %d, scrolled %d px", zoom, double(at) / m_engine->rate(), x,
	        m_lanes->scroll);
}

/*
 * Zoomed and playing, the view turns the page as the playhead leaves it
 * at the right, the playhead then a tenth of the room in (the evaluation
 * of 2026-12-24: zoomed in, the set played on out of sight; Audacity,
 * Ableton's arrangement and rekordbox's zoomed waveform each keep it in
 * view). Only while it was in sight the tick before: a hand that scrolled
 * away to look at another part is left there, as Ableton's follow is
 * given up by a scroll -- and none while a lane is held.
 */
void snurra_node::follow_playhead() {
	const QRect room = m_lanes->geometry();
	bool playing = false;
	for (snurra_tile *tile : m_tiles) playing = playing || tile->playing();
	if (m_lanes->zoom <= 1 || !playing || !room.isValid() || m_lanes->held > 0 || m_shift_row >= 0) {
		m_playhead_in_sight = false;
		return;
	}
	const int x = x_at_time(ruler_now());
	if (x < 0) return;
	const bool in_sight = x >= room.left() && x <= room.right();
	/* Scrolled or zoomed since the last tick by a hand: followed again
	 * only where that left the playhead in sight. */
	const bool moved_by_hand = m_lanes->scroll != m_followed_scroll;
	m_followed_scroll = m_lanes->scroll;
	if (!in_sight && m_playhead_in_sight && !moved_by_hand && x > room.right()) {
		const int to = std::clamp(m_lanes->scroll + x - (room.left() + room.width() / 10), 0, m_lanes->most_scroll());
		qCDebug(node_log, "the playhead left the zoomed view at the right: scrolled from %d px to %d", m_lanes->scroll, to);
		m_lanes->scroll = to;
		relay_timeline();
		m_followed_scroll = m_lanes->scroll;
		const int now = x_at_time(ruler_now());
		m_playhead_in_sight = now >= room.left() && now <= room.right();
		return;
	}
	m_playhead_in_sight = in_sight;
}

/* As close as the timeline goes: some 400 pixels a second. */
double snurra_node::zoom_most() const {
	const QRect room = m_lanes->geometry();
	const double seconds = double(std::max<int64_t>(1, m_timeline_frames)) / std::max(1, m_engine->rate());
	return std::clamp(seconds * 400.0 / std::max(1, room.width()), 1.0, 1000.0);
}

/* Back to fitting the window: double-click the ruler, or Ctrl+F. */
void snurra_node::fit_timeline() {
	if (m_lanes->zoom == 1 && m_lanes->scroll == 0) return;
	qCDebug(node_log, "the timeline fitted to the window again, from %.2f times", m_lanes->zoom);
	m_lanes->zoom = 1;
	m_lanes->scroll = 0;
	relay_timeline();
}

/* The lanes laid out again at the zoom and scroll asked, at once, and
 * what follows them told: the ruler, the scroll bar, the shape. */
void snurra_node::relay_timeline() {
	m_lanes->invalidate();
	if (layout()) layout()->activate();
	/* At the same room the box above it lays nothing out again: the
	 * grid is placed here, at the zoom and scroll asked. */
	m_lanes->setGeometry(m_lanes->geometry());
	const bool zoomed = m_lanes->zoom > 1;
	const QSignalBlocker hold(m_scroll_bar);
	m_scroll_bar->setRange(0, m_lanes->most_scroll());
	m_scroll_bar->setPageStep(std::max(1, m_lanes->geometry().width()));
	m_scroll_bar->setSingleStep(std::max(1, m_lanes->geometry().width() / 10));
	m_scroll_bar->setValue(m_lanes->scroll);
	if (zoomed != !m_scroll_bar->isHidden()) {
		m_scroll_bar->setVisible(zoomed);
		m_overview->setVisible(zoomed);
		qCDebug(node_log, "the set's overview %s", zoomed ? "shown: the timeline is zoomed" : "hidden: the timeline fits the window");
		/* As tall as it now is, where it is: fit_to_drawers keeps its
		 * first track in place on the screen, and that track has just
		 * been scrolled (the window walked right by it, seen on Xvfb). */
		QTimer::singleShot(0, this, [this] {
			if (!layout()) return;
			layout()->activate();
			m_resizing_self = true;
			resize(width(), sizeHint().height());
			m_resizing_self = false;
			reshape();
		});
	}
	if (m_ruler) m_ruler->update();
	m_overview->update();
	reshape();
}

/* What the overview shows: every lane's tracks, the view, the playhead. */
void snurra_node::fill_overview(snurra_overview &made) const {
	const QList<int> order = rows();
	made.lanes = int(order.size());
	for (int i = 0; i < order.size(); ++i) {
		const QList<snurra_tile *> tiles = lane(order.at(i));
		for (int k = 0; k < tiles.size(); ++k) {
			const int64_t from = lane_start(tiles.at(k));
			const int64_t to = k + 1 < tiles.size() ? lane_start(tiles.at(k + 1)) : from + timeline_length(tiles.at(k));
			made.spans.push_back({ i, from, std::max(to, from + 1), tiles.at(k)->lane_silenced() });
		}
	}
	const QRect room = m_lanes->geometry();
	if (room.isValid()) {
		made.view_from = std::max<int64_t>(0, time_at_x(room.left()));
		made.view_to = std::max(made.view_from, time_at_x(room.right()));
	}
	made.end = std::max(set_end(), made.view_to);
	made.now = ruler_now();
}

/* The zoomed view brought to `time`, centred on it as far as the set's
 * ends let it: from the timeline's width first, then by where the time
 * is on the tracks laid out there, which a short track's least width
 * bends. */
void snurra_node::look_at(int64_t time) {
	const QRect room = m_lanes->geometry();
	if (m_lanes->zoom <= 1 || !room.isValid() || m_tiles.isEmpty()) return;
	const int centre = room.left() + room.width() / 2;
	const double total = double(std::max<int64_t>(1, std::max(m_timeline_frames, set_end())));
	m_lanes->scroll = int(std::lround(double(time) / total * m_lanes->laid_width(room.width()))) - room.width() / 2;
	relay_timeline();
	const int x = x_at_time(time);
	if (x >= 0 && x != centre) {
		m_lanes->scroll += x - centre;
		relay_timeline();
	}
	qCDebug(node_log, "the view brought to %.2f s from the overview: scrolled %d px", double(time) / m_engine->rate(), m_lanes->scroll);
}

/* Across the window, where timeline frame `at` is on the tracks; -1 on
 * none. As time_at_x, the other way. */
int snurra_node::x_at_time(int64_t at) const {
	for (snurra_tile *tile : m_tiles) {
		if (!tile->isVisible()) continue;
		const QList<snurra_tile *> tiles = lane(tile->row());
		const int i = int(tiles.indexOf(tile));
		const int64_t from = lane_start(tile);
		const int64_t to = i + 1 < tiles.size() ? lane_start(tiles.at(i + 1)) : from + timeline_length(tile);
		const QRect place = tile->geometry();
		if (at >= from && at <= to && to > from && place.width() > 1)
			return place.left() + int(std::lround(double(at - from) / double(to - from) * double(place.width() - 1)));
	}
	return -1;
}

/*
 * The wheel over the lanes or the ruler: with Ctrl the timeline zoomed
 * about the pointer, a notch a quarter closer or further; else, while
 * zoomed, scrolled -- the wheel or Shift and the wheel, a tenth of the
 * room a notch, down or right later. Fitted, a plain wheel is left to
 * whatever is under it.
 */
void snurra_node::wheelEvent(QWheelEvent *event) {
	const QPoint at = event->position().toPoint();
	const QRect room = m_lanes->geometry(), ruler = m_ruler ? m_ruler->geometry() : room;
	const bool over = at.x() >= room.left() && at.x() <= room.right() && at.y() >= std::min(ruler.top(), room.top()) && at.y() <= room.bottom();
	const QPoint delta = event->angleDelta();
	const int along = delta.y() != 0 ? delta.y() : delta.x();
	if (!over || m_tiles.isEmpty() || along == 0) return QWidget::wheelEvent(event);
	if (event->modifiers() & Qt::ControlModifier) {
		zoom_at(std::pow(1.25, double(along) / 120.0), at.x());
		event->accept();
		return;
	}
	/* Lanes past the screen: the plain wheel goes down them, Shift and
	 * the wheel along, as an arranger's does. */
	if (m_lanes->most_height > 0 && delta.y() != 0 && !(event->modifiers() & Qt::ShiftModifier)) {
		m_lanes->vscroll = std::clamp(m_lanes->vscroll - int(std::lround(double(delta.y()) / 120.0 * room.height() / 5.0)), 0, m_lanes->most_vscroll());
		relay_timeline();
		event->accept();
		return;
	}
	if (m_lanes->zoom <= 1) return QWidget::wheelEvent(event);
	m_lanes->scroll -= int(std::lround(double(along) / 120.0 * room.width() / 10.0));
	relay_timeline();
	event->accept();
}

/* A strip moved by the hand: its lane's first track keeps it. */
void snurra_node::strip_changed(int index) {
	const QList<int> order = rows();
	if (index < 0 || index >= m_strips.size() || index >= order.size()) return;
	snurra_lane_strip *strip = m_strips.at(index);
	snurra_tile *first = lane(order.at(index)).first();
	first->set_lane_strip(strip->level->value(), strip->mute->isChecked(), strip->solo->isChecked(), strip->pan->value());
	qCDebug(node_log, "lane %d (%s): level %d, %s, %s, pan %d", index, qPrintable(first->title()), first->lane_level(),
	        first->lane_muted() ? "muted" : "not muted", first->lane_solo() ? "soloed" : "not soloed", first->lane_pan());
	apply_lanes();
	/* Back to as it came with one lane left: the strip goes. */
	if (strips_wanted() != m_strip_room->isVisible()) QTimer::singleShot(0, this, [this] { place_tiles(); });
}

/*
 * What each deck lets through of its lane (snurra_lane_gain): its mix, the
 * gain past its own level that a crossfader side is elsewhere -- in a
 * player's window nothing else sets it. A window following the decks is
 * silent throughout: the decks are heard.
 */
void snurra_node::apply_lanes() {
	bool any_solo = false;
	for (int row : rows()) any_solo = any_solo || lane(row).first()->lane_solo();
	for (int row : rows()) {
		const QList<snurra_tile *> tiles = lane(row);
		snurra_tile_state strip;
		strip.lane_level = tiles.first()->lane_level();
		strip.lane_muted = tiles.first()->lane_muted();
		strip.lane_solo = tiles.first()->lane_solo();
		const float gain = follows_decks() ? 0.0f : snurra_lane_gain(strip, any_solo);
		/* Silenced by its strip, it looks it -- a window following the
		 * decks too, whose mixes are all 0 for the decks' own sake. */
		const bool silenced = strip.lane_muted || (any_solo && !strip.lane_solo);
		const float pan = float(tiles.first()->lane_pan()) / 100.0f;
		for (snurra_tile *tile : tiles) {
			if (tile->deck()->mix() != gain) tile->deck()->set_mix(gain);
			if (tile->deck()->pan() != pan) tile->deck()->set_pan(pan);
			tile->set_lane_silenced(silenced);
		}
	}
}

/* A length known, a tempo moved, beats found, a lane's begin set: laid
 * out again once the event loop is back, as one -- a tempo slider dragged
 * says so at every step. While a lane is dragged along the timeline it is
 * moved with the pointer, at once, the window's size left alone till the
 * release says so again: until 2026-12-23 nothing moved until then (the
 * holder: "when dragging tracks against each other it doesn't show
 * anything while dragging"), the drag being measured on the waveform the
 * layout would have moved under it -- on the screen since. */
void snurra_node::timing_changed() {
	if (m_timing_queued) return;
	m_timing_queued = true;
	QTimer::singleShot(m_shift_row >= 0 ? 0 : 100, this, [this] {
		m_timing_queued = false;
		if (m_shift_row >= 0) {
			lay_out_timeline();
			return;
		}
		setUpdatesEnabled(false);
		lay_out_timeline();
		setUpdatesEnabled(true);
		widen_for_timeline();
		reshape();
	});
}

/* Wide enough for the timeline's one scale (lay_out_timeline), and never
 * wider than the screen (the holder, 2026-11-18: proportional "without
 * going off screen"): grown to it, never narrowed -- a width a person set
 * that already has room stays. Where the screen is too narrow for it the
 * shortest tiles keep their least width and the scale gives. */
void snurra_node::widen_for_timeline(bool may_narrow) {
	/* A lane let go after a drag: as wide as it was laid out at then. */
	int let_go = std::exchange(m_shift_let_go, 0);
	/* Zoomed, the scale the drag held is kept by the zoom, not the
	 * window: the held width is the zoom's, past the room by design, and
	 * taken as overflow it widened the window by all of it -- 555 px of
	 * room at 1.95 times, 1082 laid, the window grown by 527 and every
	 * lane moved under the hand at the release (2026-12-24,
	 * the_timeline_zooms_about_the_pointer_and_scrolls). */
	if (let_go > 0 && m_lanes->zoom > 1 && m_lanes->room > 0) {
		const double zoom = std::clamp(double(let_go) / double(m_lanes->room), 1.0, zoom_most());
		qCDebug(node_log, "the drag let go while zoomed: %d px held over %d of room, the zoom from %.3f to %.3f times", let_go, m_lanes->room,
		        m_lanes->zoom, zoom);
		m_lanes->zoom = zoom;
		let_go = 0;
		relay_timeline();
	}
	if (!isWindow()) return;
	if (m_width_chosen) {
		keep_on_screen();
		return;
	}
	const QMargins margins = layout() ? layout()->contentsMargins() : QMargins();
	const int spacing = m_grid->horizontalSpacing() > 0 ? m_grid->horizontalSpacing() : 0;
	const int strips = m_strip_room && !m_strip_room->isHidden() ? m_strip_room->minimumWidth() : 0;
	/* The panel under the strips too: as wide as the lanes and their
	 * column, or as it asks, whichever is more. */
	int wanted = std::max(m_timeline_wanted + spacing * std::max(0, m_grid->columnCount() - 1) + strips, m_panel_wanted) + margins.left() + margins.right();
	if (let_go > 0) wanted = std::max(wanted, width() + let_go - m_lanes->room);
	const QScreen *on = screen();
	const int most = on ? on->availableGeometry().width() : wanted;
	const int least = may_narrow ? std::max(minimumSizeHint().width(), least_width(most)) : 0;
	const int width_now = std::min(std::max(may_narrow ? std::max(least, wanted) : width(), wanted), most);
	if (may_narrow && width_now == least && least > wanted)
		qCDebug(node_log, "the window fitted to its least width, %d px, its timeline asking %d of a %d px screen", least, wanted, most);
	if (width_now != width()) {
		qCDebug(node_log, "the window from %d px wide to %d for its timeline, asking %d%s", width(), width_now, wanted,
		        let_go > 0 ? ", as wide as a drag let go was laid out" : "");
		m_resizing_self = true;
		resize(width_now, height());
		m_resizing_self = false;
	}
	keep_on_screen();
}

QSize snurra_node::sizeHint() const {
	QSize hint = QWidget::sizeHint();
	if (isWindow() && !m_tiles.isEmpty() && screen()) hint.setWidth(std::max(hint.width(), least_width(screen()->availableGeometry().width())));
	return hint;
}

/*
 * The least a window fitting itself is wide (the evaluation of
 * 2026-12-24: one with one or two tracks opened too narrow to use -- 272
 * px for one, 375 for a train of two, on a 1600 px screen -- its tiles at
 * their least widths, a 40 s track six pixels a second and the panel's
 * position slider a hundred): a third of the screen, and at least 32
 * lines of its text where a third is less, but never more than two
 * thirds. So a fresh window, and one narrowed where something went, is
 * still one to use; a width a person set is kept below it. In the size
 * hint too: a launch's adjustSize fitted the window to its tiles again
 * (272 px under Xvfb, with the rule in widen_for_timeline alone).
 */
int snurra_node::least_width(int screen_width) const {
	const int lines = 32 * fontMetrics().height();
	return std::min(screen_width * 2 / 3, std::max(screen_width / 3, lines));
}

/* On the screen: grown from where it was opened -- at the pointer -- its
 * right edge went past the screen's (seen in Xvfb). And its top: a
 * picture grows the window upward, the tiles staying put, so a video
 * window widened grew its top past the screen's, the picture's upper
 * part out of sight (seen in Xvfb, 2026-12-13). Taller than the screen,
 * the top shows. */
void snurra_node::keep_on_screen() {
	const QScreen *on = screen();
	if (!on || !isWindow() || !isVisible()) return;
	const QRect room = on->availableGeometry();
	const QRect frame = frameGeometry();
	/* While a window dragged over it is shown coming (preview_join), the
	 * strips' column that came with it may stand past the screen's left
	 * edge: brought back on, a window at the edge had its lanes move right
	 * by the column under the pointer, and the time pointed at with them.
	 * Once the preview is taken or given up, the column is on the screen
	 * again -- nothing is pointed at then. */
	int left = room.left();
	const bool previewed = m_phantom_to > m_phantom_from && m_preview && !m_preview_by_drag;
	if (previewed && m_strip_room && !m_strip_room->isHidden()) {
		left -= m_strip_room->minimumWidth();
		if (frame.x() < room.left())
			qCDebug(node_log, "the strips' column past the screen's left edge by %d px while a window is shown coming", room.left() - frame.x());
	}
	const int x = std::max(left, std::min(frame.x(), room.right() + 1 - frame.width()));
	const int y = std::max(room.top(), std::min(frame.y(), room.bottom() + 1 - frame.height()));
	if (x != frame.x() || y != frame.y()) move(pos() + QPoint(x - frame.x(), y - frame.y()));
}

/* The window as tall as what is open: a drawer opened adds its height, a
 * drawer closed gives it back; the width, which a person may have set,
 * stays. And the tiles stay where they are on the screen: a drawer that
 * opens upward grows the window up, not the tiles down. After the event
 * loop, once the drawer's own show or hide is in the layout. */
void snurra_node::fit_to_drawers() {
	if (m_fitting) return;
	m_fitting = true;
	/* Where the first tile is now, before the layout has heard of the
	 * drawer: Qt lays out on an event already queued ahead of this one. */
	snurra_tile *first = m_tiles.isEmpty() ? nullptr : m_tiles.first();
	const QPoint before = first ? first->mapTo(this, QPoint()) : QPoint();
	QTimer::singleShot(0, this, [this, before, anchor = QPointer<snurra_tile>(first)] {
		m_fitting = false;
		fit_lanes_height();
		layout()->activate();
		m_resizing_self = true;
		resize(qMax(width(), minimumSizeHint().width()), sizeHint().height());
		m_resizing_self = false;
		layout()->activate();
		if (anchor && isWindow() && isVisible()) move(pos() - (anchor->mapTo(this, QPoint()) - before));
		keep_on_screen();
		reshape();
	});
}

/*
 * The grip in the corner, but never over a track's end trim handle (the
 * register of 2026-12-27: with the panel closed the bottom lane's last
 * track's corner is the window's, and the grip took every press meant for
 * that handle): moved left along the bottom edge past the handle's reach,
 * a finger's or a mouse's, so both are in reach -- the grip still in the
 * window's lower right quarter, so it still sizes that corner. Weighed and
 * left: the grip under the track there (no way left to size the window),
 * and a row of its own under the lanes (a strip of nothing, where a drop
 * by the bottom edge landed: the grip's own comment above).
 */
void snurra_node::place_grip(QSizeGrip *grip, const QPoint &bottom_right) {
	QRect at(bottom_right - QPoint(grip->width() - 1, grip->height() - 1), grip->size());
	int shift = 0;
	for (int pass = 0; pass < 4; ++pass) {
		bool moved = false;
		for (snurra_tile *tile : m_tiles) {
			if (!tile->isVisible() || tile->parentWidget() != this) continue;
			const QRect reach = tile->end_trim_reach().translated(tile->pos());
			if (reach.isEmpty() || !reach.intersects(at)) continue;
			const int by = at.right() - reach.left() + 1;
			at.translate(-by, 0);
			shift += by;
			moved = true;
		}
		if (!moved) break;
	}
	if (shift != m_grip_shift) {
		qCDebug(node_log, "the size grip %d px left of the corner, off a track's end trim handle", shift);
		m_grip_shift = shift;
	}
	grip->move(at.topLeft());
}

void snurra_node::resizeEvent(QResizeEvent *event) {
	QWidget::resizeEvent(event);
	/* Not one of its own, while shown, to another width: the person's. */
	if (!m_resizing_self && isVisible() && event->oldSize().width() > 0 && event->size().width() != event->oldSize().width())
		m_width_chosen = true;
	if (QSizeGrip *grip = findChild<QSizeGrip *>(QString(), Qt::FindDirectChildrenOnly)) {
		place_grip(grip, QPoint(width() - 1, height() - 1));
		grip->raise();
	}
	fit_bar();
	reshape();
}

/*
 * The bar's title is what the window is held by, and what it plays: with
 * "decks", "master" and "record" beside it a narrow window left it a few
 * letters (the holder, 2026-12-12: "the player title is covered by buttons
 * so it is hard to figure out where to move a window around"). So the
 * title keeps room for its first sixteen characters or so, and what does
 * not fit beside it goes into "more", decks first, then master, then
 * record, the picture last; a recording going stays on the bar. Controls,
 * minimise and close are never folded.
 */
void snurra_node::fit_bar() {
	if (!m_bar_more) return;
	QHBoxLayout *bar = static_cast<QHBoxLayout *>(m_bar->layout());
	const int gap = bar->spacing();
	const QMargins margins = bar->contentsMargins();
	int room = m_bar->width() - margins.left() - margins.right();
	for (QToolButton *fixed : m_bar_fixed) room -= fixed->sizeHint().width() + gap;
	const QFontMetrics metrics = m_bar_title->fontMetrics();
	room -= std::min(metrics.horizontalAdvance(m_bar_title->text()) + 4, metrics.averageCharWidth() * 16);
	struct part {
		QToolButton *button;
		bool offered;
	};
	/* In the order kept: the last folds first. */
	const part parts[] = { { m_bar_picture, m_offer_picture },
	                       { m_bar_record, m_offer_record },
	                       { m_bar_master, true },
	                       { m_bar_stems, m_offer_stems },
	                       { m_bar_decks, m_offer_decks } };
	int wanted = 0;
	for (const part &one : parts)
		if (one.offered) wanted += one.button->sizeHint().width() + gap;
	const bool fold = wanted > room;
	if (fold) room -= m_bar_more->sizeHint().width() + gap;
	bool folded = false;
	for (const part &one : parts) {
		bool shown = one.offered;
		if (shown && fold) {
			const int wide = one.button->sizeHint().width() + gap;
			const bool going = one.button == m_bar_record && m_bar_record->isChecked();
			/* In order: once one folds, those after it do too. */
			if ((wide <= room && !folded) || going) room -= wide;
			else {
				shown = false;
				folded = true;
			}
		}
		one.button->setVisible(shown);
	}
	m_bar_more->setVisible(folded);
}

/* What "more" holds: each part the bar folded, as it would act there,
 * by its name -- its tip, a sentence, made a menu as wide as the screen. */
void snurra_node::bar_more_menu() {
	QMenu menu(this);
	menu.setObjectName(QStringLiteral("snurra-bar-more-menu"));
	auto add = [&menu](QToolButton *button, bool offered, const QString &name) -> QAction * {
		if (!offered || button->isVisible()) return nullptr;
		QAction *action = menu.addAction(name);
		action->setObjectName(button->objectName());
		action->setCheckable(button->isCheckable());
		action->setChecked(button->isChecked());
		return action;
	};
	if (QAction *one = add(m_bar_decks, m_offer_decks, m_bar_decks->accessibleName()))
		connect(one, &QAction::triggered, this, &snurra_node::open_decks);
	if (QAction *one = add(m_bar_master, true, m_bar_master->accessibleName()))
		connect(one, &QAction::triggered, m_bar_master, &QToolButton::toggle);
	if (QAction *one = add(m_bar_stems, m_offer_stems, m_bar_stems->accessibleName()))
		connect(one, &QAction::triggered, m_bar_stems, &QToolButton::click);
	if (QAction *one = add(m_bar_record, m_offer_record, tr("Record all this window plays")))
		connect(one, &QAction::triggered, this, [this] { static_cast<snurra_record_button *>(m_bar_record)->toggle_recording(); });
	if (QAction *one = add(m_bar_picture, m_offer_picture, m_bar_picture->accessibleName()))
		connect(one, &QAction::triggered, m_bar_picture, &QToolButton::toggle);
	if (menu.isEmpty()) return;
	snurra_exec_menu(&menu, this, m_bar_more->mapToGlobal(QPoint(0, m_bar_more->height())));
}

/* The tiles placed again without the window's size changing -- shown, or
 * laid out -- is a new shape too: one cut before the layout had placed
 * them missed a drop on the window under xcb. */
#ifdef CONFIG_SNURRA_FOLLOWERS
snurra_follower_rack *snurra_node::followers() {
	if (m_rack) return m_rack;
	m_rack_window = new QDialog(this, SNURRA_PANEL_WINDOW);
	m_rack_window->setObjectName(QStringLiteral("snurra-followers-window"));
	m_rack_window->setWindowTitle(tr("Followers"));
	m_rack = new snurra_follower_rack([this] { return m_engine; }, [this] { return m_tiles; }, m_rack_window);
	QVBoxLayout *inside = new QVBoxLayout(m_rack_window);
	inside->setContentsMargins(4, 4, 4, 4);
	inside->addWidget(m_rack);
	m_rack_window->resize(m_rack->sizeHint());
	return m_rack;
}
#endif

bool snurra_node::event(QEvent *event) {
	if (event->type() == QEvent::LayoutRequest || event->type() == QEvent::Show) reshape();
	return QWidget::event(event);
}

/*
 * The window cut to what it holds (the normal look): each tile and its
 * open drawers, with the 2 pixels round them -- so the frame between two
 * tiles is still there to move the window by -- the corner's size grip,
 * and a drop's hint while one shows. After the layout has settled.
 */
void snurra_node::reshape() {
	if (m_standing_aside) return;
	if (!m_drawers_look || m_shape_queued) return;
	m_shape_queued = true;
	QTimer::singleShot(0, this, [this] {
		m_shape_queued = false;
		if (m_standing_aside) return;   /* its outline stands (stand_aside) */
		if (m_tiles.isEmpty()) {
			clearMask();
			return;
		}
		QRegion shape;
		auto add = [&shape](const QWidget *part) {
			if (part && part->isVisible()) shape += part->geometry().adjusted(-2, -2, 2, 2);
		};
		add(m_bar);
		add(m_overview);
		add(m_ruler);
		const QRect lanes = m_lanes->geometry();
		for (snurra_lane_strip *strip : m_strips)
			if (strip->isVisible()) shape += (lanes.isValid() && m_lanes->most_height > 0 ? strip->geometry() & lanes : strip->geometry()).adjusted(-2, -2, 2, 2);
		add(m_scroll_bar);
		add(m_vscroll_bar);
		/* A lane zoomed: only what is in the room shows. */
		const QRect room = m_lanes->geometry();
		for (snurra_tile *tile : m_tiles) {
			if (!room.isValid()) add(tile);
			else if (tile->isVisible()) shape += (tile->geometry() & room).adjusted(-2, -2, 2, 2);
			add(tile->drawer_above());
			add(tile->drawer_below());
		}
		if (m_master_drawer && m_master_drawer->parentWidget() == this) add(m_master_drawer);
		/* The grip at the corner of what is shown, not of the window: a
		 * window opened taller than its tiles (--geometry 900x330) had it
		 * floating apart below them. */
		if (QSizeGrip *grip = findChild<QSizeGrip *>(QString(), Qt::FindDirectChildrenOnly)) {
			const QRect shown = shape.boundingRect().adjusted(2, 2, -2, -2);
			if (!shown.isEmpty()) place_grip(grip, shown.bottomRight());
			grip->raise();
			add(grip);
		}
		add(m_drop_hint);
		add(m_ghost);
		add(m_ghost_line);
		add(m_preview);
		setMask(shape);
	});
}

void snurra_node::remove_tile(snurra_tile *tile) {
	if (!m_tiles.contains(tile)) return;
	m_following.remove(tile);
	m_engine->retire(tile->deck());
	drop_tile(tile);
}

/* Out of the window, its deck left to whoever retires it. */
void snurra_node::drop_tile(snurra_tile *tile) {
	m_following.remove(tile);
	if (m_tiles.contains(tile) && !m_restoring) forget_edits("a track went");
	m_track_ids.remove(tile);
	if (tile->playing()) m_stopped = true;   /* gone, not ended */
	/* A lane's first going: the lane keeps its begin, and its train closes
	 * up behind it as from the timeline's start -- the next tile takes it. */
	const QList<snurra_tile *> tiles = lane(tile->row());
	if (tiles.size() > 1 && tiles.first() == tile) {
		tiles.at(1)->set_lane_start_us(tile->lane_start_us());
		tiles.at(1)->set_lane_strip(tile->lane_level(), tile->lane_muted(), tile->lane_solo(), tile->lane_pan());
	}
	const bool had_panel = tile->controls();
	if (!m_tiles.removeOne(tile)) return;
	m_crossed.remove(tile);
	show_cross_ends();
	m_may_narrow = true;   /* fitted to what is left (place_tiles) */
	/* The panel out on it stays out, on another: pulled out with it, the
	 * window it left had no controls at all, only its grip (the
	 * evaluation of 2026-12-23). */
	if (had_panel && !m_tiles.isEmpty()) {
		snurra_tile *next = m_current && m_current != tile && m_tiles.contains(m_current) ? m_current.data() : m_tiles.first();
		next->set_controls(true);
	}
	m_grid->removeWidget(tile);
	m_grid->removeWidget(tile->drawer_above());
	m_grid->removeWidget(tile->drawer_below());
	layout()->removeWidget(tile->drawer_above());   /* the window's picture */
	tile->hide();
	if (tile->drawer_above()) tile->drawer_above()->hide();
	if (tile->drawer_below()) tile->drawer_below()->hide();
	tile->deleteLater();
	place_tiles();
	/* Fitted to what is left, at the timeline's scale: the tiles fill the
	 * width, so where the tile was is not left as nothing. Narrowed to the
	 * size hint instead, as before the tiles went along the timeline, it
	 * was the tiles' least widths, every one squeezed. A width the person
	 * set stays, the tiles filling it. */
	QTimer::singleShot(0, this, [this] {
		if (m_tiles.isEmpty()) return;
		layout()->activate();
		widen_for_timeline(std::exchange(m_may_narrow, false));
	});
	fit_to_drawers();
}

/* The overlap between `tile` and `next` on their lane's timeline: the
 * one the train plays and every seek counts with -- `next`'s own where it
 * was dragged to come in. */
int64_t snurra_node::overlap(snurra_tile *tile, snurra_tile *next) const {
	if (!next) return 0;
	const QList<snurra_tile *> tiles = lane(tile->row());
	const int index = int(tiles.indexOf(tile));
	if (index < 0 || index + 1 >= tiles.size() || tiles.at(index + 1) != next) {
		/* Not neighbours on one lane: as the two would cross. */
		const snurra_beat_grid grid = tile->beats(), next_grid = next->beats();
		const qint64 chosen_us = next->state().overlap_us;
		return snurra_train_overlap(timeline_length(tile), timeline_length(next), m_engine->rate(), tile->deck()->tempo(),
		                            next->deck()->tempo(), &grid, &next_grid,
		                            chosen_us >= 0 ? snurra_us_to_frames(chosen_us, m_engine->rate()) : -1);
	}
	return timeline().overlap(int(ordered().indexOf(tile)));
}

/* The tile whose picture the window shows: the one chosen, else the
 * first in the timeline with a picture. */
snurra_tile *snurra_node::picture_tile() const {
	if (m_picture && m_tiles.contains(m_picture) && m_picture->has_video()) return m_picture;
	for (snurra_tile *tile : ordered())
		if (tile->has_video()) return tile;
	return nullptr;
}

/*
 * The picture follows what is heard: the first in the timeline that plays
 * and has one -- through a train's crossfade the one going out, the one
 * coming in mixed over it as far as the crossfade has gone (mix_for),
 * then, the first ended, the one come in. Every other picture is closed:
 * one window of video to a player. Open as the window last had it.
 */
void snurra_node::show_picture() {
	snurra_tile *lead = nullptr;
	for (snurra_tile *tile : ordered())
		if (tile->has_video() && tile->playing()) {
			lead = tile;
			break;
		}
	const bool heard = lead != nullptr;
	if (!lead) lead = picture_tile();
	bool moved = false;
	if (lead && lead != m_picture) {
		/* Open as the window last had it, where the picture it showed was
		 * one heard; one shown only for want of any playing -- the next
		 * film found before the first, closed as a tile with no controls
		 * opens -- says nothing of that, and the new one opens as it would
		 * on its own (a_window_shows_one_picture_..., one run in six). */
		m_picture_open = m_picture && m_tiles.contains(m_picture) && m_picture_heard ? m_picture->video_open() : lead->video_open();
		m_picture = lead;
		moved = true;
	}
	if (lead) m_picture_heard = heard;
	for (snurra_tile *tile : m_tiles) {
		if (tile == lead) continue;
		tile->mix_in = nullptr;
		if (tile->video_open()) {
			tile->set_video_open(false);
			moved = true;
		}
	}
	if (!lead) {
		m_offer_picture = false;
		fit_bar();
		return;
	}
	if (!lead->mix_in) {
		const QPointer<snurra_tile> shown = lead;
		lead->mix_in = [this, shown](QImage &other) { return shown ? mix_for(shown, other) : 0.0; };
	}
	if (moved) {
		if (lead->video_open() != m_picture_open) lead->set_video_open(m_picture_open);
		setUpdatesEnabled(false);
		lay_out_timeline();
		setUpdatesEnabled(true);
		fit_to_drawers();
	}
	m_offer_picture = true;
	fit_bar();
	m_bar_picture->blockSignals(true);
	m_bar_picture->setChecked(lead->video_open());
	m_bar_picture->blockSignals(false);
}

/* Through a crossfade from `lead` to the next of its train, the next's
 * picture and how far in it is: 0 where it comes in, 1 where the first
 * ends. None where the next has no picture or is not yet heard. */
double snurra_node::mix_for(snurra_tile *lead, QImage &other) {
	const QList<snurra_tile *> tiles = lane(lead->row());
	const int at = int(tiles.indexOf(lead));
	if (at < 0 || at + 1 >= tiles.size()) return 0;
	snurra_tile *next = tiles.at(at + 1);
	if (!next->has_video() || !next->playing()) return 0;
	const int64_t across = overlap(lead, next);
	if (across <= 0) return 0;
	const double in = double(next->deck()->position_at(snurra_clock_us()) - snurra_us_to_frames(next->offset_us(), next->deck()->rate()))
	                  / std::max(0.01, double(next->deck()->tempo()));
	if (in <= 0) return 0;
	other = next->picture_now();
	return other.isNull() ? 0 : std::clamp(in / double(across), 0.0, 1.0);
}

void snurra_node::run_trains() {
	show_picture();
	/* Repainted when its marker moves: playing, or a seek while paused. */
	if (m_ruler) {
		const int64_t now = ruler_now();
		if (now != m_ruler_now) {
			m_ruler_now = now;
			m_ruler->update();
			if (m_overview->isVisible()) m_overview->update();
		}
	}
	follow_playhead();
	run_loop();
	/* Each lane's meter, from what its tracks added since the last tick. */
	if (!m_strips.isEmpty()) {
		const QList<int> order = rows();
		for (int i = 0; i < m_strips.size() && i < order.size(); ++i) {
			float peak = 0;
			for (snurra_tile *tile : lane(order.at(i))) peak = std::max(peak, tile->deck()->take_peak());
			m_strips.at(i)->meter->show_peak(peak);
		}
	}
	const qint64 now = snurra_clock_us();
	constexpr qint64 LEAD_US = 1500000;   /* for the next one's reader to be ahead */

	/* What was started: taken back if its tile stopped before it began;
	 * finished with once that tile has ended. */
	for (auto it = m_following.begin(); it != m_following.end();) {
		snurra_tile *before = it.key();
		if (!m_tiles.contains(before)) {
			it = m_following.erase(it);
			continue;
		}
		if (!before->playing()) {
			/* Stopped by a hand before the next began: that is taken back.
			 * Not one that ended: a tile reads to its end a little before
			 * the moment worked out for the next, and its end, taken for a
			 * pause, stopped the next as it came in -- played on, the next
			 * file stood at 14 ms, nothing playing. */
			if (now < it->at_us && it->next && !before->deck()->ended()) {
				it->next->set_playing(false);
				it->next->deck()->fade(0, 0, 1, 1);
			} else {
				/* Ended: what plays is the next. The controls to it, where
				 * a hand had them back on this one while they crossed, or
				 * both were taken crossing: none out anywhere is the group
				 * stopped (below), and the next fell silent with it. */
				if (before->controls() && it->next && it->next->playing()) it->next->set_controls(true);
				before->set_controls(false);
				if (m_play_on && rows().size() == 1 && it->next && it->next->playing()) m_play_on_played = before;
			}
			/* Its fade out is done with: played again, it is heard. */
			before->deck()->fade(0, 0, 1, 1);
			it = m_following.erase(it);
			continue;
		}
		++it;
	}

	for (snurra_tile *tile : m_tiles) {
		if (!tile->playing() || m_following.contains(tile)) continue;
		snurra_tile *next = nullptr;
		for (snurra_tile *other : m_tiles)
			if (other->row() == tile->row() && other->column() > tile->column()
			    && (!next || other->column() < next->column()))
				next = other;
		if (!next || next->playing()) continue;
		snurra_deck *deck = tile->deck();
		const int rate = deck->rate();
		const int64_t length = deck->length();
		const int64_t next_length = next->deck()->length();
		if (length <= 0 || next_length <= 0) continue;
		/* In frames out: a tile at a tempo plays its length in length /
		 * tempo of them, and the overlap is counted out, where both sound. */
		const double tempo = deck->tempo();
		int64_t frame = 0;
		int64_t at = 0;
		int64_t advanced = 0;
		deck->last_rendered(frame, at, advanced);
		if (advanced <= 0) continue;   /* starved or paused: no moment to aim at */
		const int64_t overlap = this->overlap(tile, next);
		const qint64 start = at + snurra_frames_to_us(int64_t(std::llround((double(length) - double(overlap) * tempo - double(frame)) / tempo)), rate);
		const qint64 fade_us = snurra_frames_to_us(overlap, rate);
		if (start - now > LEAD_US) continue;
		/* Its moment gone already -- the group started or sought inside
		 * the crossing, as -ss into a train's last bars: it comes in now,
		 * as far into itself as it would be, the rest of the crossing still
		 * crossed. Skipped, it never came, and the window stopped at the
		 * first one's end. Past the crossing, the group's start chose it. */
		qint64 begin = start, into_us = 0;
		if (start < now) {
			if (start + fade_us < now) continue;
			begin = now + LEAD_US / 10;
			into_us = begin - start;
			qCInfo(node_log, "the next tile comes in %lld ms into its crossing, the group having started inside it", (long long)(into_us / 1000));
		}
		const double gone = fade_us > 0 ? std::clamp(double(into_us) / double(fade_us), 0.0, 1.0) : 1.0;
		const qint64 left_us = std::max<qint64>(0, fade_us - into_us);
		/* From its part's start -- a split's second, a start trimmed, a
		 * mix's tune -- and its nudge (offset_us has both), as the timeline
		 * counts it: from its file's start, a part's next came in with the
		 * sound before its part. */
		const int64_t first_frame = snurra_us_to_frames(next->offset_us(), rate);
		next->deck()->start_at(std::max<int64_t>(0, first_frame) + int64_t(std::llround(double(snurra_us_to_frames(into_us, rate)) * next->deck()->tempo())), begin);
		/* Not where a hand crossed them, which both envelopes hold. */
		const bool faded = !next->state().hand_faded;
		if (faded) next->deck()->fade(begin, left_us, float(gone), 1, true);
		else next->deck()->fade(0, 0, 1, 1);
		next->set_playing(true);
		next->set_controls(true);
		if (faded) deck->fade(begin, left_us, float(1 - gone), 0, true);
		/* Its moment as it was due: come in late, a little after now, and
		 * the last one ending first, it would be taken for one stopped
		 * before it began, and stopped -- played on, the next file stood. */
		m_following.insert(tile, following{ next, start });
	}
	show_crossfades();
	run_play_on();

	/* An end, not a pause: the group plays again from the start while
	 * -loop has plays left. */
	bool sounding = false;
	for (snurra_tile *tile : m_tiles) sounding = sounding || tile->playing();
	if (m_sounding && !sounding && !m_stopped && m_loops_left != 0 && !m_tiles.isEmpty()) {
		qCInfo(node_log, "played to its end: from the start again, %d plays left after this", m_loops_left < 0 ? -1 : m_loops_left - 1);
		if (m_loops_left > 0) --m_loops_left;
		start_group_at(0);
		sounding = true;
	}
	if (m_sounding && !sounding) qCDebug(node_log, "the group fell silent, %s, %d plays left", m_stopped ? "stopped" : "at its end", m_loops_left);
	/* Ended, the set's clock stands at its end, not where the track
	 * touched last stopped -- and play starts it again from the start
	 * (play_group). */
	if (m_sounding && !sounding && !m_stopped && !m_tiles.isEmpty()) {
		m_held_time = set_end();
		qCInfo(node_log, "the set played to its end, %lld ms: its clock stands there", (long long)snurra_frames_to_us(m_held_time, m_engine->rate()) / 1000);
	}
	m_sounding = sounding;
}

/* Kept as the person chose it, and only then (working-practice, a config
 * file records choices): off is the key; turned on again, the key goes
 * and the default -- on -- is followed. */
bool snurra_node::snap_kept() {
	return QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("player/snap"), true).toBool();
}

void snurra_node::set_snap(bool on, bool keep) {
	if (keep) {
		QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
		if (on) settings.remove(QStringLiteral("player/snap"));
		else settings.setValue(QStringLiteral("player/snap"), false);
	}
	if (m_snap_button && m_snap_button->isChecked() != on) {
		const QSignalBlocker hold(m_snap_button);
		m_snap_button->setChecked(on);
	}
	if (on == m_snap) return;
	m_snap = on;
	qCInfo(node_log, "snapping to beats %s%s", on ? "on" : "off", keep ? ", kept" : "");
}

/*
 * The snap's grid (the evaluation of 2026-12-24: a beat was all there
 * was; rekordbox's edit mode, Ableton's and Audacity's snap offer a bar
 * and finer): kept as a choice, not a value (working-practice, *A config
 * file records choices*) -- following the default writes nothing, and a
 * beat chosen is kept as "beat", so a default moved later reaches only
 * those who never chose. A word unknown is taken as following.
 */
static const char *snap_grid_word(snurra_node::snap_grid grid) {
	switch (grid) {
	case snurra_node::snap_grid::bar: return "bar";
	case snurra_node::snap_grid::beat: return "beat";
	case snurra_node::snap_grid::half: return "half";
	case snurra_node::snap_grid::sixteenth: return "sixteenth";
	case snurra_node::snap_grid::follow: break;
	}
	return "";
}

snurra_node::snap_grid snurra_node::snap_grid_kept() {
	const QString word = QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("player/snap_grid")).toString();
	for (snap_grid grid : { snap_grid::bar, snap_grid::beat, snap_grid::half, snap_grid::sixteenth })
		if (word == QLatin1String(snap_grid_word(grid))) return grid;
	if (!word.isEmpty()) qCWarning(node_log, "the snap's grid kept as \"%s\", which is none: the default followed", qPrintable(word));
	return snap_grid::follow;
}

double snurra_node::kept_snap_beats() {
	return snap_kept() ? beats_of(snap_grid_kept()) : 0;
}

double snurra_node::snap_beats() const {
	return beats_of(m_snap_grid);
}

double snurra_node::beats_of(snap_grid grid) {
	switch (grid) {
	case snap_grid::bar: return 4;
	case snap_grid::half: return 0.5;
	case snap_grid::sixteenth: return 0.25;
	case snap_grid::beat:
	case snap_grid::follow: break;
	}
	return 1;   /* the default: a beat */
}

void snurra_node::set_snap_grid(snap_grid grid, bool keep) {
	if (keep) {
		QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
		if (grid == snap_grid::follow) settings.remove(QStringLiteral("player/snap_grid"));
		else settings.setValue(QStringLiteral("player/snap_grid"), QLatin1String(snap_grid_word(grid)));
	}
	const bool changed = grid != m_snap_grid;
	m_snap_grid = grid;
	show_snap();
	if (changed || keep)
		qCInfo(node_log, "the snap's grid %s, %.2f beats%s", grid == snap_grid::follow ? "the default" : snap_grid_word(grid), snap_beats(),
		       keep ? ", kept" : "");
}

/* The snap button says its grid where it is not a beat. */
void snurra_node::show_snap() {
	if (!m_snap_button) return;
	QString said;
	switch (m_snap_grid) {
	case snap_grid::bar: said = tr("snap: bar", "the ruler's button: snapping to bars"); break;
	case snap_grid::half: said = tr("snap: 1/2", "the ruler's button: snapping to half beats"); break;
	case snap_grid::sixteenth: said = tr("snap: 1/16", "the ruler's button: snapping to sixteenths"); break;
	case snap_grid::beat:
	case snap_grid::follow: said = tr("snap", "the ruler's button: snapping to beats"); break;
	}
	m_snap_button->setText(said);
	if (QWidget *ruler = m_snap_button->parentWidget()) {
		/* Its new width at the ruler's right edge, the clock left of it. */
		QResizeEvent again(ruler->size(), ruler->size());
		QCoreApplication::sendEvent(ruler, &again);
		ruler->update();
	}
}

/* The grids as radio actions, the one chosen checked: "Default (a beat)"
 * apart from a beat pinned, as the choice it is. */
void snurra_node::add_snap_grids(QMenu *menu) {
	QActionGroup *group = new QActionGroup(menu);
	struct choice {
		snap_grid grid;
		QString said;
		const char *object;
	};
	const choice choices[] = { { snap_grid::follow, tr("Default (a beat)", "the snap's grid"), "snurra-snap-grid-default" },
		                   { snap_grid::bar, tr("A bar", "the snap's grid"), "snurra-snap-grid-bar" },
		                   { snap_grid::beat, tr("A beat", "the snap's grid"), "snurra-snap-grid-beat" },
		                   { snap_grid::half, tr("Half a beat", "the snap's grid"), "snurra-snap-grid-half" },
		                   { snap_grid::sixteenth, tr("A sixteenth", "the snap's grid"), "snurra-snap-grid-sixteenth" } };
	for (const choice &one : choices) {
		QAction *action = menu->addAction(one.said);
		action->setObjectName(QLatin1String(one.object));
		action->setCheckable(true);
		action->setChecked(m_snap_grid == one.grid);
		group->addAction(action);
		const snap_grid grid = one.grid;
		connect(action, &QAction::triggered, this, [this, grid] {
			set_snap_grid(grid, true);
			/* A grid chosen is a wish to snap. */
			if (!m_snap) set_snap(true, true);
		});
	}
}

/* ---- a range, a loop, a split, a trim (sec 3b) ------------------------- */

bool snurra_node::ruler_grid(double &first, double &period) const {
	const QList<snurra_tile *> all = ordered();
	if (all.isEmpty()) return false;
	/* Bars from the first track with beats: a beatless one put on top took
	 * the bars away from every lane (2026-12-23). */
	snurra_tile *leader = all.first();
	for (snurra_tile *tile : all)
		if (tile->beats().valid()) {
			leader = tile;
			break;
		}
	const snurra_beat_grid grid = leader->beats();
	if (!grid.valid() || grid.rate <= 0) return false;
	const double scale = double(m_engine->rate()) / grid.rate;
	const double tempo = std::max(0.01, double(leader->deck()->tempo()));
	const double offset = double(snurra_us_to_frames(leader->offset_us(), m_engine->rate()));
	period = grid.period * scale / tempo;
	first = double(lane_start(leader)) + (grid.first * scale - offset) / tempo;
	return period > 0;
}

int64_t snurra_node::snapped_time(int64_t time) const {
	double first = 0, period = 0;
	if (!m_snap || !ruler_grid(first, period)) return time;
	const double unit = period * snap_beats();
	return std::max<int64_t>(0, std::llround(first + std::round((double(time) - first) / unit) * unit));
}

double snurra_node::timeline_x(int64_t time) const {
	struct segment {
		int64_t from, to;
		double left, right;
	};
	std::vector<segment> segments;
	for (int row : rows()) {
		const QList<snurra_tile *> tiles = lane(row);
		for (int i = 0; i < tiles.size(); ++i) {
			snurra_tile *tile = tiles.at(i);
			const int64_t from = lane_start(tile);
			const int64_t to = i + 1 < tiles.size() ? lane_start(tiles.at(i + 1)) : from + timeline_length(tile);
			if (to > from) segments.push_back({ from, to, double(tile->x()), double(tile->x() + tile->width()) });
		}
	}
	if (segments.empty()) return -1;
	for (const segment &one : segments)
		if (time >= one.from && time <= one.to) return one.left + double(time - one.from) / double(one.to - one.from) * (one.right - one.left);
	const segment *first = &segments.front(), *last = &segments.front();
	for (const segment &one : segments) {
		if (one.from < first->from) first = &one;
		if (one.to > last->to) last = &one;
	}
	/* Before the first track: the lead from the set's start, as laid. */
	if (time < first->from && m_lanes) {
		const double origin = double(m_lanes->geometry().left() - m_lanes->scroll);
		if (first->from <= 0) return origin;
		return origin + double(time) / double(first->from) * (first->left - origin);
	}
	return last->right + double(time - last->to) / double(last->to - last->from) * (last->right - last->left);
}

/* A range drawn by the hand, from `from_x` to `to_x` across the window:
 * either way, onto the snap's grid where snapping is on. */
void snurra_node::draw_range(double from_x, double to_x, bool done, bool snap) {
	if (m_tiles.isEmpty()) return;
	int64_t a = std::max<int64_t>(0, time_at_x(int(std::lround(from_x)))), b = std::max<int64_t>(0, time_at_x(int(std::lround(to_x))));
	if (snap) {
		a = snapped_time(a);
		b = snapped_time(b);
	}
	if (a > b) std::swap(a, b);
	set_range(a, b);
	if (done) qCInfo(node_log, "a range drawn by the hand: %.3f s to %.3f s", double(m_range_from) / m_engine->rate(), double(m_range_to) / m_engine->rate());
}

void snurra_node::set_range(int64_t from, int64_t to) {
	if (to <= from || from < 0) from = to = -1;
	if (from == m_range_from && to == m_range_to) return;
	m_range_from = from;
	m_range_to = to;
	m_loop_jump_at = 0;
	qCDebug(node_log, "the range %s", has_range() ? qPrintable(QStringLiteral("%1 s to %2 s").arg(double(from) / m_engine->rate(), 0, 'f', 3).arg(double(to) / m_engine->rate(), 0, 'f', 3))
	                                              : "taken away");
	show_range();
	if (m_ruler) m_ruler->update();
}

/* Over the lanes, from its start to its end, cut to their room. */
void snurra_node::show_range() {
	if (!m_range_shade) return;
	const QRect room = m_lanes ? m_lanes->geometry() : QRect();
	if (!has_range() || !room.isValid() || m_tiles.isEmpty()) {
		m_range_shade->hide();
		return;
	}
	const double left = std::max(double(room.left()), timeline_x(m_range_from));
	const double right = std::min(double(room.right() + 1), timeline_x(m_range_to));
	if (right <= left) {
		m_range_shade->hide();
		return;
	}
	QColor shade = palette().color(QPalette::Highlight);
	m_range_shade->setStyleSheet(QStringLiteral("#snurra-range-shade { background: rgba(%1, %2, %3, 50); border-left: 1px solid %4; border-right: 1px solid %4; }")
	                                     .arg(shade.red())
	                                     .arg(shade.green())
	                                     .arg(shade.blue())
	                                     .arg(shade.name()));
	m_range_shade->setGeometry(QRect(QPoint(int(std::lround(left)), room.top()), QPoint(int(std::lround(right)) - 1, room.bottom())));
	m_range_shade->show();
	m_range_shade->raise();
	/* Under the strips' column, which covers what is scrolled past it. */
	if (!m_strip_room->isHidden()) m_strip_room->raise();
	for (snurra_lane_strip *strip : m_strips) strip->raise();
}

void snurra_node::set_looping(bool on) {
	if (m_loop_button && m_loop_button->isChecked() != on) {
		const QSignalBlocker hold(m_loop_button);
		m_loop_button->setChecked(on);
	}
	if (on == m_loop) return;
	m_loop = on;
	m_loop_jump_at = 0;
	m_loop_inside = false;
	qCInfo(node_log, "looping the range %s%s", on ? "on" : "off", on && !has_range() ? ", with no range yet" : "");
}

/*
 * Looping (the evaluation of 2026-12-24: rekordbox's, Ableton's and
 * Audacity's play a range round): with the playhead in the range, its end
 * is heard and the group goes on from its start on that very moment, every
 * lane where the time falls in it -- set ahead on the shared clock, as a
 * jump of bars is, so nothing is skipped or heard twice. A playhead past
 * the range plays on; one before it plays into it, and round.
 */
void snurra_node::run_loop() {
	if (!m_loop || !has_range() || follows_decks()) {
		m_loop_inside = false;
		return;
	}
	bool playing = false;
	for (snurra_tile *tile : m_tiles) playing = playing || tile->playing();
	const qint64 now = snurra_clock_us();
	if (!playing || now < m_loop_jump_at) {
		if (!playing) m_loop_inside = false;
		return;
	}
	const int rate = m_engine->rate();
	const int64_t time = ruler_now();
	const bool inside = time >= m_range_from && time < m_range_to;
	/* Missed by a late tick: its end gone by, the playhead just past it. */
	const bool missed = !inside && m_loop_inside && time >= m_range_to && time < m_range_to + rate / 2;
	m_loop_inside = inside;
	if (!inside && !missed) return;
	const qint64 left_us = qint64(snurra_frames_to_us(m_range_to - time, rate));
	const qint64 least_us = m_engine->latency_us() + 50000;   /* what a start on the clock needs */
	constexpr qint64 TICKS_US = 250000;                       /* two ticks' room, and a little */
	if (!missed && left_us > least_us + TICKS_US) return;
	const qint64 at = now + std::max(left_us, least_us);
	if (missed || left_us < least_us)
		qCInfo(node_log, "the range's end came %lld ms before a jump could be set: back to its start %lld ms late", (long long)(least_us - left_us) / 1000,
		       (long long)(least_us - left_us) / 1000);
	qCDebug(node_log, "the range's end heard in %lld ms: the group back to %.3f s then", (long long)(at - now) / 1000, double(m_range_from) / rate);
	m_loop_jump_at = at;
	jump_group_at(m_range_from, at);
}

void snurra_node::jump_group_at(int64_t time, qint64 at_us) {
	m_stopped = false;
	m_held_time = -1;
	m_following.clear();
	for (int row : rows()) {
		int64_t frame = 0, wait = 0;
		snurra_tile *chosen = lane_at(row, time, frame, &wait);
		for (snurra_tile *tile : lane(row)) {
			if (tile == chosen) {
				tile->play_from(frame, at_us + snurra_frames_to_us(wait, m_engine->rate()));
				continue;
			}
			if (!tile->playing()) continue;
			/* Heard to the moment, then silent, and stopped once it is. */
			tile->deck()->fade(at_us, 1000, 1, 0);
			QPointer<snurra_tile> going = tile;
			const qint64 set_for = m_loop_jump_at;
			QTimer::singleShot(int(std::max<qint64>(0, at_us - snurra_clock_us()) / 1000) + 30, this, [this, going, set_for] {
				if (going && m_loop_jump_at == set_for && going->playing()) {
					going->set_playing(false);
					going->deck()->fade(0, 0, 1, 1);
				}
			});
		}
	}
}

/* ---- the split -------------------------------------------------------- */

/*
 * A track split at timeline frame `time` (the evaluation of 2026-12-24:
 * Ableton's split, Audacity's and rekordbox's edit mode cut a clip where
 * the playhead stands): two tiles of one train, the first ending there and
 * the second beginning there in its file, crossing over nothing -- so
 * heard as one -- each with its part of the envelope, the value at the
 * cut on both sides of it, so its fades go each with its own. Not where
 * the time is not inside it, nor a player in a tile, whose inner tracks
 * have no one place to cut.
 */
snurra_tile *snurra_node::split(snurra_tile *tile, int64_t time) {
	const int rate = m_engine->rate();
	const int64_t start = lane_start(tile), length = timeline_length(tile);
	const int64_t margin = rate / 20;   /* no slivers: a twentieth of a second */
	if (time <= start + margin || time >= start + length - margin) {
		qCDebug(node_log, "%s not split: %.3f s is not inside it (%.3f s to %.3f s)", qPrintable(tile->title()), double(time) / rate,
		        double(start) / rate, double(start + length) / rate);
		return nullptr;
	}
	if (!tile->state().player.empty()) {
		qCInfo(node_log, "%s not split: a player in a tile is cut nowhere", qPrintable(tile->title()));
		return nullptr;
	}
	const double tempo = std::max(0.01, double(tile->deck()->tempo()));
	const int64_t frame = std::llround(double(time - start) * tempo) + snurra_us_to_frames(tile->offset_us(), rate);
	const qint64 cut_us = qint64(snurra_frames_to_us(frame, rate));
	const snurra_tile_state was = tile->state();
	if (cut_us <= was.from_us || cut_us >= was.duration_us) {
		qCInfo(node_log, "%s not split: the cut at %.3f s of its file is outside its part", qPrintable(tile->title()), double(cut_us) / 1e6);
		return nullptr;
	}
	/* The envelope's value at the cut, straight lines in amplitude
	 * between its points, holding before the first and after the last. */
	const QList<QPair<qint64, float>> envelope = was.envelope;
	QList<QPair<qint64, float>> before, after;
	if (!envelope.isEmpty()) {
		float at = envelope.first().second;
		for (int i = 0; i < envelope.size(); ++i) {
			if (envelope.at(i).first <= cut_us) at = envelope.at(i).second;
			if (envelope.at(i).first <= cut_us && i + 1 < envelope.size() && envelope.at(i + 1).first > cut_us) {
				const double t = double(cut_us - envelope.at(i).first) / double(std::max<qint64>(1, envelope.at(i + 1).first - envelope.at(i).first));
				at = float(envelope.at(i).second + (envelope.at(i + 1).second - envelope.at(i).second) * t);
			}
		}
		for (const auto &point : envelope) {
			if (point.first < cut_us) before << point;
			if (point.first > cut_us) after << point;
		}
		before << qMakePair(cut_us, at);
		after.prepend(qMakePair(cut_us, at));
	}
	snurra_tile_state second = was;
	second.from_us = cut_us;
	second.end_us = was.end_us;
	second.envelope = after;
	second.overlap_us = 0;   /* crossing nothing: heard as one */
	second.hand_faded = false;
	second.lane_start_us = 0;
	second.lane_level = 100;
	second.lane_muted = second.lane_solo = false;
	second.lane_pan = 0;
	second.controls = false;
	second.playing = false;
	second.position_us = cut_us;
	second.sampled_at_us = snurra_clock_us();
	second.cue_us = -1;
	second.row = tile->row();
	second.column = tile->column() + 1;
	/* The train after it moved along a place. */
	for (snurra_tile *later : lane(tile->row()))
		if (later->column() > tile->column()) later->set_place(later->row(), later->column() + 1);
	tile->set_envelope(before);
	tile->set_end_us(cut_us);
	m_restoring = true;
	snurra_tile *made = add_tile(second);
	m_restoring = false;
	m_edit_made.insert(track_id(made));
	qCInfo(node_log, "%s split at %.3f s of its file, %.3f s of the set: a second tile from there", qPrintable(tile->title()), double(cut_us) / 1e6,
	       double(time) / rate);
	return made;
}

int snurra_node::split_at_playhead(snurra_tile *only) {
	const int64_t time = ruler_now();
	if (time < 0 || m_tiles.isEmpty() || follows_decks()) {
		qCDebug(node_log, "nothing split: %s", follows_decks() ? "the decks' tracks are theirs" : "no playhead");
		return 0;
	}
	auto under = [this, time](snurra_tile *tile) {
		const int64_t start = lane_start(tile);
		return time > start && time < start + timeline_length(tile);
	};
	QList<snurra_tile *> cut;
	if (only) cut << only;
	else if (m_current && m_tiles.contains(m_current) && under(m_current)) cut << m_current.data();
	else
		for (int row : rows())
			for (snurra_tile *tile : lane(row))
				if (under(tile)) {
					cut << tile;
					break;
				}
	m_pressed = arrangement();
	int made = 0;
	for (snurra_tile *tile : cut)
		if (split(tile, time)) ++made;
	if (made == 0) return 0;
	place_tiles();
	timing_changed();
	edited(made == 1 ? "a track split" : "tracks split");
	for (snurra_tile *tile : cut)
		for (snurra_tile *one : lane(tile->row()))
			qCDebug(node_log, "lane %d after the split: %s, place %d, from %.3f s of its file, in at %.3f s for %.3f s", one->row(), qPrintable(one->title()),
			        one->column(), double(one->from_us()) / 1e6, double(lane_start(one)) / m_engine->rate(), double(timeline_length(one)) / m_engine->rate());
	/* Heard from the second at once, as a lane let go is: the first ends at
	 * the cut, which is where the playhead already is. */
	snurra_tile *clock = nullptr;
	for (snurra_tile *tile : m_tiles)
		if (tile->playing()) clock = tile;
	if (clock) start_group_at(time, true);
	return made;
}

/* ---- the trim --------------------------------------------------------- */

/*
 * A track's start or end pulled in or out by its handle at a lower corner
 * (the evaluation of 2026-12-24: an arranger trims a clip by its edges):
 * what is heard stays where it is on the timeline, the edge alone moving,
 * as Ableton's and Audacity's clips trim. A lane's first track's start
 * moves the lane's begin with it; inside a train an edge is the crossing
 * with the track beside it, so it is pulled in only as far as that
 * crossing goes -- to none, the two then heard one after the other -- and
 * out as far as the train lets them cross. Onto the snap's grid where
 * snapping is on, Shift doing the other; the fades go with the edges.
 */
void snurra_node::trim(snurra_tile *tile, bool start, double pixels, bool done, bool snap) {
	snap = m_snap == snap;
	const QList<snurra_tile *> tiles = lane(tile->row());
	const int i = int(tiles.indexOf(tile));
	if (i < 0) return;
	snurra_tile *before = i > 0 ? tiles.at(i - 1) : nullptr;
	snurra_tile *next = i + 1 < tiles.size() ? tiles.at(i + 1) : nullptr;
	const int rate = m_engine->rate();
	const double tempo = std::max(0.01, double(tile->deck()->tempo()));
	const qint64 whole_us = tile->deck()->whole_length() > 0 ? qint64(snurra_frames_to_us(tile->deck()->whole_length(), rate)) : tile->state().duration_us;
	if (m_trim.tile != tile || m_trim.start != start) {
		m_trim = trim_t();
		m_trim.tile = tile;
		m_trim.start = start;
		m_trim.from_us = tile->from_us();
		m_trim.end_us = tile->state().end_us > 0 ? tile->state().end_us : whole_us;
		m_trim.lane_start_us = tiles.first()->lane_start_us();
		m_trim.overlap_us = before ? qint64(snurra_frames_to_us(overlap(before, tile), rate)) : 0;
		m_trim.next_overlap_us = next ? qint64(snurra_frames_to_us(overlap(tile, next), rate)) : -1;
		m_trim.edge = start ? lane_start(tile) : lane_start(tile) + timeline_length(tile);
		m_trim.per_frame = double(std::max(1, tile->width())) / double(std::max<int64_t>(1, timeline_length(tile)));
		m_trim.fade_in_us = tile->fade_in_us();
		m_trim.fade_out_us = tile->fade_out_us();
		const qint64 duration = tile->state().duration_us;
		for (const auto &point : tile->envelope()) {
			const bool in_fade = m_trim.fade_in_us > 0 && point.first <= m_trim.from_us + m_trim.fade_in_us + 1;
			const bool out_fade = m_trim.fade_out_us > 0 && point.first >= duration - m_trim.fade_out_us - 1;
			if (!in_fade && !out_fade) m_trim.middle << point;
		}
		/* The scale held through the drag, as a lane's move holds it. */
		m_shift_row = tile->row();
		m_shift_laid = m_lanes->laid_width(m_lanes->room);
		m_shift_frames = m_timeline_frames;
		qCDebug(node_log, "%s: its %s's handle taken, at %.3f s of its file", qPrintable(tile->title()), start ? "start" : "end",
		        double(start ? m_trim.from_us : m_trim.end_us) / 1e6);
	}
	/* The pointer's pixels as time out, at the scale as it was pressed,
	 * and as the track's own time at its tempo. */
	const int64_t moved = std::llround(pixels / std::max(1e-9, m_trim.per_frame));
	int64_t edge = m_trim.edge + moved;
	if (snap) edge = snapped_time(edge);
	const qint64 least_us = 100000;   /* a tenth of a second left at least */
	auto track_us = [&](int64_t frames_out) { return qint64(snurra_frames_to_us(std::llround(double(frames_out) * tempo), rate)); };
	if (start) {
		qint64 from = m_trim.from_us + track_us(edge - m_trim.edge);
		qint64 low = 0, high = m_trim.end_us - least_us;
		/* A lane's first: its begin no earlier than the set's start. */
		if (!before) low = std::max(low, m_trim.from_us - qint64(double(m_trim.lane_start_us) * tempo));
		/* Inside a train: no further in than the crossing goes. */
		else high = std::min(high, m_trim.from_us + qint64(double(m_trim.overlap_us) * tempo));
		const qint64 wanted = from;
		from = std::clamp(from, std::min(low, high), high);
		if (from != wanted)
			qCDebug(node_log, "%s: its start held at %.3f s of its file, %.3f s asked: %s", qPrintable(tile->title()), double(from) / 1e6, double(wanted) / 1e6,
			        from == high ? (before ? "the crossing with the track before goes no further" : "a tenth of a second is left") : "the set's start");
		const qint64 by_out = qint64(double(from - m_trim.from_us) / tempo);
		tile->set_from_us(from);
		if (!before) tiles.first()->set_lane_start_us(m_trim.lane_start_us + by_out);
		else tile->set_overlap_us(std::max<qint64>(0, m_trim.overlap_us - by_out));
	} else {
		qint64 end = m_trim.end_us + track_us(edge - m_trim.edge);
		qint64 low = tile->from_us() + least_us, high = whole_us;
		/* Before a train's next: no further in than their crossing goes. */
		if (next) low = std::max(low, m_trim.end_us - qint64(double(m_trim.next_overlap_us) * tempo));
		const qint64 wanted = end;
		end = std::clamp(end, low, std::max(low, high));
		if (end != wanted)
			qCDebug(node_log, "%s: its end held at %.3f s of its file, %.3f s asked: %s", qPrintable(tile->title()), double(end) / 1e6, double(wanted) / 1e6,
			        end == high ? "its file's end" : next ? "the crossing with the track after goes no further" : "a tenth of a second is left");
		const qint64 by_out = qint64(double(end - m_trim.end_us) / tempo);
		tile->set_end_us(end >= whole_us ? -1 : end);
		if (next) next->set_overlap_us(std::max<qint64>(0, m_trim.next_overlap_us + by_out));
	}
	/* The fades as long as they were, from the edges as they now are. */
	tile->set_envelope(m_trim.middle);
	if (m_trim.fade_in_us > 0) tile->set_fade(true, std::min(m_trim.fade_in_us, tile->shown_us() / 2));
	if (m_trim.fade_out_us > 0) tile->set_fade(false, std::min(m_trim.fade_out_us, tile->shown_us() / 2));
	cross_again(tile->row());
	if (!done) return;
	qCInfo(node_log, "%s trimmed: from %.3f s to %s of its file", qPrintable(tile->title()), double(tile->from_us()) / 1e6,
	       tile->state().end_us > 0 ? qPrintable(QStringLiteral("%1 s").arg(double(tile->state().end_us) / 1e6, 0, 'f', 3)) : "its end");
	m_trim = trim_t();
	m_shift_row = -1;
	release_scale();
	edited(start ? "a track's start trimmed" : "a track's end trimmed");
	snurra_tile *clock = nullptr;
	for (snurra_tile *other : m_tiles)
		if (other->playing()) clock = other;
	if (clock) start_group_at(group_time(clock), true);
}

/* ---- markers (sec 3b) -------------------------------------------------- */

void snurra_node::sort_markers() {
	std::stable_sort(m_markers.begin(), m_markers.end(), [](const marker_t &a, const marker_t &b) { return a.at_us < b.at_us; });
}

int snurra_node::add_marker(qint64 at_us, const QString &name) {
	m_pressed = arrangement();
	marker_t made;
	made.at_us = std::max<qint64>(0, at_us);
	made.name = name.trimmed().isEmpty() ? tr("Marker %1").arg(m_markers.size() + 1) : name.trimmed();
	m_markers << made;
	sort_markers();
	const int index = int(m_markers.indexOf(made));
	qCInfo(node_log, "a marker \"%s\" put at %.3f s", qPrintable(made.name), double(made.at_us) / 1e6);
	if (m_ruler) m_ruler->update();
	edited("a marker put");
	return index;
}

void snurra_node::rename_marker(int index, const QString &name) {
	if (index < 0 || index >= m_markers.size() || name.trimmed().isEmpty() || name.trimmed() == m_markers.at(index).name) {
		qCDebug(node_log, "marker %d not renamed: nothing new to call it", index);
		return;
	}
	m_pressed = arrangement();
	qCInfo(node_log, "the marker \"%s\" renamed \"%s\"", qPrintable(m_markers.at(index).name), qPrintable(name.trimmed()));
	m_markers[index].name = name.trimmed().left(200);
	if (m_ruler) m_ruler->update();
	edited("a marker renamed");
}

void snurra_node::remove_marker(int index) {
	if (index < 0 || index >= m_markers.size()) return;
	m_pressed = arrangement();
	qCInfo(node_log, "the marker \"%s\" at %.3f s taken away", qPrintable(m_markers.at(index).name), double(m_markers.at(index).at_us) / 1e6);
	m_markers.removeAt(index);
	if (m_ruler) m_ruler->update();
	edited("a marker taken away");
}

void snurra_node::go_to_marker(int index) {
	if (index < 0 || index >= m_markers.size() || m_tiles.isEmpty()) return;
	qCDebug(node_log, "to the marker \"%s\", %.3f s", qPrintable(m_markers.at(index).name), double(m_markers.at(index).at_us) / 1e6);
	seek_timeline(snurra_us_to_frames(m_markers.at(index).at_us, m_engine->rate()));
}

/* A flag's reach: a finger's half on a ruler a finger high. */
int snurra_node::marker_at(int x) const {
	const int reach = m_ruler && static_cast<snurra_ruler *>(m_ruler)->touch() ? snurra_tile::TOUCH / 3 : 5;
	int found = -1, nearest = reach + 1;
	for (int i = 0; i < m_markers.size(); ++i) {
		const double at = timeline_x(snurra_us_to_frames(m_markers.at(i).at_us, m_engine->rate()));
		const int far = int(std::lround(std::abs(at - x)));
		if (at >= 0 && far < nearest) {
			nearest = far;
			found = i;
		}
	}
	return found;
}

/* A marker's flag on the ruler: pressed (0), dragged (1), let go after a
 * drag (2), or clicked (3) -- which goes to it. */
void snurra_node::marker_pressed(int index, int x, int phase) {
	if (index < 0 || index >= m_markers.size()) return;
	switch (phase) {
	case 0:
		m_pressed = arrangement();
		m_marker_held = index;
		return;
	case 1:
	case 2: {
		if (m_marker_held != index) return;
		const int64_t time = snapped_time(std::max<int64_t>(0, time_at_x(x)));
		m_markers[index].at_us = qint64(snurra_frames_to_us(time, m_engine->rate()));
		if (m_ruler) m_ruler->update();
		if (phase == 1) return;
		m_marker_held = -1;
		sort_markers();
		qCInfo(node_log, "a marker dragged to %.3f s", double(snurra_frames_to_us(time, m_engine->rate())) / 1e6);
		edited("a marker dragged");
		return;
	}
	default:
		m_marker_held = -1;
		go_to_marker(index);
	}
}

/* What the menu has of the markers: one put at the playhead, or where it
 * was pressed on the ruler; the one under it gone to, renamed or taken
 * away; and every one to go to. */
void snurra_node::add_marker_menu(QMenu *menu, int ruler_x) {
	const int rate = m_engine->rate();
	QAction *add = menu->addAction(tr("Put a marker at the playhead") + QLatin1Char('\t') + QKeySequence(Qt::CTRL | Qt::Key_M).toString(QKeySequence::NativeText));
	add->setObjectName(QStringLiteral("snurra-marker-add"));
	connect(add, &QAction::triggered, this, [this, rate] { add_marker(qint64(snurra_frames_to_us(std::max<int64_t>(0, ruler_now()), rate))); });
	if (ruler_x >= 0) {
		const int64_t at = snapped_time(std::max<int64_t>(0, time_at_x(ruler_x)));
		QAction *here = menu->addAction(tr("Put a marker here"));
		here->setObjectName(QStringLiteral("snurra-marker-add-here"));
		connect(here, &QAction::triggered, this, [this, at, rate] { add_marker(qint64(snurra_frames_to_us(at, rate))); });
		const int under = marker_at(ruler_x);
		if (under >= 0) {
			const QString name = m_markers.at(under).name;
			QAction *go = menu->addAction(tr("Go to %1").arg(name));
			go->setObjectName(QStringLiteral("snurra-marker-go"));
			connect(go, &QAction::triggered, this, [this, under] { go_to_marker(under); });
			QAction *rename = menu->addAction(tr("Rename %1...").arg(name));
			rename->setObjectName(QStringLiteral("snurra-marker-rename"));
			connect(rename, &QAction::triggered, this, [this, under, name] {
				snurra_ask_line(this, tr("Rename the marker"), tr("What the marker at this place is called:"), name, [this, under, name](const QString &line) {
					/* Still the one asked about: a step undone meanwhile may have moved it. */
					if (under < m_markers.size() && m_markers.at(under).name == name) rename_marker(under, line);
				});
			});
			QAction *gone = menu->addAction(tr("Take %1 away").arg(name));
			gone->setObjectName(QStringLiteral("snurra-marker-remove"));
			connect(gone, &QAction::triggered, this, [this, under] { remove_marker(under); });
		}
	}
	if (!m_markers.isEmpty()) {
		QMenu *all = menu->addMenu(tr("Go to a marker"));
		all->setObjectName(QStringLiteral("snurra-markers"));
		for (int i = 0; i < m_markers.size(); ++i) {
			const qint64 tenths = m_markers.at(i).at_us / 100000;
			QAction *one = all->addAction(tr("%1  %2:%3.%4", "a marker's name and where it is")
			                                      .arg(m_markers.at(i).name)
			                                      .arg(tenths / 600)
			                                      .arg(tenths / 10 % 60, 2, 10, QLatin1Char('0'))
			                                      .arg(tenths % 10));
			one->setObjectName(QStringLiteral("snurra-marker-%1").arg(i));
			connect(one, &QAction::triggered, this, [this, i] { go_to_marker(i); });
		}
	}
}

/* ---- lanes' heights (sec 3b) ------------------------------------------ */

/*
 * A lane as high as the hand drags its lower edge -- on its strip, or on
 * its waveforms' foot -- from a strip a line high to twelve lines (the
 * evaluation of 2026-12-24: every lane was one height, as Ableton's,
 * Audacity's and Ardour's are not). Kept on the lane's first track, for
 * every track of it; a step to undo once let go.
 */
void snurra_node::size_lane(int row, double pixels, bool done) {
	const QList<snurra_tile *> tiles = lane(row);
	if (tiles.isEmpty()) return;
	snurra_tile *first = tiles.first();
	if (m_sizing_from < 0) {
		m_sizing_from = first->wave_height();
		m_pressed = arrangement();
	}
	const int least = first->folded_height() + 4, most = first->usual_wave_height() * 4;
	const int height = std::clamp(m_sizing_from + int(std::lround(pixels)), least, most);
	if (height != first->wave_height() || first->lane_folded()) {
		for (snurra_tile *tile : tiles) tile->set_lane_look(height == first->usual_wave_height() ? 0 : height, false);
		lay_out_timeline();
		fit_to_drawers();
	}
	if (!done) return;
	qCInfo(node_log, "lane %d %d px high, from %d", row, first->wave_height(), m_sizing_from);
	m_sizing_from = -1;
	update_strips();
	edited("a lane's height");
}

void snurra_node::set_lane_height(int row, int height) {
	const QList<snurra_tile *> tiles = lane(row);
	if (tiles.isEmpty()) return;
	m_pressed = arrangement();
	for (snurra_tile *tile : tiles) tile->set_lane_look(std::max(0, height), false);
	qCInfo(node_log, "lane %d made %d px high", row, height);
	place_tiles();
	fit_to_drawers();
	edited("a lane's height");
}

/* Folded to a strip a line high, and back as it was (the evaluation of
 * 2026-12-24: a lane put aside took a lane's room). */
void snurra_node::fold_lane(int row, bool folded) {
	const QList<snurra_tile *> tiles = lane(row);
	if (tiles.isEmpty() || tiles.first()->lane_folded() == folded) return;
	m_pressed = arrangement();
	const int height = tiles.first()->lane_height();
	for (snurra_tile *tile : tiles) tile->set_lane_look(height, folded);
	qCInfo(node_log, "lane %d %s", row, folded ? "folded to a strip" : "unfolded");
	place_tiles();
	fit_to_drawers();
	edited(folded ? "a lane folded" : "a lane unfolded");
}

void snurra_node::set_pencil_shape(int shape) {
	m_pencil_shape = std::clamp(shape, 0, int(snurra_tile::PENCIL_SHAPES) - 1);
	for (snurra_tile *tile : m_tiles) tile->set_pencil_shape(m_pencil_shape);
	qCInfo(node_log, "the pencil draws shape %d: 0 the hand's way, 1 a ramp, 2 a saw, 3 a sine, 4 a square", m_pencil_shape);
	set_pencil(true);
	update_strips();
}

void snurra_node::set_pencil(bool on) {
	if (on == m_pencil) return;
	m_pencil = on;
	for (snurra_tile *tile : m_tiles) tile->set_pencil(on);
	qCInfo(node_log, "the pencil %s", on ? "taken: a drag over a lane's curve draws through many points" : "put down: a press puts or takes a point");
	update_strips();
}

qint64 snurra_node::snapped_track_us(snurra_tile *tile, qint64 track_us) const {
	if (!m_snap || !tile || !m_tiles.contains(tile)) return track_us;
	const int rate = m_engine->rate();
	const double tempo = std::max(0.01, double(tile->deck()->tempo()));
	/* Its lane's time where the track is at `track_us`, as the timeline
	 * lays it: from its begin, past its nudge, at its tempo. */
	const int64_t begin = lane_start(tile);
	const int64_t in = snurra_us_to_frames(track_us - tile->state().from_us - tile->offset_us(), rate);
	const int64_t out = begin + std::llround(double(in) / tempo);
	const int64_t snapped = snapped_time(out);
	if (snapped == out) return track_us;
	const qint64 back = tile->state().from_us + tile->offset_us() + qint64(snurra_frames_to_us(std::llround(double(snapped - begin) * tempo), rate));
	const qint64 kept = std::clamp<qint64>(back, 0, std::max<qint64>(0, tile->state().duration_us));
	qCDebug(node_log, "%s: a point at %.3f s of its track onto the snap's grid, %.3f s", qPrintable(tile->title()), double(track_us) / 1e6, double(kept) / 1e6);
	return kept;
}

/*
 * A lane's curve shown and edited on its waveforms (sec 3b, "Automation"):
 * none, the level's envelope, or a curve of its automation -- every track
 * of the lane, as its look is. A view, not an edit: no step to undo.
 */
void snurra_node::show_lane_curve(int row, int which) {
	const QList<snurra_tile *> tiles = lane(row);
	if (tiles.isEmpty()) return;
	for (snurra_tile *tile : tiles) tile->show_curve(which);
	qCInfo(node_log, "lane %d shows %s", row, which == snurra_tile::CURVE_NONE ? "no curve" : qPrintable(snurra_lane_strip::curve_name(which)));
	update_strips();
	reshape();
}

/*
 * No taller than the screen (the evaluation of 2026-12-24: a screen's
 * worth of lanes grew the window past the screen, and the lanes below it
 * could not be reached): the lanes' room as much of the screen as the bar,
 * the ruler and the panel leave, the rest scrolled -- a scroll bar at
 * their right, the wheel over them, a finger on the bar.
 */
void snurra_node::fit_lanes_height() {
	if (!m_lanes || !layout()) return;
	const QScreen *on = screen();
	const int screen_height = on ? on->availableGeometry().height() : 0;
	const int was = m_lanes->most_height;
	m_lanes->most_height = 0;
	/* Every box's hint again, the inner ones too: each keeps its own, and
	 * the window's read from stale ones said the lanes were all of it. */
	for (QLayout *inner : layout()->findChildren<QLayout *>()) inner->invalidate();
	layout()->invalidate();
	const int full = m_lanes->sizeHint().height();
	const int others = std::max(0, layout()->sizeHint().height() - full);
	const int room = screen_height - others;
	const int least = m_tiles.isEmpty() ? 0 : m_tiles.first()->usual_wave_height();
	m_lanes->most_height = screen_height > 0 && full > room ? std::max(least, room) : 0;
	for (QLayout *inner : layout()->findChildren<QLayout *>()) inner->invalidate();
	layout()->invalidate();
	if (m_lanes->most_height != was)
		qCDebug(node_log, "the lanes %d px of %d: %s", m_lanes->most_height > 0 ? m_lanes->most_height : full, full,
		        m_lanes->most_height > 0 ? "past the screen, scrolled" : "all in sight");
	const bool scrolled = m_lanes->most_height > 0;
	if (!scrolled) m_lanes->vscroll = 0;
	if (m_vscroll_bar && scrolled != !m_vscroll_bar->isHidden()) m_vscroll_bar->setVisible(scrolled);
}

/* The scroll bar told, and what is scrolled past the lanes' room covered:
 * the tracks are the window's own children, cut away above by the ruler
 * and below by a cover, as the strips' column cuts them at the left. */
void snurra_node::cover_lanes() {
	const QRect room = m_lanes->geometry();
	const bool scrolled = m_lanes->most_height > 0 && room.isValid();
	if (m_vscroll_bar) {
		const QSignalBlocker hold(m_vscroll_bar);
		m_vscroll_bar->setRange(0, m_lanes->most_vscroll());
		m_vscroll_bar->setPageStep(std::max(1, room.height()));
		m_vscroll_bar->setSingleStep(std::max(1, room.height() / 10));
		m_vscroll_bar->setValue(m_lanes->vscroll);
	}
	for (int side = 0; side < 2; ++side) {
		QWidget *&cover = m_lanes_cover[side];
		if (!scrolled) {
			if (cover) cover->hide();
			continue;
		}
		if (!cover) {
			cover = new QWidget(this);
			cover->setObjectName(QStringLiteral("snurra-lanes-cover"));
			cover->setAttribute(Qt::WA_StyledBackground);
			cover->setStyleSheet(QStringLiteral("#snurra-lanes-cover { background: palette(window); }"));
		}
		const int top = side == 0 ? 0 : room.bottom() + 1;
		const int bottom = side == 0 ? room.top() : height();
		cover->setGeometry(0, top, width(), std::max(0, bottom - top));
		cover->show();
		cover->raise();
	}
	if (!scrolled) return;
	/* Over the cover, what stands above and below the lanes. */
	for (QWidget *above : { m_bar, static_cast<QWidget *>(m_overview), m_ruler, m_strip_room_ruler })
		if (above) above->raise();
	if (m_scroll_bar) m_scroll_bar->raise();
	if (m_vscroll_bar) m_vscroll_bar->raise();
	for (int i = 0; i < m_under->count(); ++i)
		if (QWidget *one = m_under->itemAt(i)->widget()) one->raise();
	for (QWidget *one : findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly))
		if (one->objectName() == QLatin1String("snurra-lyric-strip")) one->raise();
	if (QSizeGrip *grip = findChild<QSizeGrip *>(QString(), Qt::FindDirectChildrenOnly)) grip->raise();
}

bool snurra_node::play_on_kept() {
	return QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("player/play_on"), false).toBool();
}

void snurra_node::set_play_on(bool on, const QString &root, bool keep) {
	m_play_on = on;
	m_play_on_root = root;
	m_play_on_after.clear();
	m_play_on_now = false;
	if (m_play_on_stop) m_play_on_stop->store(true);
	m_play_on_stop.reset();
	if (keep) {
		/* Off is how it is unless it was turned on: no choice to keep. */
		QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
		if (on) settings.setValue(QStringLiteral("player/play_on"), true);
		else settings.remove(QStringLiteral("player/play_on"));
	}
	qCInfo(node_log, "playing on through the folder %s", on ? "on" : "off");
}

/* On every tick of the trains: what has been played taken away, and what
 * comes after the last looked for well before its end. */
void snurra_node::run_play_on() {
	if (m_play_on_played) {
		snurra_tile *played = m_play_on_played;
		m_play_on_played = nullptr;
		/* A hand back on it, it is being played again: it stays. */
		if (m_tiles.contains(played) && !played->playing() && m_tiles.size() > 1) {
			qCDebug(node_log, "%s played: taken from the window", qUtf8Printable(played->state().source));
			remove_tile(played);
		}
	}
	if (!m_play_on || m_loops_left != 0 || follows_decks() || rows().size() != 1) return;
	snurra_tile *last = lane(rows().first()).last();
	if (!last->playing() || last->live() || !last->deck()->opened() || last->deck()->length() <= 0) return;
	constexpr double AHEAD_S = 20;
	const double left = double(last->deck()->length() - last->frame_now()) / last->deck()->rate() / std::max(0.25, double(last->tempo()));
	if (left < AHEAD_S) look_on(last);
}

void snurra_node::look_on(snurra_tile *last) {
	const QString now = last->state().source;
	if (m_play_on_after == now || !QFileInfo(now).isFile()) return;
	m_play_on_after = now;
	const auto stop = m_play_on_stop = std::make_shared<std::atomic<bool>>(false);
	const int rate = m_engine->rate();
	const QString root = m_play_on_root.isEmpty() ? snurra_sound_ends::root_for(now, snurra_library::usual_folder()) : m_play_on_root;
	QPointer<snurra_node> self = this;
	QPointer<snurra_tile> held = last;
	snurra_sound_ends::pool()->start([self, held, stop, rate, now, root] {
		const snurra_sound_ends::next_t next =
		        snurra_sound_ends::next_after(now, snurra_sound_ends::after_in_folder(now), root, rate, [stop] { return stop->load(); });
		QMetaObject::invokeMethod(QCoreApplication::instance(), [self, held, stop, now, next] {
			if (!self || !held || stop->load() || !self->m_play_on || !self->m_tiles.contains(held)) return;
			const bool at_once = self->m_play_on_now;
			self->m_play_on_now = false;
			if (next.path.isEmpty()) {
				qCInfo(node_log, "%s is the last of its folders: nothing is played after it", qUtf8Printable(now));
				return;
			}
			/* Something else was put after it meanwhile. */
			if (self->lane(held->row()).last() != held) return;
			qCInfo(node_log, "after %s comes %s", qUtf8Printable(now), qUtf8Printable(next.path));
			snurra_tile_state state;
			state.source = next.path;
			state.duration_us = 180000000;
			state.sampled_at_us = snurra_clock_us();
			state.row = held->row();
			state.column = held->column() + 1;
			state.level = held->level();
			state.overlap_us = 0;   /* straight after: an album's tracks run on into each other */
			snurra_tile *tile = self->add_tile(state);
			if (at_once && tile) self->step_train(held, 1);
		}, Qt::QueuedConnection);
	});
}

/*
 * A train's crossfades drawn on its tiles (project.md sec 3b): each tile's
 * overlap with the one before as its fade in, with the one after as its
 * fade out -- the same overlap the train plays -- as fractions of the
 * track. On every tick of the trains, so a length found, a tempo moved or
 * a tile come or gone shows within a tenth of a second.
 */
void snurra_node::show_crossfades() {
	for (int row : rows()) {
		const QList<snurra_tile *> tiles = lane(row);
		for (int i = 0; i < tiles.size(); ++i) {
			snurra_tile *tile = tiles.at(i);
			const double length = double(timeline_length(tile));
			if (length <= 0) {
				tile->set_crossfade(0, 0);
				continue;
			}
			const double in = i > 0 && !tile->state().hand_faded ? double(overlap(tiles.at(i - 1), tile)) / length : 0;
			const double out = i + 1 < tiles.size() && !tiles.at(i + 1)->state().hand_faded ? double(overlap(tile, tiles.at(i + 1))) / length : 0;
			tile->set_crossfade(in, out);
		}
	}
}

/*
 * The stack (project.md sec 3b, step 4): rows are lanes, played at once on
 * one timeline, each lane a train along it. So the transport is the
 * group's -- play, pause or seek on any tile moves every lane -- and a
 * time on that timeline is a lane's own: its tiles one after another, each
 * next one starting its overlap before the one before ends, as a train
 * plays them. Every lane is started on one moment of the shared clock,
 * anchored (deck.h), so the lanes are in step to the frame however their
 * readers fare; the lead only keeps a slow reader from losing a lane's
 * first frames.
 */
QList<snurra_tile *> snurra_node::lane(int row) const {
	QList<snurra_tile *> tiles;
	for (snurra_tile *tile : m_tiles)
		if (tile->row() == row) tiles << tile;
	std::sort(tiles.begin(), tiles.end(), [](snurra_tile *a, snurra_tile *b) { return a->column() < b->column(); });
	return tiles;
}

int64_t snurra_node::lane_begin(int row) const {
	const QList<snurra_tile *> tiles = lane(row);
	return tiles.isEmpty() ? 0 : snurra_us_to_frames(tiles.first()->lane_start_us(), m_engine->rate());
}

int64_t snurra_node::lane_start(snurra_tile *tile) const {
	return timeline().start(int(ordered().indexOf(tile)));
}

/* A tile's frames in its train: a part's are its own, not those before it. */
static int64_t part_length(const snurra_tile *tile) {
	const int64_t whole = tile->length_frames();
	const int64_t from = snurra_us_to_frames(tile->state().from_us, tile->deck()->rate());
	return whole > 0 && from > 0 ? std::max<int64_t>(1, whole - from) : whole;
}

/* A tile's length on its lane's timeline, in frames out: its track's
 * length at its tempo. */
int64_t snurra_node::timeline_length(snurra_tile *tile) const {
	snurra_timeline_track one;
	one.length = part_length(tile);
	one.tempo = tile->deck()->tempo();
	return snurra_timeline::length_out(one);
}

snurra_timeline snurra_node::timeline() const {
	snurra_timeline made(m_engine->rate());
	for (snurra_tile *tile : ordered()) {
		const QList<snurra_tile *> tiles = lane(tile->row());
		snurra_timeline_track one;
		one.length = part_length(tile);
		one.tempo = tile->deck()->tempo();
		one.offset = snurra_us_to_frames(tile->offset_us(), m_engine->rate());
		one.grid = tile->beats();
		one.grid.first -= snurra_us_to_frames(tile->state().from_us, m_engine->rate());
		/* A window's lane is a train: its first comes in at the lane's
		 * begin, each after it follows the one before. */
		if (tiles.first() == tile) {
			one.position = snurra_us_to_frames(tile->lane_start_us(), m_engine->rate());
		} else {
			one.follows = int(made.tracks.size()) - 1;
			const qint64 chosen_us = tile->state().overlap_us;
			one.chosen_overlap = chosen_us >= 0 ? snurra_us_to_frames(chosen_us, m_engine->rate()) : -1;
		}
		made.tracks.push_back(one);
	}
	return made;
}

QList<snurra_tile *> snurra_node::ordered() const {
	QList<snurra_tile *> order;
	for (int row : rows()) order << lane(row);
	return order;
}

void snurra_node::play_group(snurra_tile *from, bool playing) {
	if (follows_decks()) {
		snurra_wire::message asked;
		asked.type = snurra_wire::PLAY;
		asked.time = playing ? 1 : 0;
		send(m_follow_socket, asked);
		return;
	}
	if (!playing) {
		m_stopped = true;
		/* Where the group stands while paused: the latest of the lanes
		 * playing -- not the place of whichever track is touched next,
		 * which moved the ruler and where play began again (the
		 * evaluation of 2026-12-23). */
		int64_t held = -1;
		for (snurra_tile *tile : m_tiles)
			if (tile->playing()) held = std::max(held, group_time(tile));
		if (held >= 0) m_held_time = held;
		for (snurra_tile *tile : m_tiles)
			if (tile->playing()) tile->set_playing(false);
		return;
	}
	/* Played at its end -- every lane past its last tile -- it plays
	 * again from the start, as Winamp's play after the end does; else
	 * nothing at all would sound. */
	int64_t time = m_held_time >= 0 ? m_held_time : group_time(from);
	m_held_time = -1;
	bool any = false;
	for (int row : rows()) {
		int64_t frame = 0;
		/* Standing on its last frame, a tile ended is no more to play: the
		 * time at the end still found it, and play started there, ended
		 * at once and stayed at the end, so space did nothing at all. */
		const snurra_tile *there = lane_at(row, time, frame);
		any = any || (there && !there->deck()->ended());
	}
	if (!any) qCInfo(node_log, "played at its end: from the start again");
	start_group_at(any ? time : 0);
}

/*
 * The group's time, from `from` where it says it: a late lane not yet
 * begun stands at its first frame, which says only that the time is not
 * past its begin -- then another lane's tile, one that has begun, says it.
 */
int64_t snurra_node::group_time(snurra_tile *from) const {
	auto begun = [this](snurra_tile *tile) {
		const QList<snurra_tile *> tiles = lane(tile->row());
		return lane_begin(tile->row()) == 0 || tiles.isEmpty() || tiles.first() != tile
		       || tile->frame_now() > snurra_us_to_frames(tile->offset_us(), m_engine->rate());
	};
	if (begun(from)) return time_of(from);
	for (snurra_tile *tile : m_tiles)
		if (tile->playing() && begun(tile)) return time_of(tile);
	for (snurra_tile *tile : m_tiles)
		if (begun(tile)) return std::min(time_of(tile), time_of(from));
	return time_of(from);
}

QList<int> snurra_node::rows() const {
	QList<int> rows;
	for (snurra_tile *tile : m_tiles)
		if (!rows.contains(tile->row())) rows << tile->row();
	/* Top to bottom: "the first lane" is the top one, not the first added
	 * -- a lane moved or a track replaced came last (2026-12-23). */
	std::sort(rows.begin(), rows.end());
	return rows;
}

snurra_tile *snurra_node::lane_at(int row, int64_t time, int64_t &frame, int64_t *wait) const {
	if (wait) *wait = 0;
	const QList<snurra_tile *> tiles = lane(row);
	if (tiles.isEmpty()) return nullptr;
	const QList<snurra_tile *> order = ordered();
	const snurra_timeline made = timeline();
	const snurra_timeline::place found = made.at(made.train(int(order.indexOf(tiles.first()))), time);
	if (wait) *wait = found.wait;
	if (found.track < 0) return nullptr;
	frame = found.frame;
	return order.at(found.track);
}

void snurra_node::seek_group(snurra_tile *from, qint64 position_us) {
	const int64_t time = lane_start(from) + std::llround(double(snurra_us_to_frames(position_us - from->offset_us(), m_engine->rate()))
	                                                    / from->deck()->tempo());
	seek_timeline(time);
}

void snurra_node::wind(int step, bool large, qint64 far_us) {
	/* One track, its own way: a loop goes along with it. */
	if (m_tiles.size() == 1 && !follows_decks()) {
		snurra_tile *only = m_tiles.first();
		if (far_us) only->seek_by(step * far_us);
		else only->jump(step, large);
		return;
	}
	const int rate = m_engine->rate();
	const qint64 now_us = snurra_clock_us();
	int64_t now = ruler_now();
	if (now < 0) return;
	const bool playing = std::any_of(m_tiles.cbegin(), m_tiles.cend(), [](const snurra_tile *tile) { return tile->playing(); });
	/* Playing, the last winding is heard only a lead later: on from where
	 * it goes, or a key held would never get further than its first. */
	constexpr qint64 HEARD_BY_US = 1000000;
	if (playing && m_wound_to >= 0 && now_us - m_wound_us < HEARD_BY_US) now = m_wound_to + snurra_us_to_frames(now_us - m_wound_us, rate);
	/* The track there, one with beats before one without: a group's tracks
	 * are all set playing, each for its own moment. */
	const snurra_tile *heard = nullptr;
	for (int row : rows()) {
		int64_t frame = 0;
		const snurra_tile *there = lane_at(row, now, frame);
		if (there && (!heard || (!heard->beats().valid() && there->beats().valid()))) heard = there;
	}
	if (!heard) heard = m_tiles.last();
	/* The track's step is in its own time, the set's in what is heard. */
	const double by_us = far_us ? double(far_us) : double(heard->jump_us(large)) / std::max(0.05, double(heard->tempo()));
	const int64_t to = std::clamp<int64_t>(now + step * std::llround(by_us * rate / 1e6), 0, set_end());
	qCDebug(node_log, "the set wound from %.3f s to %.3f s, by %.3f s", double(now) / rate, double(to) / rate, step * by_us / 1e6);
	seek_timeline(to);
	m_wound_to = to;
	m_wound_us = now_us;
}

/* The group to timeline frame `time`: playing, it plays on from there;
 * paused, each lane is held where the time falls in it. */
void snurra_node::seek_timeline(int64_t time) {
	m_wound_to = -1;   /* sought: the keys go on from here (wind) */
	if (follows_decks()) {
		snurra_wire::message asked;
		asked.type = snurra_wire::SEEK;
		asked.time = snurra_frames_to_us(std::max<int64_t>(0, time), m_engine->rate());
		send(m_follow_socket, asked);
		m_follow_held = -1;
		return;
	}
	m_held_time = std::max<int64_t>(0, time);   /* paused, the group stands here now */
	for (snurra_tile *tile : m_tiles) {
		if (tile->playing()) {
			start_group_at(time, true);
			return;
		}
	}
	/* Paused: each lane held where the time falls in it. */
	for (int row : rows()) {
		int64_t frame = 0;
		if (snurra_tile *tile = lane_at(row, time, frame)) {
			qCDebug(node_log, "paused, lane %d held at %.3f s of %s", row, double(frame) / m_engine->rate(), qPrintable(tile->title()));
			tile->hold_at(frame);
		}
	}
}

/*
 * mplayer's < and >: the playlist's previous and next file, which here is
 * the train's -- the lane's previous or next tile, from its start, the
 * group with it. The one now is the lane's playing tile, else the one the
 * keys are on; before the first is the first's start.
 */
void snurra_node::step(int direction) {
	snurra_tile *tile = m_current && m_tiles.contains(m_current) ? m_current.data() : nullptr;
	for (snurra_tile *candidate : m_tiles)
		if (candidate->playing() && (!tile || !tile->playing())) tile = candidate;
	if (!tile && !m_tiles.isEmpty()) tile = m_tiles.first();
	if (tile) step_train(tile, direction);
}

void snurra_node::step_train(snurra_tile *tile, int direction) {
	const QList<snurra_tile *> tiles = lane(tile->row());
	snurra_tile *now = tile;
	for (snurra_tile *candidate : tiles)
		if (candidate->playing()) now = candidate;
	const int to = qBound(0, int(tiles.indexOf(now)) + direction, int(tiles.size()) - 1);
	if (direction > 0 && to == tiles.indexOf(now)) {
		/* After the last: the folder's next, where it is played on. */
		if (!m_play_on || rows().size() != 1) return;
		m_play_on_now = true;
		look_on(now);
		return;
	}
	snurra_tile *next = tiles.at(to);
	seek_group(next, next->offset_us());
}

void snurra_node::start_group_at(int64_t time, bool moving) {
	m_stopped = false;
	m_held_time = -1;
	const qint64 now = snurra_clock_us();
	const qint64 at = now + m_engine->latency_us() + 50000;
	/* Playing, `time` is the group's time now, and the switch is heard at
	 * `at`: the old place plays on until then, so the new one is taken as
	 * far on. Else a jump of 4 bars landed short by the output's latency
	 * and 50 ms, off the beat -- heard as a skip (the holder, 2026-11-13:
	 * "the jump 4 bars isn't transparent"). */
	if (moving) time += snurra_us_to_frames(at - now, m_engine->rate());
	m_following.clear();   /* every lane starts afresh: no train is mid-way */
	for (int row : rows()) {
		int64_t frame = 0;
		int64_t wait = 0;
		snurra_tile *chosen = lane_at(row, time, frame, &wait);
		for (snurra_tile *tile : lane(row)) {
			if (tile == chosen) tile->play_from(frame, at + snurra_frames_to_us(wait, m_engine->rate()));
			else if (tile->playing()) tile->set_playing(false);
		}
	}
}

/*
 * While a lane or a train's later tile is dragged along the timeline, the
 * timeline keeps the scale it had as the drag began: laid out as much
 * wider or narrower as it grew or shrank, its right end past the window's
 * edge till the release widens the window. Fitted to the window
 * throughout, as until 2026-12-24, a train's head dragged later made the
 * timeline longer and every tile narrower as it went: the head kept with
 * the pointer at half its pace and the train's next tile, its time the
 * same, crept along at a quarter, narrowing (the evaluation of that day:
 * "the next tile jumps").
 */
void snurra_node::hold_scale() {
	if (m_shift_row < 0 || m_shift_laid <= 0 || m_shift_frames <= 0 || m_timeline_frames <= 0) return;
	const int held = int(std::lround(double(m_shift_laid) * double(m_timeline_frames) / double(m_shift_frames)));
	if (held == m_lanes->held) return;
	qCDebug(node_log, "a lane dragged: the timeline laid %d px wide, its scale as the drag began (%d px for %lld frames)", held, m_shift_laid,
	        (long long)m_shift_frames);
	m_lanes->held = held;
	m_lanes->invalidate();
}

/* Let go: the timeline by the window's room again, the window widened
 * to what it was laid out at (widen_for_timeline), so the release moves
 * nothing -- fitted to its least tile's scale instead, every tile moved by
 * a few pixels as it was let go. */
void snurra_node::release_scale() {
	m_shift_laid = 0;
	m_shift_frames = 0;
	if (m_lanes->held == 0) return;
	qCDebug(node_log, "the drag let go: the timeline laid out by the window again, %d px held", m_lanes->held);
	m_shift_let_go = m_lanes->held;
	m_lanes->held = 0;
	m_lanes->invalidate();
}

/*
 * A lane moved along the timeline (project.md sec 3b): the waveform of any
 * of its tiles dragged with Ctrl, the lane's begin following the pointer
 * -- never before the timeline's start -- and said on its first tile. The
 * begin snaps so the lane's first beat falls on a beat of another lane
 * playing there (snapped_begin); Shift held, it goes where it is put.
 * Released while the group plays, the group is started again where it
 * was, so the moved lane is heard where it now is.
 */
void snurra_node::shift_lane(snurra_tile *tile, double pixels, bool done, bool snap) {
	const QList<snurra_tile *> tiles = lane(tile->row());
	if (tiles.isEmpty()) return;
	/* `snap` is Shift not held: with snapping chosen off, Shift held is
	 * what snaps, for that drag. */
	snap = m_snap == snap;
	/* The pixels as the timeline's time, at its scale when the drag began
	 * -- the tile's width over the time it spans there -- so the lane and
	 * the pointer keep together as it is laid out again under it. */
	const bool begun = m_shift_row != tile->row() && m_shift_tile != tile;
	if (begun) {
		m_shift_laid = m_lanes->laid_width(m_lanes->room);
		m_shift_frames = m_timeline_frames;
	}
	if (begun || m_shift_per_frame <= 0) {
		const int i = int(tiles.indexOf(tile));
		const int64_t from = lane_start(tile);
		const int64_t to = i + 1 < tiles.size() ? lane_start(tiles.at(i + 1)) : from + timeline_length(tile);
		m_shift_per_frame = double(std::max(1, tile->width())) / double(std::max<int64_t>(1, to - from));
	}
	const qint64 delta_us = qint64(snurra_frames_to_us(std::llround(pixels / m_shift_per_frame), m_engine->rate()));
	/* A train's later tile: where it comes in, along the one before it --
	 * later, a shorter crossing; earlier, a longer -- its first beat on a
	 * beat of the one before (the holder, 2026-11-18: "they need to snap
	 * to beats when connecting"), Shift held where it is put. */
	const int at = int(tiles.indexOf(tile));
	if (at > 0) {
		snurra_tile *before = tiles.at(at - 1);
		if (m_shift_tile != tile) {
			m_shift_tile = tile;
			m_shift_row = tile->row();
			m_shift_from_overlap = overlap(before, tile);
		}
		const int64_t length = timeline_length(before), next_length = timeline_length(tile);
		int64_t chosen = m_shift_from_overlap - snurra_us_to_frames(delta_us, m_engine->rate());
		if (snap) {
			const snurra_beat_grid grid = before->beats(), next_grid = tile->beats();
			chosen = snurra_overlap_on_beat(chosen, length, next_length, before->deck()->tempo(), tile->deck()->tempo(), &grid,
			                                &next_grid, snap_beats());
		}
		chosen = snurra_train_overlap(length, next_length, m_engine->rate(), 1, 1, nullptr, nullptr, std::max<int64_t>(0, chosen));
		tile->set_overlap_us(qint64(snurra_frames_to_us(chosen, m_engine->rate())));
		cross_again(tile->row());
		if (!done) return;
		m_shift_tile = nullptr;
		m_shift_row = -1;
		m_shift_per_frame = 0;
		release_scale();
		edited("a track's crossing");
		snurra_tile *clock = nullptr;
		for (snurra_tile *other : m_tiles)
			if (other->playing() && (!clock || clock == tile)) clock = other;
		if (clock) start_group_at(group_time(clock), true);
		return;
	}
	if (m_shift_row != tile->row()) {
		m_shift_row = tile->row();
		m_shift_from_us = tiles.first()->lane_start_us();
	}
	int64_t begin = std::max<int64_t>(0, snurra_us_to_frames(m_shift_from_us + delta_us, m_engine->rate()));
	if (snap) begin = snapped_begin(tile->row(), begin);
	tiles.first()->set_lane_start_us(qint64(snurra_frames_to_us(begin, m_engine->rate())));
	cross_again(tile->row());
	if (!done) return;
	m_shift_row = -1;
	m_shift_per_frame = 0;
	release_scale();
	edited("a lane's begin");
	/* The time now, from a tile sounding in another lane if one is: the
	 * moved lane's own tiles no longer say it. */
	snurra_tile *clock = nullptr;
	for (snurra_tile *other : m_tiles)
		if (other->playing() && (!clock || clock->row() == tile->row())) clock = other;
	if (clock) start_group_at(group_time(clock), true);
}

/*
 * A crossfade between lanes (the holder, 2026-12-23: "No way to do
 * envelopes and crossfades"): a track's fade in pulled where another lane
 * sounds -- the first such, in row order -- fades that one out over the
 * same stretch of the timeline, equal power, and holds it silent after; a
 * fade in taken away gives it back its level from there. Its track's time
 * is its own: the stretch at its tempo.
 */
void snurra_node::cross_fade(snurra_tile *tile, bool in, qint64 length_us, bool done) {
	Q_UNUSED(done);
	if (!in) return;
	const int64_t begin = lane_start(tile);
	/* The lane it crossed before, given its level back from there: a fade
	 * moved or a lane moved crosses again where it now is (the evaluation
	 * of 2026-12-23: a lane Ctrl-dragged left the other faded where it
	 * had been, a gap in the mix). */
	/* Its other half's own length, where its handle was pulled: kept while
	 * it crosses the same track. */
	QPointer<snurra_tile> crossed_before;
	qint64 out_before = -1;
	if (const auto crossed = m_crossed.constFind(tile); crossed != m_crossed.cend()) {
		crossed_before = crossed->theirs;
		out_before = crossed->out_us;
		if (snurra_tile *was = crossed->theirs) {
			QList<QPair<qint64, float>> back;
			for (const auto &point : was->envelope())
				if (point.first < crossed->from_us) back << point;
			was->set_envelope(back);
		}
		m_crossed.remove(tile);
	}
	if (length_us <= 0) {
		show_cross_ends();
		return;
	}
	/* The one it crosses: the nearest lane above that sounds where it comes
	 * in, else the nearest below -- not the top lane, which a fade on the
	 * fifth took twenty seconds of. */
	snurra_tile *theirs = nullptr;
	qint64 from_us = 0;
	QList<int> order = rows();
	std::stable_sort(order.begin(), order.end(), [row = tile->row()](int a, int b) {
		const int da = a < row ? row - a : 1000 + a - row, db = b < row ? row - b : 1000 + b - row;
		return da < db;
	});
	for (int other : order) {
		if (other == tile->row()) continue;
		int64_t frame = 0, wait = 0;
		snurra_tile *found = lane_at(other, begin, frame, &wait);
		if (!found || wait > 0 || found == tile) continue;
		theirs = found;
		from_us = qint64(snurra_frames_to_us(frame, m_engine->rate()));
		break;
	}
	if (!theirs) {
		show_cross_ends();
		return;
	}
	const double follows = double(length_us) / std::max(0.01, double(tile->deck()->tempo())) * std::max(0.01, double(theirs->deck()->tempo()));
	const qint64 out_us = crossed_before == theirs ? out_before : -1;
	if (crossed_before && crossed_before != theirs && out_before >= 0)
		qCDebug(node_log, "the crossing moved to another track: its other half follows the fade in again");
	const double stretch = out_us >= 0 ? double(out_us) : follows;
	QList<QPair<qint64, float>> envelope;
	for (const auto &point : theirs->envelope())
		if (point.first < from_us) envelope << point;
	constexpr int STEPS = 4;
	for (int k = 0; k <= STEPS; ++k) {
		const double t = double(k) / STEPS;
		envelope << qMakePair(from_us + qint64(t * stretch), float(std::cos(M_PI / 2 * t)));
	}
	m_crossed.insert(tile, crossing_t{ theirs, from_us, out_us });
	theirs->set_envelope(envelope);
	show_cross_ends();
	qCDebug(node_log, "%s fades in over %.2f s; %s out with it from %.2f s over %.2f s%s", qPrintable(QFileInfo(tile->state().source).fileName()),
	        double(length_us) / 1e6, qPrintable(QFileInfo(theirs->state().source).fileName()), double(from_us) / 1e6, stretch / 1e6,
	        out_us >= 0 ? ", its own length" : "");
}

/*
 * The crossfade's other half by a handle of its own (the register of
 * 2026-12-27; "Not yet" until then: it followed the fade in): the track
 * crossed falls from where the fade in begins to where its handle is let
 * go -- longer, a long blend out under a short cut in, or shorter -- as
 * rekordbox's and every mixer's two faders are each a hand's. No shorter
 * than 10 ms, nor past the track's end. The fade in moved keeps it, while
 * it crosses the same track; crossing another, it follows the fade in
 * again.
 */
void snurra_node::cross_out(snurra_tile *theirs, qint64 end_us, bool done) {
	snurra_tile *fading = nullptr;
	for (auto it = m_crossed.begin(); it != m_crossed.end(); ++it)
		if (it->theirs == theirs) {
			fading = it.key();
			const qint64 most = theirs->state().duration_us > 0 ? theirs->state().duration_us - it->from_us : end_us - it->from_us;
			it->out_us = std::clamp<qint64>(end_us - it->from_us, 10000, std::max<qint64>(10000, most));
			break;
		}
	if (!fading) {
		qCDebug(node_log, "a crossfade's other half pulled on a track nothing crosses now: left");
		return;
	}
	cross_fade(fading, true, fading->fade_in_us(), done);
	if (!done) return;
	qCInfo(node_log, "%s falls over %.2f s under %s's fade in", qPrintable(QFileInfo(theirs->state().source).fileName()),
	       double(m_crossed.value(fading).out_us) / 1e6, qPrintable(QFileInfo(fading->state().source).fileName()));
	edited("a crossfade's other half");
}

void snurra_node::show_cross_ends() {
	QHash<snurra_tile *, qint64> ends;
	for (auto it = m_crossed.cbegin(); it != m_crossed.cend(); ++it) {
		if (!it->theirs) continue;
		const QList<QPair<qint64, float>> envelope = it->theirs->envelope();
		/* Where its fall reaches silence: the envelope's last point. */
		if (!envelope.isEmpty()) ends.insert(it->theirs.data(), envelope.last().first);
	}
	for (snurra_tile *tile : m_tiles) tile->set_cross_end(ends.value(tile, -1));
}

/* A lane moved: each crossfade its tracks made laid again where it now
 * comes in. */
void snurra_node::cross_again(int row) {
	for (snurra_tile *tile : lane(row))
		if (m_crossed.contains(tile)) cross_fade(tile, true, tile->fade_in_us(), true);
}

/*
 * Where lane `row` begins if it is to come in on the beat: its first
 * tile's first beat, at its tempo and offset, moved onto the nearest beat
 * of the tile another lane plays at that moment -- the first such lane
 * with a beat. By less than half a beat; never before the timeline's
 * start. Unchanged where either has no beat.
 */
/* The tempo `grid` plays at to keep `leader`'s beat: its double or half
 * where nearer, as a deck's sync has it. */
double snurra_node::tempo_matching(const snurra_beat_grid &grid, const snurra_tile *leader) {
	if (!leader || !grid.valid() || !leader->beats().valid()) return 1;
	double tempo = leader->beats().bpm() * double(leader->tempo()) / grid.bpm();
	for (double octave : { 2.0, 0.5 })
		if (std::abs(std::log2(tempo * octave)) < std::abs(std::log2(tempo))) tempo *= octave;
	return tempo;
}

/* This window's tracks, as an offer would give them, to `peer`, with the
 * pointer where it is: a preview of the join (preview_join), at most every
 * 30 ms, its waveform the first time. */
void snurra_node::send_preview(const QString &peer, const QPoint &global, int index) {
	const qint64 now = snurra_clock_us();
	if (peer == m_preview_peer && m_preview_socket && now - m_preview_sent_us < 30000) return;
	bool first = false;
	if (peer != m_preview_peer || !m_preview_socket) {
		end_preview();
		m_preview_socket = new QLocalSocket(this);
		watch(m_preview_socket);   /* its answers: the player's frame as it grows */
		connect(m_preview_socket, &QLocalSocket::errorOccurred, m_preview_socket, &QObject::deleteLater);
		m_preview_socket->connectToServer(peer);
		m_preview_peer = peer;
		first = true;
	}
	snurra_wire::message m;
	m.type = snurra_wire::PREVIEW;
	m.path = m_path;
	m.frame = QRect(global, QSize(1, 1));
	const QList<snurra_tile *> given = index >= 0 && index < m_tiles.size() ? QList<snurra_tile *>{ m_tiles.at(index) } : m_tiles;
	for (snurra_tile *tile : given) m.states << tile->state();
	if (first && !given.isEmpty())
		if (QWidget *wave = given.first()->findChild<QWidget *>(QStringLiteral("snurra-waveform"))) {
			QBuffer png(&m.image);
			png.open(QIODevice::WriteOnly);
			wave->grab().save(&png, "PNG");
		}
	m_preview_sent_us = now;
	QLocalSocket *socket = m_preview_socket;
	if (socket->state() == QLocalSocket::ConnectedState) send(socket, m);
	else connect(socket, &QLocalSocket::connected, this, [this, socket, m] { send(socket, m); }, Qt::SingleShotConnection);
	/* Said again while the hand holds still: the player gives a preview
	 * up a second and a half after its last word, as from a window gone,
	 * and a pointer held over it to look lost it (2026-12-23). */
	m_preview_last = m;
	m_preview_last.image.clear();
	if (!m_preview_again) {
		m_preview_again = new QTimer(this);
		m_preview_again->setInterval(500);
		connect(m_preview_again, &QTimer::timeout, this, [this] {
			if (m_preview_socket && m_preview_socket->state() == QLocalSocket::ConnectedState) send(m_preview_socket, m_preview_last);
		});
	}
	m_preview_again->start();
}

/*
 * This window over a player that shows where it would land: out of the
 * way of that, its outline alone -- a shape, which X11 has without a
 * compositor, where a faint window needs one -- still the one the pointer
 * drags; whole again when it leaves or is let go.
 */
void snurra_node::stand_aside(bool aside) {
	if (aside == m_standing_aside) return;
	m_standing_aside = aside;
	if (aside) {
		const QRect all = rect();
		setMask(QRegion(all) - QRegion(all.adjusted(3, 3, -3, -3)));
		setWindowOpacity(0.35);
		return;
	}
	setWindowOpacity(1);
	clearMask();
	reshape();
}

/* The preview's end, said to the one shown it. */
void snurra_node::end_preview(bool tell) {
	if (m_preview_again) m_preview_again->stop();
	if (m_preview_socket && tell) {
		snurra_wire::message m;
		m.type = snurra_wire::PREVIEW;
		m.path = m_path;
		send(m_preview_socket, m);
	}
	if (m_preview_socket) m_preview_socket->disconnectFromServer();
	m_preview_socket = nullptr;
	m_preview_peer.clear();
}

/*
 * A window dragged over this one, before it is let go (the holder,
 * 2026-12-23: "the initial view before dropping the other process should
 * show where the waveform is going to end up and exactly what it would
 * look like. So almost nothing changes after it is dropped"): its first
 * track where its lane would come in -- below every lane, at the time the
 * pointer is over (take), at the tempo and on the beat of the lane it
 * comes in on (snap_when_beats_known), as long as it lasts there -- its
 * waveform as the giver draws it, and the window grown by the lane it
 * would add. Gone with an empty frame, or a second and a half without
 * word.
 */
void snurra_node::preview_join(const snurra_wire::message &m) {
	/* Its waveform as its giver draws it, kept for that giver. */
	if (m.path != m_preview_from) {
		m_preview_picture = QPixmap();
		m_preview_from = m.path;
	}
	if (!m.image.isEmpty()) m_preview_picture.loadFromData(m.image, "PNG");
	/* The first of its first lane: a train's later track, carried alone,
	 * is its column still (place_tiles numbers them across all). */
	const snurra_tile_state *head = nullptr;
	for (const snurra_tile_state &state : m.states)
		if (!head || state.row < head->row || (state.row == head->row && state.column < head->column)) head = &state;
	if (!m.frame.isValid() || !head || m_tiles.isEmpty() || follows_decks() || head->duration_us <= 0) {
		hide_preview(true);
		return;
	}
	if (!m_preview) {
		m_preview = new QLabel(this);
		m_preview->setObjectName(QStringLiteral("snurra-join-preview"));
		m_preview->setAttribute(Qt::WA_TransparentForMouseEvents);
		m_preview->setStyleSheet(QStringLiteral("border: 2px solid palette(highlight); background: palette(alternate-base);"));
		m_preview->setAlignment(Qt::AlignCenter);
		m_preview->setScaledContents(true);
		m_preview->setMinimumWidth(1);
		m_preview->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
		m_preview_ends = new QTimer(this);
		m_preview_ends->setSingleShot(true);
		connect(m_preview_ends, &QTimer::timeout, this, [this] { hide_preview(true); });
	}
	/* No picture -- a file from a file manager -- its name. */
	if (!m_preview_picture.isNull()) {
		m_preview->setPixmap(m_preview_picture);
	} else {
		m_preview->setPixmap(QPixmap());
		m_preview->setText(QFileInfo(head->source).completeBaseName());
	}
	m_preview->setFixedHeight(m_tiles.first()->height());
	/* Where it would land at the window as it stands; then the window
	 * laid out with it as it will be -- wider or narrower, the timeline
	 * at another scale -- and the pointer over another time there: again,
	 * until it stands still. */
	for (int round = 0; round < 4; ++round) {
		const QPoint at = mapFromGlobal(m.frame.topLeft());
		/* A track playing keeps its lane where it was, as it comes (take). */
		int64_t begin = 0;
		if (!head->playing) begin = time_at_pointer(at);
		begin += snurra_us_to_frames(head->lane_start_us, m_engine->rate());
		double tempo = head->tempo > 0 ? head->tempo : 1;
		snurra_beat_grid grid;
		if (!head->playing && snurra_cached_beats(head->source, head->audio_track, m_engine->rate(), grid) && grid.valid()) {
			if (head->tempo == 1.0f) tempo = tempo_matching(grid, beat_under(-1, begin));
			if (m_snap) begin = snapped_to_beats(grid, tempo, double(snurra_us_to_frames(head->offset_us, m_engine->rate())), -1, begin);
		}
		const int64_t to = begin + std::max<int64_t>(1, int64_t(double(snurra_us_to_frames(head->duration_us, m_engine->rate())) / tempo));
		if (begin == m_phantom_from && to == m_phantom_to && m_preview->isVisible()) break;
		m_phantom_from = begin;
		m_phantom_to = to;
		qCDebug(node_log, "%s would come in at %.2f s, at %.4f", qPrintable(QFileInfo(head->source).fileName()),
		        double(snurra_frames_to_us(begin, m_engine->rate())) / 1e6, tempo);
		place_tiles();
		layout()->activate();
	}
	m_shown_from = m.path;
	m_shown_at = m_phantom_from;
	m_preview->raise();
	m_preview_ends->start(1500);
}

/* The preview gone, the window laid out without it again -- unless the
 * lane it showed has come, which lays it out itself. */
void snurra_node::hide_preview(bool lay_out) {
	if (m_preview_ends) m_preview_ends->stop();
	const bool was = m_phantom_to > m_phantom_from;
	m_phantom_from = m_phantom_to = 0;
	/* Given up, it says where nothing will come; taken (an offer, a
	 * drop), where its giver's tracks do. */
	if (lay_out) m_shown_from.clear();
	if (!m_preview) return;
	m_grid->removeWidget(m_preview);
	m_preview->hide();
	if (was && lay_out) {
		m_may_narrow = true;   /* as it was before the preview grew it */
		place_tiles();
	}
}

/* The tile another lane sounds at `at` on the timeline, with beats: the
 * first such lane, in row order; none where none does. */
snurra_tile *snurra_node::beat_under(int row, int64_t at) const {
	for (int other : rows()) {
		if (other == row) continue;
		int64_t frame = 0, wait = 0;
		snurra_tile *theirs = lane_at(other, at, frame, &wait);
		if (theirs && wait <= 0 && theirs->beats().valid()) return theirs;
	}
	return nullptr;
}

int64_t snurra_node::snapped_begin(int row, int64_t begin) const {
	const QList<snurra_tile *> tiles = lane(row);
	if (tiles.isEmpty()) return begin;
	snurra_tile *mine = tiles.first();
	return snapped_to_beats(mine->beats(), mine->deck()->tempo(), double(snurra_us_to_frames(mine->offset_us(), m_engine->rate())), row, begin);
}

/* The same for a track with `grid`, played at `tempo` and `offset` frames
 * on, in lane `row` (-1: none yet, every lane another's). */
int64_t snurra_node::snapped_to_beats(const snurra_beat_grid &grid, double tempo, double offset, int row, int64_t begin) const {
	if (!grid.valid() || tempo <= 0) return begin;
	const double beat = double(begin) + (grid.first - offset) / tempo;   /* the first beat, on the timeline */
	for (int other : rows()) {
		if (other == row) continue;
		int64_t frame = 0;
		int64_t wait = 0;
		snurra_tile *theirs = lane_at(other, int64_t(beat), frame, &wait);
		if (!theirs || wait > 0 || !theirs->beats().valid()) continue;
		const snurra_beat_grid their = theirs->beats();
		const double their_tempo = theirs->deck()->tempo();
		const double their_offset = double(snurra_us_to_frames(theirs->offset_us(), m_engine->rate()));
		/* Their beats on the timeline: lane_start + (track frame - offset) / tempo. */
		const double origin = double(lane_start(theirs)) + (their.first - their_offset) / their_tempo;
		/* The grid chosen, its lines from their first beat on -- a bar's
		 * from their first downbeat, as the ruler counts bar 1. */
		const double period = their.period / their_tempo * snap_beats();
		const double nearest = origin + std::round((beat - origin) / period) * period;
		double snapped = double(begin) + (nearest - beat);
		while (snapped < 0) snapped += period;
		return std::llround(snapped);
	}
	return begin;
}

/* The group's time where `tile` is now: its place in its lane, less how
 * far a nudge put its track ahead of the lane. */
int64_t snurra_node::time_of(snurra_tile *tile) const {
	return timeline().time_of(int(ordered().indexOf(tile)), tile->frame_now());
}

/*
 * A nudge (project.md sec 4): this tile's track moved by `delta_us` against
 * its lane's time and every other lane, and remembered as its offset, so a
 * group play or seek keeps the lanes as lined up by ear. Playing, it is a
 * bend, a turntable's: the track a tenth faster or slower until it has
 * moved, with no gap -- a seek, as it first was, left a silence the length
 * of the output's latency at every press.
 */
void snurra_node::nudge_lane(snurra_tile *tile, qint64 delta_us) {
	tile->set_offset_us(tile->offset_us() + delta_us);
	const int64_t frame = std::max<int64_t>(0, tile->frame_now() + snurra_us_to_frames(delta_us, m_engine->rate()));
	if (tile->playing()) tile->deck()->bend(snurra_us_to_frames(delta_us, m_engine->rate()));
	else tile->hold_at(frame);
}

bool snurra_node::sync(snurra_tile *tile) {
	const snurra_beat_grid mine = tile->beats();
	if (!mine.valid()) return false;
	snurra_tile *leader = nullptr;
	for (snurra_tile *other : m_tiles)
		if (other != tile && other->playing() && other->beats().valid()) {
			leader = other;
			break;
		}
	if (!leader) return false;
	/* The phase bent out as a nudge, kept as the lane's offset too. */
	const snurra_tile::sync_t kind = snurra_tile::chosen_sync();
	const qint64 delta_us = tile->match_beat_of(leader, kind != snurra_tile::sync_place);
	if (delta_us != 0 && kind != snurra_tile::sync_tempo) nudge_lane(tile, delta_us);
	return true;
}

bool snurra_node::sync_key(snurra_tile *tile) {
	for (snurra_tile *other : m_tiles)
		if (other != tile && other->playing() && other->key_heard() >= 0) return tile->match_key_of(other);
	return false;
}

void snurra_node::leave_if_empty() {
	/* Emptied by the hand, or by the decks folding: nothing more to
	 * follow, so the engine's idle may end it. */
	if (m_tiles.isEmpty() && follows_decks()) {
		m_follow_timer->stop();
		m_follow.clear();
	}
	/* Not while a given tile's fade is still to be heard. */
	if (!m_tiles.isEmpty() || !m_giving.isEmpty() || !m_adopt_token.isEmpty() || m_engine->busy()) return;
	hide();
	if (m_stays_open) return;
	/* After the event loop has written what is queued: a COMMIT must
	 * reach the taker before this process goes. */
	QTimer::singleShot(0, this, [] { QCoreApplication::quit(); });
}

/* ---- giving ------------------------------------------------------------ */

void snurra_node::offer(QLocalSocket *socket, const QString &token,
                        const QList<snurra_tile *> &tiles, int deck, const QPoint &at) {
	snurra_wire::message m;
	m.type = snurra_wire::OFFER;
	m.token = token;
	m.path = m_path;   /* whose: where its preview stood, it comes */
	m.deck = deck;
	if (!at.isNull()) m.frame = QRect(at, QSize(1, 1));
	pending_give give;
	give.socket = socket;
	for (snurra_tile *tile : tiles) {
		m.states << tile->state();
		give.tiles << tile;
	}
	/* The set's markers that go with it (sec 3b, "Markers"): every one with
	 * the whole window, the set itself moving; with one track, those over
	 * its stretch of the timeline, as copies -- the places in its music --
	 * the rest staying with the set it leaves. From its start, which the
	 * taker puts where the track lands. Not to the decks, which keep none. */
	if (deck < 0 && !m_markers.isEmpty() && !tiles.isEmpty()) {
		const bool whole = tiles.size() == m_tiles.size();
		const int rate = m_engine->rate();
		int64_t from = INT64_MAX, to = INT64_MIN;
		for (snurra_tile *tile : tiles) {
			from = std::min(from, lane_start(tile));
			to = std::max(to, lane_start(tile) + timeline_length(tile));
		}
		const qint64 from_us = qint64(snurra_frames_to_us(from, rate)), to_us = qint64(snurra_frames_to_us(to, rate));
		for (const marker_t &one : m_markers)
			if (whole || (one.at_us >= from_us && one.at_us <= to_us)) m.markers << qMakePair(one.at_us - from_us, one.name);
		qCDebug(node_log, "%lld of the set's %lld markers go with %s, from %.3f s", (long long)m.markers.size(), (long long)m_markers.size(),
		        whole ? "the whole set" : "the track", double(from_us) / 1e6);
	}
	give.expiry = new QTimer(this);
	give.expiry->setSingleShot(true);
	connect(give.expiry, &QTimer::timeout, this, [this, token] { abort_give(token); });
	give.expiry->start(READY_WAIT_MS);
	m_giving.insert(token, give);
	send(socket, m);
}

void snurra_node::merge_into(const QString &peer, int index, int deck, const QPoint &at) {
	/* A window following the decks' player holds no tracks of its own to
	 * give: the decks hold them (follow). */
	if (follows_decks()) return;
	if (m_tiles.isEmpty() || index >= m_tiles.size()) return;
	QLocalSocket *socket = new QLocalSocket(this);
	watch(socket);
	const QString token = new_token();
	const QList<snurra_tile *> tiles = index < 0 ? m_tiles : QList<snurra_tile *>{ m_tiles.at(index) };
	connect(socket, &QLocalSocket::connected, this, [this, socket, token, tiles, deck, at] {
		offer(socket, token, tiles, deck, at);
	});
	connect(socket, &QLocalSocket::errorOccurred, this, [socket] { socket->deleteLater(); });
	socket->connectToServer(peer);
}

void snurra_node::complete_give(QLocalSocket *socket, const snurra_wire::message &ready) {
	const auto it = m_giving.find(ready.token);
	if (it == m_giving.end()) return;
	const pending_give give = it.value();
	m_giving.erase(it);
	if (give.expiry) give.expiry->deleteLater();

	/*
	 * The taker is playing, silently, in step. The crossfade starts at the
	 * later of when it can fade in and when this side can still change
	 * what it plays -- what is rendered now is heard a latency from now --
	 * with slack for the COMMIT to arrive first. The tiles leave the window
	 * at once; their decks sound on through the fade, and then retire.
	 */
	const qint64 period_us = qint64(m_engine->period()) * 1000000 / m_engine->rate();
	const qint64 start = qMax(ready.time, snurra_clock_us() + m_engine->latency_us() + period_us + COMMIT_MARGIN_US);
	for (const QPointer<snurra_tile> &tile : give.tiles) {
		if (!tile) continue;
		if (tile->playing()) {
			tile->deck()->fade(start, CROSSFADE_US, tile->deck()->fade_at(start), 0);
			m_engine->retire(tile->deck(), start + CROSSFADE_US + period_us);
		} else {
			m_engine->retire(tile->deck());
		}
		drop_tile(tile);
	}
	snurra_wire::message commit;
	commit.type = snurra_wire::COMMIT;
	commit.token = ready.token;
	commit.time = start;
	commit.fade = CROSSFADE_US;
	send(socket, commit);
	if (socket) socket->flush();
	/* The whole player given to the decks (open_decks): this window stays,
	 * following it there, and goes to the background -- the way back to
	 * the player view, which closing it lost (the holder, 2026-11-25: "No
	 * idea how to get back to player view, maybe we should not close it
	 * down when decks are opened? only leave it in the background?"). The
	 * decks' "player" brings it forward. */
	if (ready.token == m_decks_token && !ready.path.isEmpty()) {
		m_decks_token.clear();
		follow(ready.path);
		showMinimized();
		return;
	}
	if (ready.token == m_decks_token) m_decks_token.clear();
	leave_if_empty();
}

void snurra_node::abort_give(const QString &token) {
	const auto it = m_giving.find(token);
	if (it == m_giving.end()) return;
	const pending_give give = it.value();
	m_giving.erase(it);
	if (give.expiry) give.expiry->deleteLater();
	snurra_wire::message abort;
	abort.type = snurra_wire::ABORT;
	abort.token = token;
	send(give.socket, abort);
	/* Nothing else: the tiles never stopped. */
}

void snurra_node::release(int index, const QPoint &at) {
	/* A window following the decks' player holds no tracks of its own to
	 * give: the decks hold them (follow). */
	if (follows_decks()) return;
	if (index < 0 || index >= m_tiles.size() || m_tiles.size() < 2) return;
	/*
	 * A new process takes the tile: it starts, connects back and asks for
	 * it by the token (ADOPT); the tile plays on here until it says READY.
	 * Starting a process takes a moment, which is why the wait is longer.
	 */
	const QString token = new_token();
	pending_give placeholder;
	placeholder.tiles << m_tiles.at(index);
	placeholder.expiry = new QTimer(this);
	placeholder.expiry->setSingleShot(true);
	connect(placeholder.expiry, &QTimer::timeout, this, [this, token] { abort_give(token); });
	placeholder.expiry->start(ADOPT_WAIT_MS);
	m_giving.insert(token, placeholder);
	QProcess::startDetached(QCoreApplication::applicationFilePath(),
	                        { QStringLiteral("--adopt"), m_path, QStringLiteral("--token"), token,
	                          QStringLiteral("--index"), QString::number(index),
	                          QStringLiteral("--at"), QStringLiteral("%1,%2").arg(at.x()).arg(at.y()) });
}

/*
 * The way from a window to the decks (the holder, 2026-11-21: "I don't
 * know how to switch to deck mode"): as a tile pulled out, a new process
 * -- the deck view -- connects back and asks for the player by the token
 * (ADOPT), here every tile, onto its deck A; the player plays on here
 * until it says READY, so the switch is heard as nothing. The deck view
 * unfolds what it took across its decks.
 */
/*
 * The master in the player (the holder, 2026-11-25: "The master section
 * is mainly for the decks ... But the player should extend its tiles with
 * different stuff downwards. And/or have them separate into windows."):
 * a drawer under the window's one control panel, its width, opened and
 * closed from the bar -- and, by its own button, a window of its own
 * instead, which closed puts it back as the drawer.
 */
/* Nothing of the window to see -- minimized, not exposed, or behind the
 * decks it follows: its tiles draw nothing and pull no pictures, their
 * clocks and logic going on, so they are right the moment they are seen. */
void snurra_node::update_quiet() {
	const bool hidden = (windowState() & Qt::WindowMinimized) || !isVisible()
	                    || (windowHandle() && !windowHandle()->isExposed()) || m_behind_decks;
	if (hidden == m_quiet) return;
	m_quiet = hidden;
	for (snurra_tile *tile : m_tiles) tile->set_quiet(hidden);
}

void snurra_node::changeEvent(QEvent *event) {
	QWidget::changeEvent(event);
	if (event->type() == QEvent::WindowStateChange) update_quiet();
}

/*
 * The window takes the keys (keyPressEvent), so nothing in `drawer` takes
 * focus from a click, as nothing in a tile does: a master knob clicked
 * kept the arrows and the page keys, and turned where they should have
 * sought. Tab reaches each (snurra_tab_only).
 */
void snurra_node::refuse_focus(QWidget *drawer) {
	if (!drawer) return;
	snurra_tab_only(drawer);
}

void snurra_node::show_master(bool open) {
	m_master_open = open;
	if (!m_master_drawer) {
		m_master_drawer = new QWidget(this);
		m_master_drawer->setObjectName(QStringLiteral("snurra-master-drawer"));
		QVBoxLayout *rows = new QVBoxLayout(m_master_drawer);
		rows->setContentsMargins(4, 2, 4, 2);
		rows->setSpacing(2);
		QHBoxLayout *row = new QHBoxLayout;
		rows->addLayout(row);
		m_master_strip = snurra_master_strip(m_master_drawer, m_engine);
		row->addWidget(m_master_strip.box, 1);
		QToolButton *apart = new QToolButton(m_master_drawer);
		apart->setObjectName(QStringLiteral("snurra-master-apart"));
		apart->setText(tr("window"));
		apart->setCheckable(true);
		apart->setAutoRaise(true);
		apart->setAccessibleName(tr("The master in a window of its own"));
		apart->setToolTip(tr("The master in a window of its own; closed, it comes back here"));
		connect(apart, &QToolButton::toggled, this, [this](bool on) {
			m_master_apart = on;
			place_master();
		});
		row->addWidget(apart, 0, Qt::AlignTop);
#ifdef CONFIG_SNURRA_FX
		/* Effects over all it plays (the holder, 2026-11-25: "maybe
		 * compressor/limiter, FX etc also ... In the player we mess
		 * around mostly with the master section"), on the beat of the
		 * track heard most; a release effect stops the player. */
		snurra_fx_panel *effects = new snurra_fx_panel(m_master_drawer, tr("master FX"));
		effects->setObjectName(QStringLiteral("snurra-master-fx"));
		effects->bind([this](int unit) -> snurra_fx & { return m_engine->master_fx(unit); }, [this] { return m_engine->has_master_fx(); });
		effects->keep_as(QStringLiteral("effects/player"));
		effects->on_stop = [this] {
			/* As its own pause: one asked, the group with it. */
			for (snurra_tile *tile : QList<snurra_tile *>(m_tiles))
				if (tile->playing()) tile->request_playing(false);
		};
		effects->beat_seconds = [this] {
			double seconds = 0;
			int64_t at = 0;
			snurra_tile::leading_beat(m_tiles, at, seconds);
			return seconds > 0 ? seconds : 0.5;
		};
		/* Opened, the window grew to hold them; folded away, it gives
		 * the room back, as a drawer closed does (the holder, 2026-12-14:
		 * "Opening pads in player then closing it breaks the layout" --
		 * the drawer kept the pads' height, empty). */
		effects->on_pads = [this] {
			/* After a fit already asked, which reads the size the drawer
			 * had before its boxes moved. */
			QTimer::singleShot(0, this, [this] {
				if (m_master_drawer && m_master_drawer->parentWidget() == this) fit_to_drawers();
				refuse_focus(m_master_drawer);   /* the pads made since */
			});
		};
		rows->addWidget(effects);
#endif
		refuse_focus(m_master_drawer);
		QTimer *look = new QTimer(m_master_drawer);
		look->setInterval(100);
		connect(look, &QTimer::timeout, m_master_drawer, [this] {
			if (m_master_drawer->isVisible()) snurra_master_refresh(m_master_strip, m_engine);
#ifdef CONFIG_SNURRA_FX
			/* Closed too: an effect left on goes on. */
			if (!m_engine->has_master_fx()) return;
			double seconds = 0;
			int64_t at = 0;
			snurra_tile::leading_beat(m_tiles, at, seconds);
			m_engine->set_master_beat(at, seconds);
#endif
		});
		look->start();
	}
	snurra_master_refresh(m_master_strip, m_engine);
	place_master();
}

void snurra_node::place_master() {
	if (!m_master_drawer) return;
	const bool apart = m_master_open && m_master_apart;
	if (apart) {
		if (!m_master_window) {
			m_master_window = new QWidget(this, SNURRA_PANEL_WINDOW);
			m_master_window->setObjectName(QStringLiteral("snurra-master-window"));
			m_master_window->setWindowTitle(tr("Master"));
			new QVBoxLayout(m_master_window);
			m_master_window->installEventFilter(this);
			m_master_window->move(mapToGlobal(QPoint(0, height())));
		}
		if (m_master_drawer->parentWidget() != m_master_window) {
			m_under->removeWidget(m_master_drawer);
			m_master_drawer->setParent(m_master_window);
			m_master_window->layout()->addWidget(m_master_drawer);
		}
		m_master_drawer->show();
		m_master_window->show();
		m_master_window->raise();
	} else {
		if (m_master_window) m_master_window->hide();
		if (m_master_drawer->parentWidget() != this) {
			m_master_window->layout()->removeWidget(m_master_drawer);
			m_master_drawer->setParent(this);
		}
		m_master_drawer->setVisible(m_master_open);
	}
	lay_out_timeline();
	/* In the window, opened or closed: its height with it, as a tile's
	 * drawer. */
	if (!apart) fit_to_drawers();
	reshape();
}

std::vector<snurra_tile_state> snurra_node::set_states() const {
	std::vector<snurra_tile_state> states;
	for (const snurra_tile *tile : m_tiles) states.push_back(tile->state());
	return states;
}

bool snurra_node::save_set(const QString &to) {
	const std::vector<snurra_tile_state> states = set_states();
	if (states.empty()) return false;
	const QString path = !to.isEmpty() ? to : snurra_ask_set_file(this, QFileInfo(m_tiles.first()->title()).completeBaseName());
	if (path.isEmpty()) return false;
	QString why;
	snurra_set_markers named;
	for (const marker_t &one : m_markers) named << qMakePair(one.at_us, one.name);
	/* Each lane's look, from its first track, where a hand changed it. */
	snurra_set_lanes looks;
	for (int row : rows()) {
		const QList<snurra_tile *> tiles = lane(row);
		if (!tiles.isEmpty() && (tiles.first()->lane_height() > 0 || tiles.first()->lane_folded()))
			looks << snurra_set_lane{ row, tiles.first()->lane_height(), tiles.first()->lane_folded() };
	}
	if (!snurra_write_set(path, states, m_engine->master_settings(), &why, &named, &looks)) {
		snurra_say(this, QMessageBox::Warning, tr("Save the set"), tr("%1 was not written: %2").arg(path, why), QStringLiteral("snurra-set-said"));
		return false;
	}
	m_set_file = path;
	return true;
}

bool snurra_node::open_set(const QString &path, bool play, int64_t begin) {
	std::vector<snurra_tile_state> states;
	snurra_master_settings master;
	QStringList missing;
	QString why;
	snurra_set_markers named;
	snurra_set_lanes looks;
	if (!snurra_read_set(path, states, master, &missing, &why, &named, &looks)) {
		snurra_say(this, QMessageBox::Warning, tr("Open a set"), tr("%1 was not opened: %2").arg(QFileInfo(path).fileName(), why), QStringLiteral("snurra-set-said"));
		return false;
	}
	const bool joining = !m_tiles.isEmpty();
	int last_row = -1;
	for (snurra_tile *tile : m_tiles) last_row = std::max(last_row, tile->row());
	const qint64 begin_us = joining ? qint64(snurra_frames_to_us(std::max<int64_t>(0, begin), m_engine->rate())) : 0;
	setUpdatesEnabled(false);
	for (size_t i = 0; i < states.size(); ++i) {
		snurra_tile_state &state = states[i];
		state.controls = !joining && i == 0;
		if (joining) {
			state.row += last_row + 1;
			state.lane_start_us += begin_us;
		}
		add_tile(state);
	}
	/* Its lanes as high, or as folded, as they were kept: below what was
	 * here, where it joins. */
	for (const snurra_set_lane &one : looks) {
		const int row = joining ? one.row + last_row + 1 : one.row;
		const QList<snurra_tile *> tiles = lane(row);
		if (tiles.isEmpty()) {
			qCInfo(node_log, "the set's lane %d is kept %d px high%s, and has no track: left", one.row, one.height, one.folded ? ", folded" : "");
			continue;
		}
		for (snurra_tile *tile : tiles) tile->set_lane_look(one.height, one.folded);
		qCDebug(node_log, "lane %d as the set keeps it: %d px high%s", row, one.height, one.folded ? ", folded" : "");
	}
	setUpdatesEnabled(true);
	if (!looks.isEmpty()) {
		place_tiles();
		fit_to_drawers();
	}
	/* Its markers with it: where they were, or as far on as it comes in --
	 * after the tracks, whose coming forgets the steps to undo. */
	if (!joining) m_markers.clear();
	for (const auto &[at, name] : named) m_markers << marker_t{ at + begin_us, name };
	sort_markers();
	if (!named.isEmpty()) qCDebug(node_log, "the set's %lld markers with it", (long long)named.size());
	if (m_ruler) m_ruler->update();
	/* Seen whole as it comes, whatever the zoom was. */
	fit_timeline();
	if (!joining) {
		m_engine->set_master_level(master.level);
		m_engine->set_master_eq(master.eq);
		m_engine->set_limiter(master.limiter);
		m_set_file = path;
		if (play) start_group_at(0);
	}
	if (!missing.isEmpty())
		snurra_say(this, QMessageBox::Information, tr("Open a set"),
		           tr("%n of its tracks are not where they were, and are silent:", nullptr, int(missing.size())) + QLatin1Char('\n') + missing.mid(0, 12).join(QLatin1Char('\n')),
		           QStringLiteral("snurra-set-said"));
	return true;
}

void snurra_node::render_set(const QString &to) {
	const std::vector<snurra_tile_state> states = set_states();
	if (states.empty()) return;
	snurra_desk desk;
	desk.master = m_engine->master_effect();
	desk.colour = std::max(0, snurra_tile::chosen_colour());
#ifdef CONFIG_SNURRA_FOLLOWERS
	if (m_rack) desk.followers = m_rack->for_render();
#endif
	/* Each tile's knob, which its state does not keep: the filter's, or
	 * the colour's. In the timeline's order, its rows' from the left. */
	QList<const snurra_tile *> order(m_tiles.cbegin(), m_tiles.cend());
	std::stable_sort(order.begin(), order.end(), [](const snurra_tile *a, const snurra_tile *b) {
		return a->state().row != b->state().row ? a->state().row < b->state().row : a->state().column < b->state().column;
	});
	for (const snurra_tile *tile : order) {
		snurra_desk::track_t on;
		on.filter = tile->filter();
		desk.tracks.push_back(on);
	}
	snurra_render_asked(this, states, m_engine->master_settings(), m_engine->rate(),
	                    QFileInfo(m_tiles.first()->title()).completeBaseName(), desk, to);
}

#ifdef CONFIG_SNURRA_STEMS
void snurra_node::separate(snurra_tile *tile) {
	const QString path = tile->state().source;
	const QString kept = snurra_separation::kept(path);
	if (!kept.isEmpty()) {
		stems_in(tile, kept);
		return;
	}
	if (!m_separation) {
		m_separation = new snurra_separation(this);
		connect(m_separation, &snurra_separation::progress, this, [this](int percent) {
			if (m_separate_progress) m_separate_progress->setValue(percent);
		});
		connect(m_separation, &snurra_separation::finished, this, [this](const QString &made) {
			if (m_separate_progress) m_separate_progress->deleteLater();
			if (m_separating) stems_in(m_separating, made);
		});
		connect(m_separation, &snurra_separation::failed, this, [this](const QString &why) {
			if (m_separate_progress) m_separate_progress->deleteLater();
			snurra_say(this, QMessageBox::Warning, tr("Separate into stems"), why);
		});
	}
	if (!m_separation->start(path)) {
		snurra_say(this, QMessageBox::Warning, tr("Separate into stems"), m_separation->error());
		return;
	}
	m_separating = tile;
	/* Minutes on a processor, as Demucs runs without a graphics card. */
	m_separate_progress = new QProgressDialog(tr("Separating %1 into drums, bass, other and vocals").arg(tile->title()),
	                                          tr("Stop"), 0, 100, this);
	m_separate_progress->setObjectName(QStringLiteral("snurra-separate-progress"));
	m_separate_progress->setWindowTitle(tr("Separate into stems"));
	m_separate_progress->setMinimumDuration(0);
	m_separate_progress->setAutoClose(false);
	m_separate_progress->setAutoReset(false);
	connect(m_separate_progress, &QProgressDialog::canceled, this, [this] {
		m_separation->cancel();
		if (m_separate_progress) m_separate_progress->deleteLater();
	});
	m_separate_progress->setValue(0);
}

/* The tile's stems in its place: the same time in the track, tempo and
 * playing, a lane each below what is here (add_tile), the tile itself
 * then taken out. */
void snurra_node::stems_in(snurra_tile *tile, const QString &kept) {
	snurra_tile_state state = tile->state();
	state.source = kept;
	state.audio_track = -1;
	const bool current = m_current == tile;
	snurra_tile *first = add_tile(state);
	remove_tile(tile);
	if (current) m_current = first;
}
#endif

/* A track a hand faded out early, to its own end again: its crossing with
 * the next the train's own, and the ride that made it gone with it. */
void snurra_node::own_end(snurra_tile *tile) {
	const QList<snurra_tile *> tiles = lane(tile->row());
	const int at = int(tiles.indexOf(tile));
	snurra_tile *next = at >= 0 && at + 1 < tiles.size() ? tiles.at(at + 1) : nullptr;
	tile->set_envelope({});
	tile->set_end_us(-1);
	if (!next || !next->state().hand_faded) return;
	next->set_envelope({});
	next->set_hand_faded(false);
	next->set_overlap_us(-1);
}

void snurra_node::open_decks() {
	/* A window following the decks' player holds no tracks of its own to
	 * give: the decks hold them (follow). */
	if (follows_decks()) return;
	if (m_tiles.isEmpty()) {
		QProcess::startDetached(QCoreApplication::applicationFilePath(), { QStringLiteral("--dj") });
		return;
	}
	const QString token = new_token();
	pending_give placeholder;
	for (snurra_tile *tile : m_tiles) placeholder.tiles << tile;
	placeholder.expiry = new QTimer(this);
	placeholder.expiry->setSingleShot(true);
	connect(placeholder.expiry, &QTimer::timeout, this, [this, token] { abort_give(token); });
	placeholder.expiry->start(ADOPT_WAIT_MS);
	m_giving.insert(token, placeholder);
	m_decks_token = token;
	QProcess::startDetached(QCoreApplication::applicationFilePath(),
	                        { QStringLiteral("--dj"), QStringLiteral("--adopt"), m_path, QStringLiteral("--token"), token });
}

/*
 * Both views open at once (sec 3f, the holder, 2026-11-20: switched
 * between and/or combined): this window showing the player the decks at
 * `decks` play. Asked ten times a second (FOLLOW); what changed there --
 * a track's EQ, tempo or key turned on a deck, a ride, a crossing moved,
 * the tracks themselves -- shown here; the tiles silent, the decks being
 * what is heard, and in step with them, so the waveforms, the ruler and
 * the picture move as the decks play. Its play, pause and seek are the
 * decks' (PLAY, SEEK with no index).
 */
void snurra_node::follow(const QString &decks) {
	m_follow = decks;
	forget_edits("following the decks");
	m_offer_decks = false;
	m_offer_record = false;   /* silent: the decks are what is sent out */
	fit_bar();
	if (!m_follow_timer) {
		m_follow_timer = new QTimer(this);
		m_follow_timer->setInterval(100);
		connect(m_follow_timer, &QTimer::timeout, this, [this] {
			/* Half a second unanswered and nobody there: the decks are
			 * gone, and so is what this showed. Still there, they are
			 * busy -- a tune opened, a machine with much to do -- and are
			 * waited for, asked once a second: given up after the half
			 * second, the window had lost its tracks with the decks
			 * playing on (2026-12-31). */
			const bool there = m_follow_socket && m_follow_socket->state() == QLocalSocket::ConnectedState;
			if (++m_follow_misses > (there ? 200 : 5)) {
				qCInfo(node_log, "the decks followed %s for %.1f s: followed no more", there ? "have not answered" : "are gone", m_follow_misses * 0.1);
				stop_following();
				return;
			}
			if (m_follow_misses == 6) qCInfo(node_log, "the decks followed have not answered for half a second, and are there: waited for");
			if (m_follow_misses > 5 && m_follow_misses % 10 != 0) return;
			if (!m_follow_socket) {
				m_follow_socket = new QLocalSocket(this);
				watch(m_follow_socket);
				connect(m_follow_socket, &QLocalSocket::errorOccurred, m_follow_socket, &QObject::deleteLater);
				m_follow_socket->connectToServer(m_follow);
			}
			snurra_wire::message asked;
			asked.type = snurra_wire::FOLLOW;
			send(m_follow_socket, asked);
		});
	}
	m_follow_timer->start();
}

/*
 * No longer following -- the decks' player ended, or the decks gone --
 * the tracks kept: paused where they are, heard again, the window's own
 * to play, drop on and send to the decks once more.
 */
void snurra_node::stop_following() {
	if (m_follow_timer) m_follow_timer->stop();
	m_follow.clear();
	m_followed.clear();
	m_follow_base.clear();
	m_follow_held = -1;
	if (m_follow_socket) m_follow_socket->deleteLater();
	m_follow_socket = nullptr;
	for (snurra_tile *tile : m_tiles)
		if (tile->playing()) tile->set_playing(false);
	apply_lanes();   /* heard again, each lane as its strip says */
	m_offer_decks = true;
	m_offer_record = true;
	fit_bar();
	m_behind_decks = false;
	update_quiet();
	/* Emptied while following: nothing to keep. */
	if (m_tiles.isEmpty()) leave_if_empty();
}

void snurra_node::followed(const snurra_wire::message &m) {
	m_follow_misses = 0;
	/* Asked forward: the decks' "player" pressed since the last answer. */
	if (m.deck > m_raise_seen) {
		m_raise_seen = m.deck;
		setWindowState(windowState() & ~Qt::WindowMinimized);
		showNormal();
		raise();
		activateWindow();
	}
	if (m.states.isEmpty() && m_followed.isEmpty() && ++m_follow_empty <= 150) {
		/* Not yet unfolded: the player just given by open_decks() spreads
		 * across the decks once its crossfade is over. Fifteen seconds: five were too few
		 * at a load of 60. */
		return;
	}
	if (m.states.isEmpty()) {
		/* Given to a window of its own ("Into a window"): that one has it
		 * now, and this would be a second. */
		if (m.index & 4) {
			m_follow_timer->stop();
			m_follow.clear();
			close_all();
			return;
		}
		/* Ended by a tune loaded by hand, or folded onto one deck: the
		 * tracks stay here, a player of its own (the holder, 2026-12-12:
		 * "the player(s) shouldn't close when decks are loaded"). */
		stop_following();
		return;
	}
	bool same = m.states.size() == m_followed.size();
	for (qsizetype i = 0; same && i < m.states.size(); ++i)
		same = m.states.at(i).source == m_followed.at(i).source && m.states.at(i).audio_track == m_followed.at(i).audio_track;
	const QList<snurra_tile *> order = ordered();
	/* What the hand changed here since the last answer, to the decks: a
	 * track's EQ, ride, level, tempo or key, a crossing or a lane moved
	 * along. Each track as it is here, then as it was -- so the decks
	 * take only what changed here, and a deck turned there meanwhile
	 * keeps its own. Those fields are not taken back from the answer
	 * below, which the decks gave before they had them. */
	QList<bool> mine(order.size(), false);
	if (same && order.size() == m.states.size() && m_follow_base.size() == order.size()) {
		snurra_wire::message change;
		change.type = snurra_wire::CHANGE;
		bool any = false;
		for (qsizetype i = 0; i < order.size(); ++i) {
			const snurra_tile_state now = order.at(i)->state();
			mine[i] = snurra_wire::follow_changed(now, m_follow_base.at(i));
			any = any || mine[i];
			change.states << now;
		}
		if (any) {
			change.states << m_follow_base;
			send(m_follow_socket, change);
		}
	}
	if (!same || order.size() != m.states.size()) {
		/* Other tracks: the tiles made again, paused, the time below
		 * starting them. */
		for (snurra_tile *tile : QList<snurra_tile *>(m_tiles)) remove_tile(tile);
		for (snurra_tile_state state : m.states) {
			state.playing = false;
			add_tile(state);
		}
		m_follow_held = -1;
		place_tiles();
		timing_changed();
	} else {
		/* The same tracks: what was changed there, field by field. */
		bool timing = false, placed = false;
		for (qsizetype i = 0; i < order.size(); ++i) {
			if (mine.at(i)) continue;
			snurra_tile *tile = order.at(i);
			const snurra_tile_state &now = m.states.at(i), &was = m_followed.at(i);
			if (!(now.eq == was.eq)) tile->set_eq(now.eq);
			if (now.envelope != was.envelope) tile->set_envelope(now.envelope);
			for (int curve = 0; curve < SNURRA_AUTOMATIONS; ++curve)
				if (now.automation[curve] != was.automation[curve]) tile->set_automation(curve, now.automation[curve]);
			if (now.level != was.level) tile->set_level(now.level);
			if (now.key_lock != was.key_lock) tile->set_key_lock(now.key_lock);
			if (now.key_shift != was.key_shift) tile->set_key_shift(now.key_shift);
			if (now.stem_levels != was.stem_levels)
				for (int k = 0; k < now.stem_levels.size(); ++k) tile->set_stem_level(k, now.stem_levels.at(k));
			if (now.tempo != was.tempo) {
				tile->set_tempo(now.tempo);
				timing = true;
			}
			if (now.lane_start_us != was.lane_start_us) {
				tile->set_lane_start_us(now.lane_start_us);
				timing = true;
			}
			if (now.overlap_us != was.overlap_us) {
				tile->set_overlap_us(now.overlap_us);
				timing = true;
			}
			if (now.hand_faded != was.hand_faded) {
				tile->set_hand_faded(now.hand_faded);
				timing = true;
			}
			if (now.end_us != was.end_us) {
				tile->set_end_us(now.end_us);
				timing = true;
			}
			if (now.offset_us != was.offset_us) {
				tile->set_offset_us(now.from_us + now.offset_us);
				timing = true;
			}
			if (now.row != was.row || now.column != was.column) {
				tile->set_place(now.row, now.column);
				placed = timing = true;
			}
		}
		if (placed) place_tiles();
		if (timing) {
			timing_changed();
			m_follow_held = -1;
		}
	}
	m_followed = m.states;
	m_follow_base.clear();
	for (snurra_tile *tile : ordered()) m_follow_base << tile->state();
	/* Silent: the decks are what is heard. */
	for (snurra_tile *tile : m_tiles) tile->deck()->set_mix(0);

	/* Where the decks are; started again only when this has drifted from
	 * them by more than a fifth of a second -- a waveform redrawn ten
	 * times a second for nothing is not in step, it is busy. */
	const int rate = m_engine->rate();
	const bool playing = (m.index & 1) != 0;
	/* Behind the decks it follows -- they in front, wholly over it -- or
	 * minimized: nothing of it to see, so nothing drawn. */
	m_behind_decks = (m.index & 2) != 0 && m.frame.isValid() && m.frame.contains(frameGeometry());
	update_quiet();
	const qint64 now = snurra_clock_us();
	const int64_t time = snurra_us_to_frames(std::max<qint64>(0, m.time + (playing ? now - m.started : 0)), rate);
	snurra_tile *sounding = nullptr;
	for (snurra_tile *tile : m_tiles)
		if (tile->playing()) sounding = tile;
	if (playing) {
		m_follow_held = -1;
		if (!sounding || std::abs(group_time(sounding) - time) > rate / 5) start_group_at(time, true);
		return;
	}
	if (sounding) {
		m_stopped = true;
		for (snurra_tile *tile : m_tiles)
			if (tile->playing()) tile->set_playing(false);
	}
	if (m_follow_held >= 0 && std::abs(m_follow_held - time) <= rate / 50) return;
	m_follow_held = time;
	for (int row : rows()) {
		int64_t frame = 0;
		if (snurra_tile *tile = lane_at(row, time, frame)) tile->hold_at(frame);
	}
}

void snurra_node::contextMenuEvent(QContextMenuEvent *event) {
	/* Remove, a window of its own, the decks: each the decks' to do. */
	if (follows_decks()) return;
	QMenu menu(this);
	/* The track under the hand: what its own title row's close and drag
	 * did, before the window's one bar took the row (sec 3b). */
	const QPointer<snurra_tile> over = tile_at(event->pos(), false);
	if (over) {
		const QString name = fontMetrics().elidedText(over->title(), Qt::ElideMiddle, fontMetrics().averageCharWidth() * 40);
		QAction *remove = menu.addAction(tr("Remove %1").arg(name));
		remove->setObjectName(QStringLiteral("snurra-remove"));
		connect(remove, &QAction::triggered, this, [this, over] {
			if (!over) return;
			remove_tile(over);
			leave_if_empty();
		});
		if (m_tiles.size() > 1) {
			QAction *out = menu.addAction(tr("Into a window of its own"));
			out->setObjectName(QStringLiteral("snurra-pull-out"));
			const QPoint beside = frameGeometry().topRight() + QPoint(fontMetrics().height(), 0);
			connect(out, &QAction::triggered, this, [this, over, beside] {
				if (over && m_tiles.size() > 1) release(int(m_tiles.indexOf(over)), can_place_windows() ? beside : QPoint());
			});
		}
		/* Its lane's curve shown and edited: where a lone track has no
		 * strip to choose it on. */
		QMenu *curves = menu.addMenu(tr("Show and edit", "a lane's curve"));
		curves->setObjectName(QStringLiteral("snurra-curve-menu"));
		for (int which = snurra_tile::CURVE_NONE; which < SNURRA_AUTOMATIONS; ++which) {
			QAction *one = curves->addAction(snurra_lane_strip::curve_name(which));
			one->setObjectName(QStringLiteral("snurra-curve-%1").arg(which + 2));
			one->setCheckable(true);
			one->setChecked(over->curve_shown() == which);
			connect(one, &QAction::triggered, this, [this, over, which] {
				if (over) show_lane_curve(over->row(), which);
			});
		}
		curves->addSeparator();
		QAction *pencil = curves->addAction(tr("Pencil: a drag draws through many points"));
		pencil->setObjectName(QStringLiteral("snurra-curve-pencil"));
		pencil->setCheckable(true);
		pencil->setChecked(m_pencil);
		pencil->setShortcut(QKeySequence(Qt::Key_B));
		pencil->setShortcutContext(Qt::WidgetShortcut);   /* the window's key (keyPressEvent); shown here */
		connect(pencil, &QAction::triggered, this, [this](bool on) { set_pencil(on); });
		snurra_tile::add_pencil_shapes(curves, [this] { return m_pencil_shape; }, [this](int shape) { set_pencil_shape(shape); });
#ifdef CONFIG_SNURRA_STEMS
		/* A plain track's own file into its stems (sec 3e, step 2). */
		if (QFileInfo(over->state().source).isFile() && snurra_stem_names(over->state().source).isEmpty()) {
			const bool kept = !snurra_separation::kept(over->state().source).isEmpty();
			const bool can = kept || !snurra_separation::program().isEmpty();
			QAction *split = menu.addAction(can ? tr("Separate into stems") : tr("Separate into stems (needs Demucs)"));
			split->setObjectName(QStringLiteral("snurra-separate"));
			split->setEnabled(can && !(m_separation && m_separation->running()));
			connect(split, &QAction::triggered, this, [this, over] {
				if (over) separate(over);
			});
		}
#endif
#ifdef CONFIG_SNURRA_LRCLIB
		if (QFileInfo(over->state().sound_source()).isFile() && snurra_lyrics_beside(over->state().sound_source()).isEmpty()) {
			const QString track = over->state().sound_source();
			const bool had = snurra_lyrics_fetched(track);
			QAction *words = menu.addAction(had ? tr("Take away the lyrics from LRCLIB") : tr("Fetch the lyrics from LRCLIB"));
			words->setObjectName(QStringLiteral("snurra-fetch-lyrics"));
			words->setToolTip(tr("LRCLIB.net is told its artist and title"));
			connect(words, &QAction::triggered, this, [this, track, had] {
				snurra_lrclib &online = snurra_lrclib::shared();
				if (had) {
					snurra_forget_fetched(track);
					emit online.fetched(track);   /* read again */
					return;
				}
				/* Here there is no line to say it in but the words' own. */
				QObject *until = new QObject(this);
				connect(&online, &snurra_lrclib::told, until, [this, until, track](const QString &of, const QString &said) {
					if (of != track) return;
					until->deleteLater();
					if (!snurra_lyrics_fetched(track)) snurra_say(this, QMessageBox::Information, tr("Lyrics"), said, QStringLiteral("snurra-lyrics-said"));
				});
				online.fetch({ track });
			});
		}
#endif
		/* Ended where a hand faded it out on the decks: taken back here. */
		if (over->state().end_us >= 0) {
			QAction *whole = menu.addAction(tr("Play it to its own end"));
			whole->setObjectName(QStringLiteral("snurra-own-end"));
			connect(whole, &QAction::triggered, this, [this, over] {
				if (over) own_end(over);
			});
		}
		menu.addSeparator();
	}
	/* Undo, redo and the fit, which were keys alone: an editor's menu has
	 * them with their keys beside them, so a hand without a keyboard --
	 * a phone's -- can take a lane's move back too (2026-12-24). */
	if (!m_tiles.isEmpty()) {
		auto with_keys = [](const QString &said, const QKeySequence &keys) { return said + QLatin1Char('\t') + keys.toString(QKeySequence::NativeText); };
		QAction *undo = menu.addAction(with_keys(tr("Undo"), QKeySequence(Qt::CTRL | Qt::Key_Z)));
		undo->setObjectName(QStringLiteral("snurra-undo"));
		undo->setEnabled(!m_undo.isEmpty());
		connect(undo, &QAction::triggered, this, [this] { undo_step(true); });
		QAction *redo = menu.addAction(with_keys(tr("Redo"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z)));
		redo->setObjectName(QStringLiteral("snurra-redo"));
		redo->setEnabled(!m_redo.isEmpty());
		connect(redo, &QAction::triggered, this, [this] { undo_step(false); });
		if (m_lanes->zoom > 1) {
			QAction *fit = menu.addAction(with_keys(tr("Fit the timeline to the window"), QKeySequence(Qt::CTRL | Qt::Key_F)));
			fit->setObjectName(QStringLiteral("snurra-fit-timeline"));
			connect(fit, &QAction::triggered, this, &snurra_node::fit_timeline);
		}
		/* With the edits, as an arranger's Options or Edit menu has it. */
		QAction *snap = menu.addAction(tr("Snap to beats"));
		snap->setObjectName(QStringLiteral("snurra-snap"));
		snap->setToolTip(m_snap_button ? m_snap_button->toolTip() : QString());
		snap->setCheckable(true);
		snap->setChecked(m_snap);
		connect(snap, &QAction::triggered, this, [this](bool on) { set_snap(on, true); });
		QMenu *grids = menu.addMenu(tr("Snap to", "the snap's grid"));
		grids->setObjectName(QStringLiteral("snurra-snap-grid"));
		add_snap_grids(grids);
		/* The markers: at the playhead, or where the ruler was pressed. */
		const bool on_ruler = m_ruler && m_ruler->geometry().contains(event->pos());
		QMenu *marked = menu.addMenu(tr("Markers"));
		marked->setObjectName(QStringLiteral("snurra-marker-menu"));
		add_marker_menu(marked, on_ruler ? event->pos().x() : -1);
		/* The split, the range and its loop, an arranger's Edit menu's. */
		QAction *cut = menu.addAction(with_keys(over ? tr("Split this track at the playhead") : tr("Split at the playhead"), QKeySequence(Qt::CTRL | Qt::Key_E)));
		cut->setObjectName(QStringLiteral("snurra-split"));
		connect(cut, &QAction::triggered, this, [this, over] { split_at_playhead(over); });
		QAction *loop = menu.addAction(tr("Loop the range"));
		loop->setObjectName(QStringLiteral("snurra-loop"));
		loop->setToolTip(m_loop_button ? m_loop_button->toolTip() : QString());
		loop->setCheckable(true);
		loop->setChecked(m_loop);
		connect(loop, &QAction::triggered, this, [this](bool on) { set_looping(on); });
		if (has_range()) {
			QAction *clear = menu.addAction(tr("Take the range away"));
			clear->setObjectName(QStringLiteral("snurra-clear-range"));
			connect(clear, &QAction::triggered, this, [this] { set_range(-1, -1); });
		}
		menu.addSeparator();
	}
	QAction *onward = menu.addAction(tr("Play on through the folder"));
	onward->setObjectName(QStringLiteral("snurra-play-on"));
	onward->setToolTip(tr("After the last file here, the next in its folder, and then the next folder"));
	onward->setCheckable(true);
	onward->setChecked(m_play_on);
	connect(onward, &QAction::triggered, this, [this](bool on) { set_play_on(on, m_play_on_root, true); });
	/* A key of its own (D): the menu grows, and a hand at the keyboard
	 * should not count its way down to the decks. */
	QAction *decks = menu.addAction(tr("Open in the &decks"));
	decks->setObjectName(QStringLiteral("snurra-open-decks"));
	decks->setToolTip(tr("This player onto a DJ's decks, each track on its deck"));
	connect(decks, &QAction::triggered, this, &snurra_node::open_decks);
	/* After the decks, the window's first move, which its menu opens on. */
	if (!m_tiles.isEmpty()) {
		QAction *render = menu.addAction(tr("Render the set to FLAC..."));
		render->setObjectName(QStringLiteral("snurra-render"));
		render->setToolTip(tr("The whole set as it plays, into one file, faster than it plays"));
		connect(render, &QAction::triggered, this, [this] { render_set(); });
		/* To where it was last, at once; or to another place. */
		if (!m_set_file.isEmpty()) {
			QAction *save = menu.addAction(tr("Save the set %1").arg(QFileInfo(m_set_file).completeBaseName()));
			save->setObjectName(QStringLiteral("snurra-save-set"));
			connect(save, &QAction::triggered, this, [this] { save_set(m_set_file); });
		}
		QAction *save_as = menu.addAction(m_set_file.isEmpty() ? tr("Save the set...") : tr("Save the set as..."));
		save_as->setObjectName(QStringLiteral("snurra-save-set-as"));
		save_as->setToolTip(tr("Its lanes, crossings, tempos and EQs, in a file that opens as this window is; the music stays where it is"));
		connect(save_as, &QAction::triggered, this, [this] { save_set(); });
	}
#ifdef CONFIG_SNURRA_FOLLOWERS
	/* Those that play along with the lane heard most (sec 3g), as on the
	 * decks. */
	QAction *playing_along = menu.addAction(tr("Followers..."));
	playing_along->setObjectName(QStringLiteral("snurra-followers"));
	playing_along->setToolTip(tr("Basses, drums, chords, guitars and organs that play along with the track heard most, as many as you add"));
	connect(playing_along, &QAction::triggered, this, [this] {
		followers();
		snurra_show_over(m_rack_window, true);
		m_rack_window->raise();
	});
#endif
	/* Who made it (the holder, 2026-11-23: in the right-click menu, as
	 * XMMS and gmplayer put theirs -- snurra has no menu bar). And how
	 * its waveforms look (wave_style.h), as the decks' lanes offer: both
	 * the player's, which sets the one; a host's window has its own. */
	if (!about_text().isEmpty()) {
		menu.addSeparator();
		snurra_wave_style::shared().add_menus(&menu);
		snurra_add_names_menu(&menu);
		menu.addSeparator();
		QAction *about = menu.addAction(tr("About snurra"));
		about->setObjectName(QStringLiteral("snurra-about"));
		/* Rich text by name: qtkit e6a7931 shows a box's text as written
		 * unless it says otherwise, and this one is built as HTML. */
		connect(about, &QAction::triggered, this, [this] { snurra_say(this, QMessageBox::NoIcon, tr("About snurra"), about_text())->setTextFormat(Qt::RichText); });
	}
	snurra_exec_menu(&menu, this, event->globalPos());
}

/* ---- taking ------------------------------------------------------------ */

void snurra_node::adopt(const QString &from, const QString &token, int index, const QPoint &at) {
	m_adopt_token = token;
	m_adopt_at = at;
	QLocalSocket *socket = new QLocalSocket(this);
	watch(socket);
	connect(socket, &QLocalSocket::connected, this, [this, socket, token, index] {
		snurra_wire::message m;
		m.type = snurra_wire::ADOPT;
		m.token = token;
		m.index = index;
		send(socket, m);
	});
	connect(socket, &QLocalSocket::errorOccurred, this, [] { QCoreApplication::quit(); });
	socket->connectToServer(from);
	/* Never a process with nothing in it for long: a giver that has gone
	 * or refused leaves this one to end. */
	QTimer::singleShot(ADOPT_WAIT_MS + 2000, this, [this] {
		if (m_tiles.isEmpty()) QCoreApplication::quit();
	});
}

void snurra_node::take(QLocalSocket *socket, const snurra_wire::message &m) {
	/*
	 * Placed below what is here, each of the giver's lanes a lane of its
	 * own, its arrangement kept -- tunes no longer follow each other on
	 * one lane (the holder, 2026-12-12). Its lanes come in where it was let
	 * go along this timeline, or at its end where only an edge was near,
	 * and on a beat once the beats are known. A process with nothing yet
	 * takes them as they were.
	 */
	int last_row = -1;
	for (snurra_tile *tile : m_tiles) last_row = qMax(last_row, tile->row());
	const qint64 now = snurra_clock_us();
	pending_take pending;
	pending.socket = socket;
	pending.since = now;
	setUpdatesEnabled(false);
	/* A whole player into an empty window -- a deck pulled out of a deck
	 * view -- is the player again, its tracks tiles once more, in step
	 * where the player stands (project.md sec 3f); into a window with
	 * tiles it stays one tile, a channel with a prepared mix. */
	QList<snurra_tile_state> states = m.states;
	if (m_tiles.isEmpty() && states.size() == 1 && !states.first().player.empty())
		states = snurra_player_tracks(states.first(), m_engine->rate());
	/* One track alone into an empty window -- pulled out of another -- is
	 * at its timeline's start: it kept the lane's "+0:43.0" it came in at
	 * there, playing from 0 here (the evaluation of 2026-12-23). */
	else if (m_tiles.isEmpty() && states.size() == 1) {
		states.first().lane_start_us = 0;
		/* And heard: a lane muted or left out by a solo there is a
		 * window's own here, its strip not shown. */
		states.first().lane_level = 100;
		states.first().lane_muted = states.first().lane_solo = false;
		states.first().lane_pan = 0;
	}
	const bool joining = !m_tiles.isEmpty();
	int64_t begin = 0;
	if (joining) {
		/* No pointer said -- a handover asked for by message, not dragged,
		 * which nothing in snurra sends a window today -- from the start,
		 * a stack playing from one time. */
		begin = m.frame.isValid() ? time_at_pointer(mapFromGlobal(m.frame.topLeft())) : 0;
		/* Shown where it would come in, it comes in there (preview_join:
		 * its begin, the first track's own lane start in it). */
		if (m_taking_shown >= 0) {
			const snurra_tile_state *head = nullptr;
			for (const snurra_tile_state &state : m.states)
				if (!head || state.row < head->row || (state.row == head->row && state.column < head->column)) head = &state;
			if (head && !head->playing) begin = m_taking_shown - snurra_us_to_frames(head->lane_start_us, m_engine->rate());
		}
	}
	m_taking_shown = -1;
	const qint64 begin_us = qint64(snurra_frames_to_us(begin, m_engine->rate()));
	/* Each lane's first, by its column in it: a train's later track,
	 * carried alone, still has its place's column. */
	QHash<int, int> first_column;
	for (const snurra_tile_state &state : states)
		first_column[state.row] = first_column.contains(state.row) ? std::min(first_column[state.row], state.column) : state.column;
	QList<snurra_tile *> heads;
	for (snurra_tile_state state : states) {
		/* Anchored on the giver's own sample, as it came: re-sampled here
		 * it would be rounded to a frame once more. A playing tile's deck
		 * is held silent until the crossfade. */
		/* A tile playing goes on as it was heard, its lane where it was:
		 * moved, it would jump. */
		if (joining) {
			state.row += last_row + 1;
			if (!state.playing) state.lane_start_us += begin_us;
			/* A lane of its own here, heard as it comes: muted, or left
			 * out by a solo, where it was -- on a deck view, another
			 * window -- it came in silent and was rendered so. */
			state.lane_level = 100;
			state.lane_muted = state.lane_solo = false;
			state.lane_pan = 0;
		}
		snurra_tile *made = add_tile(state, state.playing);
		pending.tiles << made;
		if (joining && state.column == first_column.value(state.row - (joining ? last_row + 1 : 0)) && !state.playing) heads << made;
	}
	for (snurra_tile *head : heads) snap_when_beats_known(head);
	setUpdatesEnabled(true);
	pending.markers = take_markers(m.markers, pending.tiles);

	if (!m_adopt_token.isEmpty() && m.token == m_adopt_token) {
		m_adopt_token.clear();
		if (!m_adopt_at.isNull() && can_place_windows()) move(m_adopt_at);
	}
	show();

	/* READY once every deck plays in step with the giver, which takes a
	 * decode or two; checked often, so the giver waits no longer. */
	const QString token = m.token;
	pending.timer = new QTimer(this);
	pending.timer->setInterval(2);
	connect(pending.timer, &QTimer::timeout, this, [this, token] { check_ready(token); });
	pending.timer->start();
	m_taking.insert(token, pending);
	/* A giver gone without a word: what was taken fades in on its own. */
	if (socket)
		connect(socket, &QLocalSocket::disconnected, this,
		        [this, token] { fade_in(token, snurra_clock_us(), CROSSFADE_US); });
	check_ready(token);
}

/*
 * The markers a handover brings (sec 3b, "Markers"), from the start of
 * what it brought: put where that landed, beside this set's own. Two sets
 * merged keep both sets' markers -- each a place somebody named in that
 * music, which goes on being played here -- and one of the same name at
 * the same place (within a millisecond) is the same marker come back, a
 * track pulled out and merged in again, and is kept once. Rejected: the
 * taker's markers alone (the giver's named places lost with its window),
 * and renaming the newcomers (a name is the person's, and a clash is
 * seen on the ruler).
 */
QList<snurra_node::marker_t> snurra_node::take_markers(const QList<QPair<qint64, QString>> &markers, const QList<QPointer<snurra_tile>> &tiles) {
	QList<marker_t> taken;
	if (markers.isEmpty()) return taken;
	int64_t landed = INT64_MAX;
	for (const QPointer<snurra_tile> &tile : tiles)
		if (tile) landed = std::min(landed, lane_start(tile));
	if (landed == INT64_MAX) return taken;
	const qint64 landed_us = qint64(snurra_frames_to_us(landed, m_engine->rate()));
	int kept = 0, again = 0;
	for (const auto &[at, name] : markers) {
		const qint64 here = std::max<qint64>(0, at + landed_us);
		bool same = false;
		for (const marker_t &one : m_markers)
			if (one.name == name && std::abs(one.at_us - here) <= 1000) same = true;
		if (same) {
			++again;
			continue;
		}
		m_markers << marker_t{ here, name.left(200) };
		taken << m_markers.last();
		++kept;
	}
	sort_markers();
	qCInfo(node_log, "%d markers came with the tracks, from %.3f s; %d already here", kept, double(landed_us) / 1e6, again);
	if (m_ruler) m_ruler->update();
	return taken;
}

void snurra_node::check_ready(const QString &token) {
	auto it = m_taking.find(token);
	if (it == m_taking.end() || it->ready) return;
	bool in_step = true;
	for (const QPointer<snurra_tile> &tile : it->tiles)
		if (tile && !tile->deck()->locked()) in_step = false;
	if (!in_step && snurra_clock_us() - it->since < qint64(IN_STEP_WAIT_MS) * 1000) return;

	it->ready = true;
	/* Now a wait for the COMMIT, which a giver sends at once. */
	it->timer->stop();
	disconnect(it->timer, nullptr, this, nullptr);
	connect(it->timer, &QTimer::timeout, this, [this, token] { fade_in(token, snurra_clock_us(), CROSSFADE_US); });
	it->timer->setSingleShot(true);
	it->timer->start(COMMIT_WAIT_MS);

	/* The earliest this side can begin to sound: what it renders now is
	 * heard a latency from now. */
	const qint64 period_us = qint64(m_engine->period()) * 1000000 / m_engine->rate();
	snurra_wire::message ready;
	ready.type = snurra_wire::READY;
	ready.token = token;
	ready.time = snurra_clock_us() + m_engine->latency_us() + period_us + COMMIT_MARGIN_US;
	send(it->socket, ready);
}

void snurra_node::fade_in(const QString &token, qint64 start_us, qint64 length_us) {
	const auto it = m_taking.constFind(token);
	if (it == m_taking.constEnd()) return;
	/* Taken while two of a train cross -- a player out of the decks, or a
	 * window merged -- each comes in to where it is in the crossing, then
	 * goes on along it: both at full until the first one's end otherwise.
	 * Where they cross is what the decks play, as the giver had it: the
	 * beats a window's own timeline crosses on may not be read yet. */
	struct crossing {
		qint64 start_us = 0, length_us = 0;
		bool in = false;
		double gain(qint64 us) const {
			const double t = std::clamp(double(us - start_us) / double(length_us), 0.0, 1.0) * M_PI_2;
			return in ? std::sin(t) : std::cos(t);
		}
	};
	QHash<snurra_tile *, crossing> crossings;
	const qint64 now = snurra_clock_us();
	const int rate = m_engine->rate();
	for (const QPointer<snurra_tile> &tile : it->tiles) {
		if (!tile || !tile->playing()) continue;
		const QList<snurra_tile *> tiles = lane(tile->row());
		const int at = int(tiles.indexOf(tile));
		snurra_tile *next = at >= 0 && at + 1 < tiles.size() ? tiles.at(at + 1) : nullptr;
		if (!next || !next->playing() || next->state().hand_faded) continue;
		const auto out = [rate](const snurra_tile *one, int64_t frames) {
			return qint64(snurra_frames_to_us(int64_t(std::llround(double(frames) / one->deck()->tempo())), rate));
		};
		const auto into = [now, rate](const snurra_tile *one) {
			return one->deck()->position_at(now) - snurra_us_to_frames(one->offset_us(), rate);
		};
		crossing one;
		one.start_us = now - out(next, into(next));
		one.length_us = now + out(tile, part_length(tile) - into(tile)) - one.start_us;
		if (one.length_us <= 0) continue;
		crossings.insert(tile, one);
		one.in = true;
		crossings.insert(next, one);
		m_following.insert(tile, following{ next, one.start_us });
	}
	const qint64 end_us = start_us + length_us;
	for (const QPointer<snurra_tile> &tile : it->tiles) {
		if (!tile) continue;
		const auto crossed = crossings.constFind(tile);
		if (crossed == crossings.constEnd()) {
			tile->deck()->fade(start_us, length_us, 0, 1);
			continue;
		}
		const crossing one = *crossed;
		tile->deck()->fade(start_us, length_us, 0, float(one.gain(end_us)));
		QTimer::singleShot(std::max<qint64>(0, (end_us - now) / 1000) + 1, Qt::PreciseTimer, tile, [tile, one] {
			if (tile && tile->playing()) tile->deck()->fade(one.start_us, one.length_us, one.in ? 0 : 1, one.in ? 1 : 0, true);
		});
	}
	m_last_started = start_us;
	m_last_stopped = start_us + length_us;
	end_take(token);
}

void snurra_node::end_take(const QString &token) {
	const pending_take pending = m_taking.take(token);
	if (pending.timer) pending.timer->deleteLater();
}

/* ---- the socket -------------------------------------------------------- */

void snurra_node::handle(QLocalSocket *socket, const snurra_wire::message &m) {
	switch (m.type) {
	case snurra_wire::WHERE: {
		snurra_wire::message here;
		here.type = snurra_wire::HERE;
		here.frame = isVisible() && !isMinimized() ? frameGeometry() : QRect();
		here.path = m_path;
		send(socket, here);
		break;
	}
	case snurra_wire::HERE:
		if (!m.path.isEmpty()) {
			m_peer_frames.insert(m.path, m.frame);
			/* A deck view says how many decks it has; a window, none. */
			if (m.index > 0) m_peer_decks.insert(m.path, m.index);
			else m_peer_decks.remove(m.path);
			if (m.index > 0 && m.time > 0) m_peer_listeners.insert(m.path, int(m.time));
			else m_peer_listeners.remove(m.path);
			show_sockets();
		}
		socket->disconnectFromServer();
		break;
	case snurra_wire::PREVIEW: {
		preview_join(m);
		/* Its frame as it is now, grown by the lane it shows: the giver
		 * looked once as its drag began, and the lane let go on below
		 * that frame missed this window (2026-12-23). */
		snurra_wire::message here;
		here.type = snurra_wire::HERE;
		here.frame = isVisible() && !isMinimized() ? frameGeometry() : QRect();
		here.path = m_path;
		send(socket, here);
		break;
	}
	case snurra_wire::OFFER:
		/* Where that giver's preview stood -- shown by this window for it,
		 * not for another (an X11 drag's, or a drop's on Wayland). */
		m_taking_shown = !m.path.isEmpty() && m.path == m_shown_from ? m_shown_at : -1;
		m_shown_from.clear();
		hide_preview(false);
		/* Not into a window following the decks: unanswered, the giver
		 * plays on (ABORT). */
		if (!follows_decks()) take(socket, m);
		break;
	case snurra_wire::READY:
		complete_give(socket, m);
		break;
	case snurra_wire::COMMIT:
		fade_in(m.token, m.time, m.fade);
		break;
	case snurra_wire::ABORT: {
		/* The giver plays on: what was taken goes, never having sounded. */
		const QList<QPointer<snurra_tile>> taken = m_taking.value(m.token).tiles;
		const QList<marker_t> came = m_taking.value(m.token).markers;
		for (const marker_t &one : came) m_markers.removeOne(one);
		if (!came.isEmpty()) {
			qCInfo(node_log, "the handover given up: its %lld markers go with its tracks", (long long)came.size());
			if (m_ruler) m_ruler->update();
		}
		end_take(m.token);
		for (const QPointer<snurra_tile> &tile : taken)
			if (tile) remove_tile(tile);
		leave_if_empty();
		break;
	}
	case snurra_wire::ADOPT: {
		const auto it = m_giving.find(m.token);
		if (it == m_giving.end() || it->tiles.isEmpty() || !it->tiles.first()) break;
		/* The placeholder release() or open_decks() left becomes the real
		 * offer: one tile, or the whole player onto the deck asked. */
		QList<snurra_tile *> tiles;
		for (const QPointer<snurra_tile> &tile : it->tiles)
			if (tile) tiles << tile;
		if (it->expiry) it->expiry->deleteLater();
		m_giving.erase(it);
		offer(socket, m.token, tiles, m.deck);
		break;
	}
	case snurra_wire::MERGE_INTO:
		merge_into(m.path, m.index, m.deck, m.frame.isValid() ? m.frame.topLeft() : QPoint());
		break;
	case snurra_wire::RELEASE:
		release(m.index, m.frame.topLeft());
		break;
	case snurra_wire::SHOW_CONTROLS:
		if (m.index >= 0 && m.index < m_tiles.size()) m_tiles.at(m.index)->set_controls(m.time != 0);
		break;
	case snurra_wire::PLAY:
		if (m.index >= 0 && m.index < m_tiles.size()) m_tiles.at(m.index)->request_playing(m.time != 0);
		break;
	case snurra_wire::SEEK:
		if (m.index >= 0 && m.index < m_tiles.size()) seek_group(m_tiles.at(m.index), m.time);
		break;
	case snurra_wire::FOLLOWING:
		if (follows_decks() && socket == m_follow_socket) followed(m);
		break;
	case snurra_wire::STATUS: {
		snurra_wire::message status;
		status.type = snurra_wire::STATUS_IS;
		for (snurra_tile *tile : m_tiles) status.states << tile->state();
		status.started = m_last_started;
		status.stopped = m_last_stopped;
		status.path = m_path;
		send(socket, status);
		break;
	}
	default:
		break;
	}
}

/* ---- dragging ---------------------------------------------------------- */

void snurra_node::ask_where() {
	/* Asked as the drag starts, answered while it goes on: by the release
	 * every peer's frame is here, and nothing waited for it. */
	m_peer_frames.clear();
	for (const QString &peer : snurra_wire::peer_sockets(m_path)) {
		QLocalSocket *socket = new QLocalSocket(this);
		watch(socket);
		connect(socket, &QLocalSocket::connected, this, [this, socket] {
			snurra_wire::message where;
			where.type = snurra_wire::WHERE;
			send(socket, where);
		});
		connect(socket, &QLocalSocket::errorOccurred, socket, &QObject::deleteLater);
		/* Asked every two seconds now: a peer that takes the question and
		 * never answers must not leave a socket open each time. */
		QTimer::singleShot(1500, socket, &QObject::deleteLater);
		socket->connectToServer(peer);
	}
}

void snurra_node::mark(const QRect &landing) {
	/* Only where a program may place a window of its own; on Wayland the
	 * compositor's drag shows the window itself and nothing more. */
	if (!can_place_windows()) return;
	if (!m_marker && landing.isEmpty()) return;
	if (!m_marker) m_marker = new snurra_marker;
	m_marker->show_at(landing);
}

void snurra_node::handle_moved(snurra_tile *tile, const QPoint &global) {
	/* Following the decks, nothing is rearranged here: a track is placed,
	 * pulled out or added on the decks, which hold the player. */
	if (follows_decks()) return;
	if (tiles_join_by_drop()) {
		drag_out(tile);
		return;
	}
	if (m_drag_from.isNull()) {
		m_drag_from = global;
		m_window_from = pos();
		m_system_move_started = false;
		ask_where();
		return;
	}
	/*
	 * In a group a tile is being pulled out: outside the window, the
	 * marker is where its new window opens -- release() places it there.
	 */
	if (m_tiles.size() > 1) {
		if (frameGeometry().contains(global)) {
			mark(QRect());
			end_preview();
			snurra_tile *over = nullptr;
			const int row = new_lane_at(mapFromGlobal(global), tile, &over);
			show_ghost(tile, row);
		} else if (const QString player = player_under(global); !player.isEmpty()) {
			/* Over another player: that one shows where it would come in. */
			show_ghost(nullptr, -1);
			mark(QRect());
			send_preview(player, global, int(m_tiles.indexOf(tile)));
		} else {
			show_ghost(nullptr, -1);
			end_preview();
			mark(QRect(global, tile->size()));
		}
		return;
	}
	/* A lone tile: the window moves with the hand. Over a player, that
	 * one shows where this would come in, as it would look there, and this
	 * window stands aside; anywhere else it is a window being moved, and
	 * joins nothing -- an edge near another's joined it until 2026-12-23,
	 * beside or under as trains and stacks did before every track was a
	 * lane (the holder: "even the old code is still there that should have
	 * been deleted"). */
	if (can_place_windows()) {
		move(m_window_from + (global - m_drag_from));
		const QString player = player_under(global);
		if (!player.isEmpty()) {
			send_preview(player, global);
			stand_aside(true);
		} else {
			end_preview();
			stand_aside(false);
		}
	} else if (!m_system_move_started && windowHandle()) {
		m_system_move_started = windowHandle()->startSystemMove();
	}
}

/*
 * The tile as a drag and drop: dropped on another snurra, that one asks
 * this one to hand it over (dropEvent below), so the handover is the same
 * as a snap's. Dropped on nothing, a tile in a group is pulled out -- where
 * the pointer is on X11, wherever the compositor puts it on Wayland -- and
 * a lone tile stays: its window moves by its frame.
 */
void snurra_node::drag_out(snurra_tile *tile) {
	const int index = int(m_tiles.indexOf(tile));
	if (index < 0) return;
	QMimeData *mime = new QMimeData;
	mime->setData(QLatin1String(TILE_MIME), (m_path + QLatin1Char('\n') + QString::number(index)).toUtf8());
	/* And what a window it is dragged over shows of it (preview_drop):
	 * Wayland says nothing else of a drag until it is let go. */
	{
		snurra_wire::message carried;
		carried.type = snurra_wire::PREVIEW;
		carried.path = m_path;
		carried.states << tile->state();
		if (QWidget *wave = tile->findChild<QWidget *>(QStringLiteral("snurra-waveform"))) {
			QBuffer png(&carried.image);
			png.open(QIODevice::WriteOnly);
			wave->grab().save(&png, "PNG");
		}
		mime->setData(QLatin1String(PREVIEW_MIME), snurra_wire::encode(carried));
	}
	QDrag *drag = new QDrag(tile);
	drag->setMimeData(mime);
	const QPixmap look = tile->grab();
	drag->setPixmap(look.scaledToWidth(qMin(look.width(), 160)));
	const Qt::DropAction done = drag->exec(Qt::MoveAction);
	/* Let go where nothing took it, it is a window of its own; over its own
	 * window the drop is taken (dropEvent), and it stays. */
	if (done != Qt::IgnoreAction || m_tiles.size() < 2 || !m_tiles.contains(tile)) return;
	const QPoint at = QCursor::pos();
	if (!drag_tears_out(drag->target(), at)) {
		qCInfo(node_log, "a tile's drag refused over a window of snurra's at %d,%d: it stays where it was", at.x(), at.y());
		return;
	}
	release(int(m_tiles.indexOf(tile)), can_place_windows() ? at : QPoint());
}

/*
 * Refused is not let go over nothing (2026-12-24): a deck view not on the
 * wire refuses a tile's drag (1be70ab), exec says nothing took it, and the
 * tile was torn out of its window into one of its own at the pointer, on
 * the decks. Over a widget of this process, or a peer's window or deck
 * view it has heard of, it stays; over nothing, or another program's
 * window, it is pulled out as before.
 */
bool snurra_node::drag_tears_out(const QObject *target, const QPoint &global) const {
	if (target) return false;
	if (QWidget *under = QApplication::widgetAt(global); under && under->window() != m_marker) return false;
	for (auto it = m_peer_frames.constBegin(); it != m_peer_frames.constEnd(); ++it)
		if (!it.value().isNull() && it.value().contains(global)) return false;
	return true;
}

void snurra_node::hint_drop(bool show, snurra_tile *over) {
	if (!show) {
		m_drop_hint->hide();
		reshape();
		return;
	}
	/* Over a tile, an outline round it: that one is what goes. */
	if (over) {
		m_drop_hint->setStyleSheet(QStringLiteral("background: transparent; border: 3px solid palette(highlight);"));
		m_drop_hint->setGeometry(over->geometry());
		m_drop_hint->raise();
		m_drop_hint->show();
		reshape();
		return;
	}
	/* A peer's tile with nothing to show of it (no preview came with the
	 * drag): the whole window outlined, as it is the window that takes
	 * it, at the time under the pointer. The strip along an edge it had
	 * was the old snap's right or below, which nothing means now. */
	m_drop_hint->setStyleSheet(QStringLiteral("background: transparent; border: 3px solid palette(highlight);"));
	m_drop_hint->setGeometry(rect());
	m_drop_hint->raise();
	m_drop_hint->show();
	reshape();
}

/* The index of one of this process's own tiles in a drag of it, or -1. */
static int own_tile(const QMimeData *mime, const QString &own) {
	if (!mime || !mime->hasFormat(QLatin1String(TILE_MIME))) return -1;
	const QString data = QString::fromUtf8(mime->data(QLatin1String(TILE_MIME)));
	return data.section(QLatin1Char('\n'), 0, 0) == own ? data.section(QLatin1Char('\n'), 1, 1).toInt() : -1;
}

/* A drag of one of this process's own tiles is not a join. */
static bool from_a_peer(const QMimeData *mime, const QString &own) {
	if (!mime || !mime->hasFormat(QLatin1String(TILE_MIME))) return false;
	const QString path = QString::fromUtf8(mime->data(QLatin1String(TILE_MIME))).section(QLatin1Char('\n'), 0, 0);
	return !path.isEmpty() && path != own;
}

/*
 * Where a drop lands (the holder, 2026-11-13): along the right edge or the
 * bottom, a strip a fifth of the window deep (at least two lines), it adds
 * -- a train, a stack; anywhere else on a tile, it is that tile's: files
 * replace it.
 */
snurra_tile *snurra_node::tile_at(const QPoint &local, bool strips) const {
	/* Measured on the window as it was before a lane shown coming
	 * (preview_join) made it taller: under a pointer held still the window
	 * grew down by the lane, the pointer was over the tile above it, which
	 * the drop then replaced, the lane went, and the window shrank back --
	 * in a window wider than its right edge's strip reaches (2026-12-24). */
	const bool phantom = m_phantom_to > m_phantom_from && m_preview && m_preview->isVisible();
	const int high = phantom ? std::max(1, height() - m_preview->height()) : height();
	const int strip_x = qMax(fontMetrics().height() * 2, width() / 5);
	const int strip_y = qMax(fontMetrics().height() * 2, high / 5);
	if (strips && (local.x() >= width() - strip_x || local.y() >= high - strip_y)) return nullptr;
	/* A track scrolled under the strips, or past the edge, is not there. */
	if (m_lanes->zoom > 1 && !m_lanes->geometry().contains(local)) return nullptr;
	for (snurra_tile *tile : m_tiles)
		if (tile->isVisible() && tile->geometry().contains(local)) return tile;
	return nullptr;
}

/*
 * Files are taken as a copy, whatever is proposed: a file manager that
 * proposes a move (Shift held, or its own default) and is answered
 * "moved" may delete the file it gave -- XDND's move -- as the decks and
 * playlists found (2026-12-24). A tile of a snurra, which is handed over,
 * goes on being taken as proposed.
 */
static void take_as_copy(QDropEvent *event) {
	event->setDropAction(Qt::CopyAction);
	event->accept();
}

void snurra_node::dragEnterEvent(QDragEnterEvent *event) {
	if (follows_decks()) {
		event->ignore();
		return;
	}
	if (own_tile(event->mimeData(), m_path) >= 0) {
		event->acceptProposedAction();
		hint_drop(false);
		return;
	}
	if (!from_a_peer(event->mimeData(), m_path) && !snurra_drop_offers(event->mimeData())) return;
	if (from_a_peer(event->mimeData(), m_path)) event->acceptProposedAction();
	else take_as_copy(event);
	preview_drop(event->mimeData(), event->position().toPoint());
}

void snurra_node::dragMoveEvent(QDragMoveEvent *event) {
	/* One of this window's own tiles: over another, the two trade places. */
	const int own = own_tile(event->mimeData(), m_path);
	if (own >= 0) {
		/* Anywhere over its own window it is taken, to stay where it was
		 * or go to a lane of its own: refused, the drag ended as a drop on
		 * nothing, and tore it out into a window of its own -- on Wayland
		 * and a phone, where this is how tiles move, as it does not where
		 * windows are placed (handle_released). */
		event->acceptProposedAction();
		snurra_tile *over = nullptr;
		show_ghost(own < m_tiles.size() ? m_tiles.at(own) : nullptr,
		           own < m_tiles.size() ? new_lane_at(event->position().toPoint(), m_tiles.at(own), &over) : -1);
		return;
	}
	if (!from_a_peer(event->mimeData(), m_path) && !snurra_drop_offers(event->mimeData())) return;
	if (from_a_peer(event->mimeData(), m_path)) event->acceptProposedAction();
	else take_as_copy(event);
	preview_drop(event->mimeData(), event->position().toPoint());
}

void snurra_node::dragLeaveEvent(QDragLeaveEvent *) {
	qCDebug(node_log, "a drag left the window, at %d,%d %dx%d", x(), y(), width(), height());
	hint_drop(false);
	show_ghost(nullptr, -1);
	hide_preview(true);
}

void snurra_node::dropEvent(QDropEvent *event) {
	hint_drop(false);
	/* Where the preview stood, if one did: what was shown is what is
	 * done, whatever the layout under the pointer since. What comes lays
	 * the window out itself. */
	const int64_t shown_at = m_phantom_to > m_phantom_from ? m_phantom_from : -1;
	hide_preview(false);
	const int own = own_tile(event->mimeData(), m_path);
	if (own >= 0) {
		show_ghost(nullptr, -1);
		snurra_tile *over = nullptr;
		const int row = own < m_tiles.size() ? new_lane_at(event->position().toPoint(), m_tiles.at(own), &over) : -1;
		event->acceptProposedAction();
		if (row < 0) {
			qCDebug(node_log, "a tile let go over its own window: it stays");
			return;
		}
		move_to_new_lane(m_tiles.at(own), row);
		return;
	}
	if (!from_a_peer(event->mimeData(), m_path)) {
		QStringList files = snurra_dropped(event->mimeData());
		if (files.isEmpty()) return;
		/* A set's lanes, below the others, from where it is dropped. */
		const int64_t dropped_at = time_at_x(event->position().toPoint().x());
		for (const QString &file : QStringList(files))
			if (snurra_is_set(file)) {
				open_set(file, false, dropped_at);
				files.removeAll(file);
			}
		if (files.isEmpty()) {
			take_as_copy(event);
			return;
		}
		/* Directly over a track, it takes its place; anywhere else --
		 * by the lower end, by the right -- each a lane of its own, coming
		 * in where the drop is along the timeline, snapped to the beats
		 * (the holder, 2026-12-12: "We don't put the tunes after each
		 * other anymore, they go on separate tracks"). */
		/* As it was shown: a lane, where its preview stood, or the track
		 * outlined, replaced -- not by where the pointer is over the window
		 * now, which the preview grew under it (a drop by the right edge
		 * became a replace, 2026-12-23). */
		const QPoint at = event->position().toPoint();
		snurra_tile *over = shown_at >= 0 ? nullptr : tile_at(at);
		if (over) {
			replace_tile(over, files.takeFirst());
			if (!files.isEmpty()) add_lanes(files, time_at_x(at.x()));
		} else {
			add_lanes(files, shown_at >= 0 ? shown_at : time_at_x(at.x()));
		}
		qCDebug(node_log, "files dropped, taken as a copy (%s proposed)", event->proposedAction() == Qt::MoveAction ? "a move" : "a copy");
		take_as_copy(event);
		return;
	}
	const QString data = QString::fromUtf8(event->mimeData()->data(QLatin1String(TILE_MIME)));
	snurra_wire::message merge;
	merge.type = snurra_wire::MERGE_INTO;
	merge.path = m_path;
	merge.index = data.section(QLatin1Char('\n'), 1, 1).toInt();
	/* Where it was let go: when its lane comes in here (take). */
	merge.frame = QRect(mapToGlobal(event->position().toPoint()), QSize(1, 1));
	/* The giver is asked, as a snap asks it: the handover is its to make. */
	QLocalSocket *socket = new QLocalSocket(this);
	connect(socket, &QLocalSocket::connected, this, [this, socket, merge] {
		send(socket, merge);
		socket->disconnectFromServer();
	});
	connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
	connect(socket, &QLocalSocket::errorOccurred, socket, &QObject::deleteLater);
	socket->connectToServer(data.section(QLatin1Char('\n'), 0, 0));
	event->acceptProposedAction();
}

/*
 * Where something let go at `local` comes in: the time under the pointer,
 * past the timeline's right the timeline's end, before its left the start
 * -- above or below the window, the time it is over. One rule for every
 * drop and handover; a right and a below of the old snap steered those
 * outside the window, and nothing shows them now (2026-12-24).
 */
int64_t snurra_node::time_at_pointer(const QPoint &local) const {
	if (local.x() >= width()) return timeline_end();
	return time_at_x(std::max(0, local.x()));
}

/* Where the timeline ends, from the tracks: zoomed, the window's right
 * edge is a place inside it -- a library play at 4 times, scrolled to the
 * start, came in a quarter along. */
int64_t snurra_node::timeline_end() const {
	int64_t end = 0;
	for (snurra_tile *tile : m_tiles) {
		const QList<snurra_tile *> tiles = lane(tile->row());
		const int at = int(tiles.indexOf(tile));
		const int64_t from = lane_start(tile);
		end = std::max(end, at + 1 < tiles.size() ? lane_start(tiles.at(at + 1)) : from + timeline_length(tile));
	}
	return end;
}

/*
 * Where across the window the timeline is at `x`: a tile's span from where
 * its lane brings it in to where the next comes or it ends, stretched over
 * the tile's width (lay_out_timeline). Before the first, the start; past
 * the last, its end.
 */
int64_t snurra_node::time_at_x(int x) const {
	/* Over the lanes' strips: where the timeline shows from, not past
	 * its end -- a drop there read as the timeline's end. Zoomed, past
	 * the room's right edge: where it shows to, not a track scrolled out
	 * of sight beyond the window. */
	if (m_lanes && !m_strip_room->isHidden() && x < m_lanes->geometry().left()) x = m_lanes->geometry().left();
	if (m_lanes && m_lanes->zoom > 1 && m_lanes->geometry().isValid() && x > m_lanes->geometry().right()) x = m_lanes->geometry().right();
	int64_t end = 0;
	int64_t first_from = -1;
	int first_left = 0;
	for (snurra_tile *tile : m_tiles) {
		const QList<snurra_tile *> tiles = lane(tile->row());
		const int at = int(tiles.indexOf(tile));
		const int64_t from = lane_start(tile);
		const int64_t to = at + 1 < tiles.size() ? lane_start(tiles.at(at + 1)) : from + timeline_length(tile);
		end = std::max(end, to);
		if (!tile->isVisible()) continue;
		const QRect place = tile->geometry();
		if (first_from < 0 || from < first_from) {
			first_from = from;
			first_left = place.left();
		}
		if (x >= place.left() && x <= place.right() && place.width() > 1)
			return from + std::llround(double(to - from) * double(x - place.left()) / double(place.width() - 1));
	}
	/* Before every lane begins, the timeline's lead from the set's start
	 * (lay_out_timeline): its time along it. */
	if (first_from > 0 && x < first_left && m_lanes) {
		const int origin = m_lanes->geometry().left() - m_lanes->scroll;
		if (first_left > origin) return std::llround(double(first_from) * double(std::max(0, x - origin)) / double(first_left - origin));
	}
	return x <= 0 ? 0 : end;
}

/*
 * Files as new lanes below every other, each coming in at timeline frame
 * `begin` -- so a drop's place says when -- and, once its beats are known,
 * moved by less than half a beat to come in on a beat of a lane sounding
 * there (snapped_begin), unless a hand has moved it meanwhile.
 */
void snurra_node::add_lanes(const QStringList &files, int64_t begin) {
	int last_row = -1;
	for (snurra_tile *tile : m_tiles) last_row = qMax(last_row, tile->row());
	const qint64 begin_us = qint64(snurra_frames_to_us(std::max<int64_t>(0, begin), m_engine->rate()));
	for (const QString &file : files) {
		snurra_tile_state state;
		state.source = snurra_source_of(file);
		/* Its length from the start, so its lane is as long as it is when
		 * laid out -- not three minutes until its reader says. */
		state.duration_us = length_of(file);
		if (state.duration_us <= 0) state.duration_us = 180000000;
		state.sampled_at_us = snurra_clock_us();
		state.controls = false;
		state.playing = false;
		state.row = ++last_row;
		state.column = 0;
		state.lane_start_us = begin_us;
		snap_when_beats_known(add_tile(state));
	}
}

/*
 * A lane's first tile, just placed: once its beats are known -- they come
 * from a reader of their own, so asked a few times a second for half a
 * minute -- its lane moved by less than half a beat to come in on a beat
 * of a lane sounding there (snapped_begin), unless a hand has moved it
 * meanwhile.
 */
void snurra_node::snap_when_beats_known(snurra_tile *tile) {
	QPointer<snurra_tile> made = tile;
	const qint64 begin_us = tile->lane_start_us();
	QTimer *wait = new QTimer(this);
	wait->setInterval(200);
	auto tries = std::make_shared<int>(150);
	connect(wait, &QTimer::timeout, this, [this, wait, made, begin_us, tries] {
		if (!made || made->lane_start_us() != begin_us || --*tries <= 0) {
			wait->deleteLater();
			return;
		}
		if (!made->beats().valid()) return;
		wait->deleteLater();
		/* At the tempo of the lane it comes in on, as a deck's sync has it
		 * -- its double or half where nearer -- or its beats leave that
		 * lane's after the first (the holder, 2026-12-23: "the tracks
		 * aren't exactly playing aligned"; 125 BPM over 120 was a beat out
		 * in 25 s). Not where a hand set its tempo already. */
		if (made->tempo() == 1.0f)
			if (snurra_tile *leader = beat_under(made->row(), snurra_us_to_frames(begin_us, m_engine->rate()))) {
				const double tempo = tempo_matching(made->beats(), leader);
				qCInfo(node_log, "%s: at %.4f, %.2f BPM as the lane it comes in on", qPrintable(QFileInfo(made->state().source).fileName()), tempo,
				       made->beats().bpm() * tempo);
				made->set_tempo(float(tempo));
			}
		if (!m_snap) {
			qCDebug(node_log, "%s: left where it came in, at %.3f s: snapping is off", qPrintable(QFileInfo(made->state().source).fileName()),
			        double(begin_us) / 1e6);
		} else {
			const int64_t snapped = snapped_begin(made->row(), snurra_us_to_frames(begin_us, m_engine->rate()));
			made->set_lane_start_us(qint64(snurra_frames_to_us(snapped, m_engine->rate())));
		}
		place_tiles();
		snurra_tile *clock = nullptr;
		for (snurra_tile *other : m_tiles)
			if (other->playing() && other != made) clock = other;
		if (clock) start_group_at(group_time(clock), true);
	});
	wait->start();
}

/*
 * A file dropped on a tile takes its place: the same row and column, level,
 * controls and lane begin; its own track from the start, at tempo 1, with
 * nothing of the last one's -- no envelope, nudge, sound track, sound
 * file, player, chapters, part, cue or key; playing if that one was.
 */
void snurra_node::replace_tile(snurra_tile *tile, const QString &file) {
	snurra_tile_state state = tile->state();
	state.source = snurra_source_of(file);
	state.duration_us = length_of(file);
	if (state.duration_us <= 0) state.duration_us = 180000000;
	state.position_us = 0;
	state.sampled_at_us = snurra_clock_us();
	state.envelope.clear();
	state.end_us = -1;
	state.hand_faded = false;
	state.offset_us = 0;
	state.tempo = 1;
	state.audio_track = -1;
	/* And nothing else of the last track's: its film's sound file, a
	 * player it held, its chapters, its part's bounds, cue, crossing,
	 * stems and key -- else the new picture played the old one's sound,
	 * or the old mix. */
	state.sound.clear();
	state.player.clear();
	state.chapters.clear();
	state.from_us = 0;
	state.to_us = -1;
	state.cue_us = -1;
	state.overlap_us = -1;
	state.stem_levels.clear();
	state.key_shift = 0;
	const bool current = m_current == tile;
	/* In first, then the old one out: the other way the grid closes up
	 * the gap and renumbers before the new one takes its place. */
	snurra_tile *taken = add_tile(state);
	remove_tile(tile);
	if (current) m_current = taken;
}

/*
 * Two tiles trade places (the holder, 2026-11-13: one dragged directly on
 * top of another "they should switch places"). A lane's begin stays with
 * the lane: the places' begins are traded back, so a late lane still
 * starts where it did with whatever now heads it.
 */
/*
 * Where a tile dragged by its waveform lands in its own window (the
 * holder, 2026-11-21: "we allow them to be placed above or below in
 * separate tracks, the preview should show what is going to happen
 * before the drop"): over the top or bottom third of a tile, a new lane
 * above or below that tile's -- the row it would be, the rows from there
 * down moving one down; under the last lane, a new last one. Over the
 * middle of another tile, -1 and that tile in `over`: the two trade
 * places. A tile alone in its lane gains nothing by a lane beside it.
 */
int snurra_node::new_lane_at(const QPoint &local, snurra_tile *moving, snurra_tile **over) const {
	*over = tile_at(local, false);
	const bool alone = lane(moving->row()).size() == 1;
	int row = -1;
	if (*over) {
		const QRect at = (*over)->geometry();
		/* Its top third, a lane above it; the rest, a lane below -- its
		 * middle traded places with it until 2026-12-23, the lanes' begins
		 * staying with the places: from when a lane was a train of tunes in
		 * order, and now it moved the track not touched along the
		 * timeline (the holder: "even the old code is still there"). */
		const double share = double(local.y() - at.top()) / std::max(1, at.height());
		row = share < 1.0 / 3 ? (*over)->row() : (*over)->row() + 1;
	} else {
		int bottom = -1, last = -1;
		for (snurra_tile *tile : m_tiles) {
			bottom = std::max(bottom, tile->geometry().bottom());
			last = std::max(last, tile->row());
		}
		if (local.y() > bottom) row = last + 1;
	}
	if (row >= 0 && alone && (row == moving->row() || row == moving->row() + 1)) row = -1;
	return row;
}

/* The preview of a new lane: the tile, faint, where it would sound -- at
 * the same moment, so across where it is now -- on the line between the
 * lanes it would come between, and that line drawn. */
/* What the ruler draws: each tile's span of the timeline where the tile
 * is, as lay_out_timeline spread them; the first track's beat on the
 * timeline -- its grid at its tempo, from where it comes in, less its
 * offset; and where the window is now. */
void snurra_node::fill_ruler(snurra_ruler &made) const {
	made.rate = m_engine->rate();
	for (int row : rows()) {
		const QList<snurra_tile *> tiles = lane(row);
		for (int i = 0; i < tiles.size(); ++i) {
			snurra_tile *tile = tiles.at(i);
			const int64_t from = lane_start(tile);
			const int64_t to = i + 1 < tiles.size() ? lane_start(tiles.at(i + 1)) : from + timeline_length(tile);
			const double left = tile->x() - made.x();
			made.segments.push_back({ from, std::max(to, from + 1), left, left + tile->width() });
		}
	}
	/* The lead from the set's start where no lane begins there, as
	 * lay_out_timeline lays it. */
	if (!made.segments.empty() && m_lanes) {
		snurra_ruler::segment first = made.segments.front();
		for (const snurra_ruler::segment &one : made.segments)
			if (one.from < first.from) first = one;
		const double origin = double(m_lanes->geometry().left() - m_lanes->scroll - made.x());
		if (first.from > 0 && first.left > origin) made.segments.push_back({ 0, first.from, origin, first.left });
	}
	if (m_tiles.isEmpty()) return;
	double first = 0, period = 0;
	if (ruler_grid(first, period)) {
		made.period = period;
		made.first = first;
	}
	if (has_range()) {
		made.range_from = m_range_from;
		made.range_to = m_range_to;
	}
	for (const marker_t &one : m_markers) made.marks.push_back({ snurra_us_to_frames(one.at_us, m_engine->rate()), one.name });
	made.now = ruler_now();
	/* The set's own clock (the evaluation of 2026-12-24: no clock said
	 * where the set was, only each track's its own): its time and its
	 * length, from 0 to the last lane's end, where there is more than one
	 * track -- one track's panel says as much. */
	if (m_tiles.size() > 1) {
		const int rate = m_engine->rate();
		const int64_t end = set_end();
		const int64_t now = std::clamp<int64_t>(made.now, 0, end);
		made.clock = tr("%1 / %2", "the set's time and its length").arg(snurra_tile::clock_text(qint64(snurra_frames_to_us(now, rate))), snurra_tile::clock_text(qint64(snurra_frames_to_us(end, rate))));
		made.clock_heard = tr("%1 of %2", "the set's time and its length, read aloud").arg(snurra_tile::clock_text(qint64(snurra_frames_to_us(now, rate))), snurra_tile::clock_text(qint64(snurra_frames_to_us(end, rate))));
		/* And where it is in bars, beats and sixteenths, before it, as an
		 * arranger's transport says it ("17.3.2"; the evaluation of
		 * 2026-12-24: m:ss alone, a DJ counts bars): from the grid the
		 * ruler's bars are, so the two agree -- bar 1 its first downbeat,
		 * the bars before it -1, -2, as the ruler numbers them. None
		 * where no lane has beats. */
		if (made.period > 0) {
			const double beats = (double(now) - made.first) / made.period;
			const int64_t whole = int64_t(std::floor(beats + 1e-9));
			const int64_t bar_index = whole >= 0 ? whole / 4 : -((-whole + 3) / 4);
			const int64_t bar = bar_index >= 0 ? bar_index + 1 : bar_index;
			const int64_t beat = whole - bar_index * 4 + 1;
			const int sixteenth = std::clamp(int(std::floor((beats - double(whole)) * 4)), 0, 3) + 1;
			made.place = QStringLiteral("%1.%2.%3").arg(bar).arg(beat).arg(sixteenth);
			made.clock = tr("%1   %2", "the set's place in bars.beats.sixteenths, then its time and length").arg(made.place, made.clock);
		}
	}
}

/* The set's end: the last of its lanes' last tiles' ends. */
int64_t snurra_node::set_end() const {
	int64_t end = 0;
	for (int row : rows()) {
		snurra_tile *last = lane(row).last();
		end = std::max(end, lane_start(last) + timeline_length(last));
	}
	return end;
}

/* Where the ruler's marker stands: the group's time where a tile plays,
 * else where it is held -- paused, the marker stays and follows a seek. */
int64_t snurra_node::ruler_now() const {
	for (snurra_tile *tile : m_tiles)
		if (tile->playing()) return group_time(tile);
	if (m_held_time >= 0) return m_held_time;
	snurra_tile *held = m_current && m_tiles.contains(m_current) ? m_current.data() : (m_tiles.isEmpty() ? nullptr : m_tiles.first());
	return held ? group_time(held) : -1;
}

void snurra_node::show_ghost(snurra_tile *moving, int row) {
	if (!moving || row < 0) {
		if (m_ghost) m_ghost->hide();
		if (m_ghost_line) m_ghost_line->hide();
		return;
	}
	if (!m_ghost) {
		m_ghost = new QLabel(this);
		m_ghost->setObjectName(QStringLiteral("snurra-ghost"));
		m_ghost->setAttribute(Qt::WA_TransparentForMouseEvents);
		m_ghost_line = new QWidget(this);
		m_ghost_line->setObjectName(QStringLiteral("snurra-ghost-line"));
		m_ghost_line->setAttribute(Qt::WA_TransparentForMouseEvents);
		m_ghost_line->setAttribute(Qt::WA_StyledBackground);
		m_ghost_line->setStyleSheet(QStringLiteral("background: palette(highlight);"));
	}
	int y = -1;
	for (snurra_tile *tile : m_tiles)
		if (tile->row() == row) y = y < 0 ? tile->geometry().top() : std::min(y, tile->geometry().top());
	if (y < 0)
		for (snurra_tile *tile : m_tiles) y = std::max(y, tile->geometry().bottom() + 1);
	if (m_ghost_row != row || m_ghost_tile != moving) {
		QPixmap faint(moving->size() * moving->devicePixelRatioF());
		faint.setDevicePixelRatio(moving->devicePixelRatioF());
		faint.fill(Qt::transparent);
		QPainter painter(&faint);
		painter.setOpacity(0.55);
		painter.drawPixmap(0, 0, moving->grab());
		painter.end();
		m_ghost->setPixmap(faint);
		m_ghost_row = row;
		m_ghost_tile = moving;
	}
	const int thick = std::max(3, fontMetrics().height() / 5);
	m_ghost_line->setGeometry(0, y - thick / 2, width(), thick);
	m_ghost->setGeometry(QRect(QPoint(moving->x(), y - moving->height() / 2), moving->size()));
	m_ghost_line->raise();
	m_ghost->raise();
	m_ghost_line->show();
	m_ghost->show();
	reshape();
}

/* A tile into a lane of its own at `row`, coming in where it comes in
 * now; the lanes from there down one further down, and the train it left
 * closing up as when a tile goes (drop_tile). */
void snurra_node::move_to_new_lane(snurra_tile *tile, int row) {
	const qint64 begin = snurra_frames_to_us(lane_start(tile), m_engine->rate());
	const QList<snurra_tile *> left = lane(tile->row());
	if (left.size() > 1 && left.first() == tile) {
		left.at(1)->set_lane_start_us(tile->lane_start_us());
		left.at(1)->set_lane_strip(tile->lane_level(), tile->lane_muted(), tile->lane_solo(), tile->lane_pan());
	}
	/* Out of a train, a lane of its own as it comes; alone, its lane
	 * moved, the strip with it. */
	if (left.size() > 1) tile->set_lane_strip(100, false, false, 0);
	for (snurra_tile *other : m_tiles)
		if (other != tile && other->row() >= row) other->set_place(other->row() + 1, other->column());
	tile->set_place(row, 0);
	tile->set_lane_start_us(begin);
	m_ghost_row = -1;
	place_tiles();
	timing_changed();
	edited("a track into a lane of its own");
}

snurra_node::arrangement_t snurra_node::arrangement() const {
	arrangement_t made;
	for (snurra_tile *tile : m_tiles) {
		arrangement_t::track_t one;
		one.tile = tile;
		one.id = track_id(tile);
		one.state = tile->state();
		one.from_us = tile->from_us();
		one.end_us = tile->state().end_us;
		one.row = tile->row();
		one.column = tile->column();
		one.lane_start_us = tile->lane_start_us();
		one.overlap_us = tile->state().overlap_us;
		one.envelope = tile->envelope();
		one.lane_level = tile->lane_level();
		one.lane_muted = tile->lane_muted();
		one.lane_solo = tile->lane_solo();
		one.lane_pan = tile->lane_pan();
		one.lane_height = tile->lane_height();
		one.lane_folded = tile->lane_folded();
		for (int curve = 0; curve < SNURRA_AUTOMATIONS; ++curve) one.automation[curve] = tile->automation(curve);
		made.tracks << one;
	}
	for (auto it = m_crossed.cbegin(); it != m_crossed.cend(); ++it) made.crossed << qMakePair(QPointer<snurra_tile>(it.key()), it.value());
	made.markers = m_markers;
	return made;
}

/* Every track still here as the arrangement had it; one gone since stays
 * gone, one come since stays where it is. */
bool snurra_node::restore(const arrangement_t &to) {
	/* Only over the very tracks it was taken of: restoring old places
	 * beside a track come since put two tracks in one cell of the grid,
	 * and renumbering them would guess an arrangement nobody had. The
	 * stacks are emptied as tracks come and go (forget_edits); this is the
	 * guard behind that. */
	/* By each track's number: a track an edit made (a split's second) is
	 * taken away where the step has none of it, and made again, the same
	 * number, where the step has it and the window does not. */
	QSet<int> then, now;
	for (const arrangement_t::track_t &one : to.tracks) then.insert(one.id);
	for (snurra_tile *tile : m_tiles) now.insert(track_id(tile));
	for (int id : (then - now) + (now - then))
		if (!m_edit_made.contains(id)) {
			qCWarning(node_log, "an undo step of %lld tracks not restored: the window has %lld others now", (long long)to.tracks.size(),
			          (long long)m_tiles.size());
			return false;
		}
	m_restoring = true;
	for (snurra_tile *tile : QList<snurra_tile *>(m_tiles))
		if (!then.contains(track_id(tile))) {
			qCDebug(node_log, "%s, made by an edit, taken away by the step", qPrintable(tile->title()));
			remove_tile(tile);
		}
	QHash<int, snurra_tile *> by_id;
	for (snurra_tile *tile : m_tiles) by_id.insert(track_id(tile), tile);
	for (const arrangement_t::track_t &one : to.tracks) {
		if (by_id.contains(one.id)) continue;
		snurra_tile_state again = one.state;
		again.playing = false;
		again.controls = false;
		again.sampled_at_us = snurra_clock_us();
		snurra_tile *made = add_tile(again);
		m_track_ids.insert(made, one.id);   /* its number, as it was */
		by_id.insert(one.id, made);
		qCDebug(node_log, "%s, made by an edit, made again by the step", qPrintable(made->title()));
	}
	m_restoring = false;
	/* The strips are not undone (a performance, not an edit): each lane
	 * keeps its own, except where the step makes another track its first,
	 * which takes the strip that track had as its first then. */
	QSet<snurra_tile *> first_before;
	for (int row : rows()) first_before.insert(lane(row).first());
	for (const arrangement_t::track_t &one : to.tracks) {
		snurra_tile *tile = by_id.value(one.id);
		tile->set_place(one.row, one.column);
		tile->set_lane_start_us(one.lane_start_us);
		tile->set_overlap_us(one.overlap_us);
		tile->set_from_us(one.from_us);
		if (tile->state().end_us != one.end_us) tile->set_end_us(one.end_us);
		tile->set_lane_look(one.lane_height, one.lane_folded);
		tile->set_envelope(one.envelope);
		for (int curve = 0; curve < SNURRA_AUTOMATIONS; ++curve) tile->set_automation(curve, one.automation[curve]);
	}
	for (const arrangement_t::track_t &one : to.tracks) {
		snurra_tile *tile = by_id.value(one.id);
		const bool first_now = lane(tile->row()).first() == tile;
		if (first_now && !first_before.contains(tile)) tile->set_lane_strip(one.lane_level, one.lane_muted, one.lane_solo, one.lane_pan);
		else if (!first_now && first_before.contains(tile)) tile->set_lane_strip(100, false, false, 0);
	}
	m_markers = to.markers;
	if (m_ruler) m_ruler->update();
	m_crossed.clear();
	for (const auto &one : to.crossed)
		if (one.first && m_tiles.contains(one.first.data()) && one.second.theirs && m_tiles.contains(one.second.theirs.data()))
			m_crossed.insert(one.first.data(), one.second);
	show_cross_ends();
	place_tiles();
	timing_changed();
	/* Heard where it now is, at once, as a lane let go is. */
	snurra_tile *clock = nullptr;
	for (snurra_tile *tile : m_tiles)
		if (tile->playing()) clock = tile;
	if (clock) start_group_at(group_time(clock), true);
	return true;
}

/* Tracks come or gone, or the arrangement taken over: no step kept goes
 * back across it. */
void snurra_node::forget_edits(const char *why) {
	m_pressed = arrangement_t();
	if (m_undo.isEmpty() && m_redo.isEmpty()) return;
	qCDebug(node_log, "%s: %lld steps to undo and %lld to redo forgotten", why, (long long)m_undo.size(), (long long)m_redo.size());
	m_undo.clear();
	m_redo.clear();
}

/* An edit by the hand done: the arrangement it began from kept to go
 * back to, and nothing left to redo. A press that changed nothing keeps
 * nothing. */
void snurra_node::edited(const char *what) {
	const arrangement_t now = arrangement();
	auto same = [](const arrangement_t &a, const arrangement_t &b) {
		if (a.tracks.size() != b.tracks.size() || a.crossed.size() != b.crossed.size() || a.markers != b.markers) return false;
		for (int i = 0; i < a.tracks.size(); ++i) {
			const arrangement_t::track_t &x = a.tracks.at(i), &y = b.tracks.at(i);
			if (x.id != y.id || x.row != y.row || x.column != y.column || x.lane_start_us != y.lane_start_us || x.overlap_us != y.overlap_us
			    || x.from_us != y.from_us || x.end_us != y.end_us || x.lane_height != y.lane_height || x.lane_folded != y.lane_folded
			    || x.envelope != y.envelope || !std::equal(std::begin(x.automation), std::end(x.automation), std::begin(y.automation))
			    || x.lane_level != y.lane_level || x.lane_muted != y.lane_muted || x.lane_solo != y.lane_solo || x.lane_pan != y.lane_pan)
				return false;
		}
		return true;
	};
	if ((m_pressed.tracks.isEmpty() && m_pressed.markers.isEmpty() && now.markers.isEmpty()) || same(m_pressed, now)) {
		qCDebug(node_log, "%s left the arrangement as it was: nothing to undo", what);
		return;
	}
	m_undo << m_pressed;
	constexpr int MOST = 100;
	while (m_undo.size() > MOST) m_undo.removeFirst();
	m_redo.clear();
	m_pressed = now;
	qCDebug(node_log, "%s can be undone, %lld steps back", what, (long long)m_undo.size());
}

/* Ctrl+Z back a step, Ctrl+Shift+Z (or Ctrl+Y) forward again. */
void snurra_node::undo_step(bool back) {
	QList<arrangement_t> &from = back ? m_undo : m_redo;
	QList<arrangement_t> &to = back ? m_redo : m_undo;
	if (from.isEmpty()) {
		qCDebug(node_log, "nothing to %s", back ? "undo" : "redo");
		return;
	}
	const arrangement_t now = arrangement();
	const arrangement_t step = from.takeLast();
	if (!restore(step)) {
		forget_edits("an undo step that no longer fits");
		return;
	}
	to << now;
	m_pressed = arrangement();
	qCDebug(node_log, "%s: %lld steps back left, %lld forward", back ? "undone" : "redone", (long long)m_undo.size(), (long long)m_redo.size());
}

void snurra_node::play_file(const QString &path) { play_part(path, 0, -1); }

void snurra_node::play_part(const QString &path, qint64 from_us, qint64 to_us) {
	/* Into a window of several, a lane of its own, coming in where the
	 * timeline ends and on a beat once its beats are read (the holder,
	 * 2026-12-12: "library play makes a lane"); a launch of several stays
	 * a playlist, a train (main.cpp). */
	if (m_tiles.size() > 1 && from_us <= 0 && to_us <= 0) {
		add_lanes({ path }, timeline_end());
		return;
	}
	for (snurra_tile *tile : QList<snurra_tile *>(m_tiles)) remove_tile(tile);
	snurra_tile_state state;
	state.source = path;
	state.duration_us = 180000000;
	state.position_us = std::max<qint64>(0, from_us);
	if (to_us > from_us) state.end_us = to_us;
	state.sampled_at_us = snurra_clock_us();
	state.controls = true;
	state.playing = true;
	add_tile(state);
}

void snurra_node::set_stays_open(bool stays) {
	m_stays_open = stays;
	if (!stays) leave_if_empty();
}

void snurra_node::mousePressEvent(QMouseEvent *event) {
	/* The bare frame beside the tiles moves the window -- on Wayland the
	 * only way to, the tiles' titles being drags of their own there. */
	if (event->button() == Qt::LeftButton && windowHandle()) windowHandle()->startSystemMove();
}

/*
 * mplayer's keys, since snurra is to replace it (project.md sec 1): space
 * or p plays and pauses, the arrows wind the whole set, across its tracks
 * (wind) -- left and right the small step of the track heard, down and up
 * its large one (sec 4), Ctrl a nudge of one -- page up and down ten
 * minutes, 9 and 0 (and / and *) take the level down and up by
 * mplayer's 3, m mutes, ] [ } { and backspace set the tempo as
 * mplayer's speed, f the picture full screen, . a frame on, paused, + and
 * - the sound's delay against the picture, < and > the train's previous
 * and next tile, ! and @ the previous and next chapter, o the time over the picture, q and escape quit. On the tile last touched, or the first with its controls
 * out, or the first. A tile played from the keyboard has its controls
 * pulled out first: what plays is what can be stopped (sec 3c).
 */
void snurra_node::keyPressEvent(QKeyEvent *event) {
	/* Escape from a control Tab went to gives the keys back to the window,
	 * and ends nothing: a keyboard's way out, never caught in a control. */
	if (event->key() == Qt::Key_Escape && focusWidget() && focusWidget() != this) {
		qCDebug(node_log, "escape: the keys back to the window from %s", qPrintable(focusWidget()->accessibleName()));
		setFocus(Qt::OtherFocusReason);
		event->accept();
		return;
	}
	/* Ctrl+L: learning without Alt, as the deck view's "learn" button --
	 * where the window manager takes Alt with the pointer (sec 3f). */
	if (m_controller && event->key() == Qt::Key_L && (event->modifiers() & Qt::ControlModifier)) {
		m_controller->set_learning(!m_controller->learning_mode());
		return;
	}
	/* The timeline's zoom, as Audacity's keys have it: Ctrl+1 closer,
	 * Ctrl+3 further, Ctrl+F fitted to the window. */
	if (event->modifiers() & Qt::ControlModifier) {
		const int middle = m_lanes->geometry().center().x();
		switch (event->key()) {
		case Qt::Key_1: zoom_at(2, middle); return;
		case Qt::Key_3: zoom_at(0.5, middle); return;
		case Qt::Key_F: fit_timeline(); return;
		case Qt::Key_Z: undo_step(!(event->modifiers() & Qt::ShiftModifier)); return;
		case Qt::Key_Y: undo_step(false); return;
		/* Ableton's split: the track the keys are on, where the playhead
		 * is in it, else every lane's under the playhead. */
		case Qt::Key_E: split_at_playhead(); return;
		/* A marker at the playhead, Ableton's "add locator". */
		case Qt::Key_M:
			if (!m_tiles.isEmpty()) add_marker(qint64(snurra_frames_to_us(std::max<int64_t>(0, ruler_now()), m_engine->rate())));
			return;
		default: break;
		}
	}
	snurra_tile *tile = m_current && m_tiles.contains(m_current) ? m_current.data() : nullptr;
	for (snurra_tile *candidate : m_tiles)
		if (!tile && candidate->controls()) tile = candidate;
	if (!tile && !m_tiles.isEmpty()) tile = m_tiles.first();
	if (!tile) {
		QWidget::keyPressEvent(event);
		return;
	}
	constexpr qint64 SECOND = 1000000;
	switch (event->key()) {
	case Qt::Key_Space:
	case Qt::Key_MediaTogglePlayPause:
	case Qt::Key_MediaPlay:   /* most keyboards' one key, whichever way it stands */
	case Qt::Key_P:
		if (!tile->playing() && !tile->controls()) tile->set_controls(true);
		/* A recording waits too, and goes on with what sounds next. */
		if (tile->playing() && m_engine && m_engine->recording_made() && m_engine->recording_made()->going()) m_engine->recording().hold();
		tile->request_playing(!tile->playing());
		break;
	/* Two levels, at the step of the track heard (sec 4): the arrows left
	 * and right the small, down and up the large; with Ctrl, a nudge. */
	case Qt::Key_Left:
	case Qt::Key_Right: {
		const int direction = event->key() == Qt::Key_Right ? 1 : -1;
		if (event->modifiers() & Qt::ControlModifier) tile->nudge(direction);
		else wind(direction, false);
		break;
	}
	case Qt::Key_Down: wind(-1, true); break;
	case Qt::Key_Up: wind(1, true); break;
	case Qt::Key_PageDown: wind(-1, false, 600 * SECOND); break;
	case Qt::Key_PageUp: wind(1, false, 600 * SECOND); break;
	case Qt::Key_9:
	case Qt::Key_Slash: tile->set_level(tile->level() - 3); break;
	case Qt::Key_0:
	case Qt::Key_Asterisk: tile->set_level(tile->level() + 3); break;
	case Qt::Key_M: tile->toggle_mute(); break;
	/* Ableton's draw mode: the pencil over the curves. */
	case Qt::Key_B: set_pencil(!m_pencil); break;
	/* mplayer's speed keys, on the tempo (sec 4): ] and [ by its 10 %,
	 * one the other's inverse; } and { double and halve; backspace back
	 * to as recorded. */
	case Qt::Key_BracketRight: tile->set_tempo(tile->tempo() * 1.1f); break;
	case Qt::Key_BracketLeft: tile->set_tempo(tile->tempo() / 1.1f); break;
	case Qt::Key_BraceRight: tile->set_tempo(tile->tempo() * 2); break;
	case Qt::Key_BraceLeft: tile->set_tempo(tile->tempo() / 2); break;
	case Qt::Key_Backspace: tile->set_tempo(1); break;
	/* mplayer's f: the picture full screen, or back. */
	case Qt::Key_F: tile->toggle_full_screen(); break;
	case Qt::Key_V: tile->toggle_subtitles(); break;
	case Qt::Key_J: tile->next_subtitles(); break;
	case Qt::Key_Z: tile->delay_subtitles(-100000); break;
	case Qt::Key_X: tile->delay_subtitles(100000); break;
	case Qt::Key_NumberSign: tile->next_audio_track(); break;
	case Qt::Key_Period: tile->step_frame(); break;
	case Qt::Key_O: tile->toggle_clock(); break;
	case Qt::Key_Exclam: tile->step_chapter(-1); break;
	case Qt::Key_At: tile->step_chapter(1); break;
	case Qt::Key_MediaPause:
	case Qt::Key_MediaStop:
		if (tile->playing()) tile->request_playing(false);
		break;
	case Qt::Key_MediaPrevious:
	case Qt::Key_Less: step_train(tile, -1); break;
	case Qt::Key_MediaNext:
	case Qt::Key_Greater: step_train(tile, 1); break;
	case Qt::Key_Plus: tile->delay_sound(100000); break;
	case Qt::Key_Minus: tile->delay_sound(-100000); break;
	case Qt::Key_Q:
	case Qt::Key_Escape: {
		const QList<snurra_tile *> all = m_tiles;
		for (snurra_tile *closing : all) remove_tile(closing);
		leave_if_empty();
		break;
	}
	default:
		QWidget::keyPressEvent(event);
		return;
	}
	event->accept();
}

void snurra_node::handle_released(snurra_tile *tile, const QPoint &global) {
	const QPoint from = m_drag_from;
	m_drag_from = QPoint();
	mark(QRect());
	show_ghost(nullptr, -1);
	const bool group = m_tiles.size() > 1;
	const bool inside = group && frameGeometry().contains(global);
	const QString player = inside ? QString() : player_under(global);
	/* Let go over the player shown it, the offer takes its preview's
	 * place; told the preview was over first, it gave its room back and
	 * the track came into a narrower window (2026-12-23). */
	end_preview(player.isEmpty());
	stand_aside(false);
	if (from.isNull() || follows_decks()) return;

	/* In its own window: a lane of its own above or below a tile -- before
	 * any deck view its window lies over, which took it until 2026-12-23. */
	if (inside) {
		snurra_tile *over = nullptr;
		const int row = new_lane_at(mapFromGlobal(global), tile, &over);
		if (row >= 0) move_to_new_lane(tile, row);
		return;
	}

	/* Let go over a deck view (project.md sec 3f): onto the deck there --
	 * this tile, or with Shift the whole player, the sum of its tiles. */
	for (auto it = m_peer_decks.constBegin(); it != m_peer_decks.constEnd(); ++it) {
		if (!m_peer_frames.value(it.key()).contains(global)) continue;
		const bool whole = m_tiles.size() == 1 || (QGuiApplication::keyboardModifiers() & Qt::ShiftModifier);
		merge_into(it.key(), whole ? -1 : int(m_tiles.indexOf(tile)), -1, global);
		return;
	}

	/* Over a player it joins it where its preview showed -- this window,
	 * or a tile pulled out of a group, which until 2026-12-23 opened a
	 * window of its own on top of the player (a drop on Wayland joined);
	 * anywhere else a tile of a group is pulled out there. */
	if (!player.isEmpty()) {
		merge_into(player, group ? int(m_tiles.indexOf(tile)) : -1, -1, global);
		return;
	}
	if (group) release(int(m_tiles.indexOf(tile)), global);
}

/* How long a file plays, in microseconds, opened once and kept for the
 * process: what a lane put in from it is from the start, and what a drop
 * of it shows before it is let go. 0 where it cannot be read. */
qint64 snurra_node::length_of(const QString &path) {
	static QHash<QString, qint64> known;
	if (const auto it = known.constFind(path); it != known.cend()) return *it;
	qint64 us = 0;
	/* A file here only: a link would be fetched across the network, inside
	 * a drop -- the drop of a folder with one waited on it (2026-12-23). */
	if (!QFileInfo(path).isFile()) return 0;
	if (std::unique_ptr<snurra_source> source = snurra_open_source(path, 48000, 0); source && !source->stand_in() && source->length() > 0)
		us = qint64(snurra_frames_to_us(source->length(), 48000));
	if (known.size() > 256) known.clear();
	known.insert(path, us);
	return us;
}

/* A drag over this window that is not one of its own tiles, at `local`:
 * files, or a peer's tile on Wayland. Where it would land shown as the
 * lane it would be (preview_join), unless over a track, which a file
 * replaces, outlined. */
void snurra_node::preview_drop(const QMimeData *mime, const QPoint &local) {
	snurra_wire::message m;
	m.type = snurra_wire::PREVIEW;
	m.frame = QRect(mapToGlobal(local), QSize(1, 1));
	if (from_a_peer(mime, m_path)) {
		QByteArray framed = mime->data(QLatin1String(PREVIEW_MIME));
		const QList<snurra_wire::message> carried = snurra_wire::decode(framed);
		if (carried.isEmpty()) {
			hint_drop(true, nullptr);
			return;
		}
		m.states = carried.first().states;
		m.path = carried.first().path;
		m.image = carried.first().image;
	} else {
		if (snurra_tile *over = tile_at(local)) {
			hide_preview(true);
			hint_drop(true, over);
			return;
		}
		const QStringList files = snurra_dropped(mime);
		if (files.isEmpty()) return;
		snurra_tile_state state;
		state.source = snurra_source_of(files.first());
		state.duration_us = length_of(files.first());
		if (state.duration_us <= 0) state.duration_us = 180000000;
		m.states << state;
	}
	hint_drop(false);
	m_preview_by_drag = true;
	preview_join(m);
	m_preview_by_drag = false;
}

/* The player -- not a deck view -- whose window is under `global`. */
QString snurra_node::player_under(const QPoint &global) const {
	for (auto it = m_peer_frames.constBegin(); it != m_peer_frames.constEnd(); ++it)
		if (!m_peer_decks.contains(it.key()) && !it.value().isNull() && it.value().contains(global)) return it.key();
	return QString();
}
