#include "snurra/controls.h"
#include "snurra/clock.h"
#include "snurra/in_window.h"

#include <QAbstractButton>

#include <QMouseEvent>
#include <QCoreApplication>
#include <QTouchEvent>
#include <QApplication>
#include <QElapsedTimer>
#include <QPainter>
#include <QImage>
#include <QStyle>
#include <QStyleOptionSlider>
#include <QToolButton>
#include <QPointer>
#include <QScreen>
#include <QTimer>
#include <QMenu>
#include <QLoggingCategory>
#include <QWhatsThis>

#include <algorithm>
#include <cmath>

/* ---- the knob ---------------------------------------------------------- */

Q_LOGGING_CATEGORY(knob_log, "snurra.controls.knob", QtInfoMsg)

snurra_knob::snurra_knob(QWidget *parent) : QDial(parent) {}

/* The whole range in twelve lines of text moved, however many steps it
 * has: the key shift's 24 a step every half line, as it was, and an EQ
 * knob's 200 no farther. */
int snurra_knob::steps_for(double pixels) const {
	const double whole = std::max(48, fontMetrics().height() * 12);
	return int(std::lround(pixels / whole * (maximum() - minimum())));
}

void snurra_knob::mousePressEvent(QMouseEvent *event) {
	if (event->button() != Qt::LeftButton) {
		event->ignore();
		return;
	}
	m_held = true;
	m_from = value();
	m_from_y = event->position().y();
	setSliderDown(true);
	event->accept();
}

void snurra_knob::mouseMoveEvent(QMouseEvent *event) {
	if (!m_held) {
		event->ignore();
		return;
	}
	setSliderPosition(m_from + steps_for(m_from_y - event->position().y()));
	event->accept();
}

void snurra_knob::mouseReleaseEvent(QMouseEvent *event) {
	if (!m_held) {
		event->ignore();
		return;
	}
	m_held = false;
	setSliderDown(false);
	event->accept();
}

void snurra_knob::mouseDoubleClickEvent(QMouseEvent *event) {
	if (event->button() != Qt::LeftButton) {
		event->ignore();
		return;
	}
	setValue(m_home);
	event->accept();
}

void snurra_knob::set_caption(const QString &said) {
	m_caption = said;
	update();
}

QColor snurra_text_on(const QColor &face, const QColor &wanted) {
	/* Apart by half the scale of lightness at least, or it is not read. */
	if (std::abs(wanted.lightnessF() - face.lightnessF()) >= 0.45f) return wanted;
	return face.lightnessF() > 0.5f ? QColor(Qt::black) : QColor(Qt::white);
}

QColor snurra_knob::caption_colour() const {
	const QColor wanted = palette().color(isEnabled() ? QPalette::Active : QPalette::Disabled, QPalette::ButtonText);
	/* The face is the style's: Fusion draws it light on a dark desktop
	 * too, where the button text is white -- "mix" and "tone" on the
	 * decks' effects were white on light grey (seen 2026-12-24). So it is
	 * drawn once off screen, and its middle read. */
	if (m_face_size != size() || m_face_palette != palette().cacheKey()) {
		QImage face(size().expandedTo(QSize(1, 1)), QImage::Format_ARGB32_Premultiplied);
		face.fill(palette().color(QPalette::Window));
		{
			QPainter on(&face);
			QStyleOptionSlider option;
			initStyleOption(&option);
			option.sliderPosition = option.sliderValue = minimum();
			style()->drawComplexControl(QStyle::CC_Dial, &option, &on, this);
		}
		m_face = face.pixelColor(face.width() / 2, face.height() / 2);
		m_face_size = size();
		m_face_palette = palette().cacheKey();
		qCDebug(knob_log, "%s: its face %s, its caption %s", qPrintable(objectName()), qPrintable(m_face.name()), qPrintable(snurra_text_on(m_face, wanted).name()));
	}
	return snurra_text_on(m_face, wanted);
}

QFont snurra_knob::caption_font() const {
	QFont small = font();
	small.setPixelSize(std::max(8, height() / 4));
	/* Smaller where the word is wider than the face: "Hardness" and
	 * "Repeats" ran off the sound pads' knobs (seen 2026-12-24). */
	const int room = std::min(width(), height()) * 7 / 8;
	while (small.pixelSize() > 6 && QFontMetrics(small).horizontalAdvance(m_caption) > room) small.setPixelSize(small.pixelSize() - 1);
	return small;
}

void snurra_knob::paintEvent(QPaintEvent *event) {
	QDial::paintEvent(event);
	if (m_caption.isEmpty()) return;
	QPainter painter(this);
	const QFont small = caption_font();
	painter.setFont(small);
	painter.setPen(caption_colour());
	painter.drawText(rect().adjusted(0, height() / 8, 0, 0), Qt::AlignCenter, m_caption);
}

/* ---- the fader --------------------------------------------------------- */

snurra_fader::snurra_fader(Qt::Orientation orientation, QWidget *parent) : QSlider(orientation, parent) {
	setFocusPolicy(Qt::StrongFocus);
}

void snurra_fader::set_compact(bool compact) {
	m_compact = compact;
	updateGeometry();
	update();
}

/* The cap: a line of text along the travel, two and a half lines across
 * it -- compact, two thirds of a line along and one and a quarter across. */
QRect snurra_fader::cap_rect() const {
	const int line = m_compact ? std::max(6, fontMetrics().height() * 2 / 3) : fontMetrics().height();
	const int span = maximum() - minimum();
	const double share = span > 0 ? double(value() - minimum()) / span : 0;
	const int across = m_compact ? fontMetrics().height() * 5 / 4 : line * 5 / 2;
	if (orientation() == Qt::Vertical) {
		const int length = line;
		const int along = int(std::lround((1 - share) * travel()));
		return QRect((width() - across) / 2, along, across, length);
	}
	const int length = line;
	const int along = int(std::lround(share * travel()));
	return QRect(along, (height() - across) / 2, length, across);
}

int snurra_fader::travel() const {
	const int line = m_compact ? std::max(6, fontMetrics().height() * 2 / 3) : fontMetrics().height();
	return std::max(1, (orientation() == Qt::Vertical ? height() : width()) - line);
}

int snurra_fader::value_after(int from, double pixels) const {
	const double per_pixel = double(maximum() - minimum()) / travel();
	return std::clamp(from + int(std::lround(pixels * per_pixel)), minimum(), maximum());
}

QSize snurra_fader::sizeHint() const {
	const int line = fontMetrics().height();
	if (m_compact) return orientation() == Qt::Vertical ? QSize(line * 3 / 2, line * 6) : QSize(line * 6, line * 3 / 2);
	return orientation() == Qt::Vertical ? QSize(line * 3, line * 8) : QSize(line * 12, line * 3);
}

QSize snurra_fader::minimumSizeHint() const {
	const int line = fontMetrics().height();
	/* Lying, two and a half lines of travel at the least: a deck's level
	 * beside its jump buttons on the Fold3's cover screen, letters large. */
	if (m_compact) return orientation() == Qt::Vertical ? QSize(line * 3 / 2, line * 3) : QSize(line * 5 / 2, line * 3 / 2);
	return orientation() == Qt::Vertical ? QSize(line * 3, line * 4) : QSize(line * 6, line * 3);
}

void snurra_fader::paintEvent(QPaintEvent *) {
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing);
	const QPalette &colours = palette();
	const bool vertical = orientation() == Qt::Vertical;
	const int line = m_compact ? std::max(6, fontMetrics().height() * 2 / 3) : fontMetrics().height();
	const QRect cap = cap_rect();
	/* The groove, down the middle of the travel. */
	const QRectF groove = vertical ? QRectF(width() / 2.0 - 2, line / 2.0, 4, travel())
	                               : QRectF(line / 2.0, height() / 2.0 - 2, travel(), 4);
	painter.setPen(Qt::NoPen);
	painter.setBrush(colours.color(QPalette::Shadow));
	painter.drawRoundedRect(groove, 2, 2);
	/* Ticks: ten steps along, the home one long. */
	QColor tick = colours.color(QPalette::WindowText);
	tick.setAlphaF(0.4f);
	painter.setPen(QPen(tick, 1));
	const int span = maximum() - minimum();
	for (int i = 0; i <= 10; ++i) {
		const double at = line / 2.0 + travel() * (vertical ? 1 - i / 10.0 : i / 10.0);
		const bool home = span > 0 && std::abs(double(m_home - minimum()) / span - i / 10.0) < 0.05;
		const double reach = home ? line * 1.3 : line * 0.8;
		if (vertical) {
			painter.drawLine(QPointF(width() / 2.0 - reach, at), QPointF(width() / 2.0 - line * 0.5, at));
			painter.drawLine(QPointF(width() / 2.0 + line * 0.5, at), QPointF(width() / 2.0 + reach, at));
		} else {
			painter.drawLine(QPointF(at, height() / 2.0 - reach), QPointF(at, height() / 2.0 - line * 0.5));
			painter.drawLine(QPointF(at, height() / 2.0 + line * 0.5), QPointF(at, height() / 2.0 + reach));
		}
	}
	/* The cap, flat, a line across it where it reads. */
	QColor face = isEnabled() ? colours.color(QPalette::Button) : colours.color(QPalette::Window);
	painter.setPen(QPen(colours.color(QPalette::Shadow), 1));
	painter.setBrush(face);
	painter.drawRoundedRect(QRectF(cap).adjusted(0.5, 0.5, -0.5, -0.5), 3, 3);
	painter.setPen(QPen(isEnabled() ? colours.color(QPalette::Highlight) : tick, 2));
	if (vertical) painter.drawLine(QPointF(cap.left() + 3, cap.center().y() + 0.5), QPointF(cap.right() - 3, cap.center().y() + 0.5));
	else painter.drawLine(QPointF(cap.center().x() + 0.5, cap.top() + 3), QPointF(cap.center().x() + 0.5, cap.bottom() - 3));
	if (hasFocus()) {
		painter.setPen(QPen(colours.color(QPalette::Highlight), 1, Qt::DotLine));
		painter.setBrush(Qt::NoBrush);
		painter.drawRect(rect().adjusted(0, 0, -1, -1));
	}
}

void snurra_fader::mousePressEvent(QMouseEvent *event) {
	if (event->button() != Qt::LeftButton) {
		event->ignore();
		return;
	}
	m_held = true;
	m_from = value();
	m_from_at = orientation() == Qt::Vertical ? event->position().y() : event->position().x();
	setSliderDown(true);
	event->accept();
}

void snurra_fader::mouseMoveEvent(QMouseEvent *event) {
	if (!m_held) {
		event->ignore();
		return;
	}
	const double moved = orientation() == Qt::Vertical ? m_from_at - event->position().y() : event->position().x() - m_from_at;
	setSliderPosition(value_after(m_from, moved));
	event->accept();
}

void snurra_fader::mouseReleaseEvent(QMouseEvent *event) {
	if (!m_held) {
		event->ignore();
		return;
	}
	m_held = false;
	setSliderDown(false);
	event->accept();
}

void snurra_fader::mouseDoubleClickEvent(QMouseEvent *event) {
	if (event->button() != Qt::LeftButton) {
		event->ignore();
		return;
	}
	setValue(m_home);
	event->accept();
}

/* ---- the list ----------------------------------------------------------- */

/* A menu's rows as high as a finger asks, or as the screen has room for
 * `rows` of. */
QString snurra_choice::finger_rows(int rows) const {
	const int room = screen() ? screen()->availableSize().height() - 16 : 600;
	const int pad = std::clamp((room / std::max(1, rows) - fontMetrics().height()) / 2, 2, 10);
	return QStringLiteral("QMenu::item { padding: %1px 24px; }").arg(pad);
}

void snurra_choice::showPopup() {
	if (!m_touch && !snurra_in_window()) return QComboBox::showPopup();
	QList<int> groups;
	for (int i = 0; i < count(); ++i)
		if (!(model()->flags(model()->index(i, modelColumn())) & Qt::ItemIsSelectable)) groups << i;
	/* From the event loop: the press that asks is not over, and its
	 * release would be the menu's. */
	QTimer::singleShot(0, this, [this, groups] {
		if (groups.isEmpty()) return show_items(0, count());
		QMenu *menu = new QMenu(this);
		menu->setAttribute(Qt::WA_DeleteOnClose);
		menu->setStyleSheet(finger_rows(int(groups.size())));
		for (int g = 0; g < groups.size(); ++g) {
			const int from = groups[g] + 1, to = g + 1 < groups.size() ? groups[g + 1] : count();
			QAction *one = menu->addAction(itemText(groups[g]));
			one->setCheckable(true);
			one->setChecked(currentIndex() >= from && currentIndex() < to);
			connect(one, &QAction::triggered, this, [this, from, to] { QTimer::singleShot(0, this, [this, from, to] { show_items(from, to); }); });
		}
		snurra_popup_menu(menu, this, mapToGlobal(QPoint(0, height())));
	});
}

void snurra_choice::show_items(int from, int to) {
	QMenu *menu = new QMenu(this);
	menu->setAttribute(Qt::WA_DeleteOnClose);
	menu->setStyleSheet(finger_rows(to - from));
	for (int i = from; i < to; ++i) {
		QAction *one = menu->addAction(itemText(i).trimmed());
		one->setCheckable(true);
		one->setChecked(i == currentIndex());
		connect(one, &QAction::triggered, this, [this, i] { setCurrentIndex(i); });
	}
	snurra_popup_menu(menu, this, mapToGlobal(QPoint(0, height())));
}

/* ---- fingers ------------------------------------------------------------ */

namespace {

class finger_filter : public QObject {
public:
	using QObject::QObject;

protected:
	bool eventFilter(QObject *watched, QEvent *event) override {
		const QEvent::Type type = event->type();
		if (type != QEvent::TouchBegin && type != QEvent::TouchUpdate && type != QEvent::TouchEnd && type != QEvent::TouchCancel) return false;
		QWidget *widget = static_cast<QWidget *>(watched);
		/* A menu's button opens it and waits inside the press: Qt's own
		 * mouse, whose release the menu then takes. */
		if (const QToolButton *button = qobject_cast<QToolButton *>(widget); button && button->menu()) return false;
		const QTouchEvent *touch = static_cast<QTouchEvent *>(event);
		event->accept();
		if (type == QEvent::TouchCancel) {
			/* Taken by the system -- a Back gesture: let go outside, so
			 * nothing is pressed by it. */
			if (m_finger >= 0) send(widget, QEvent::MouseButtonRelease, QPointF(-1000, -1000));
			m_finger = -1;
			return true;
		}
		const QPointer<QWidget> still(widget);   /* a press may be its last */
		/* The first finger on it, so one still held here was let go where
		 * it was not heard: over a menu its press had opened. */
		if (type == QEvent::TouchBegin && m_finger >= 0) {
			m_finger = -1;
			send(widget, QEvent::MouseButtonRelease, QPointF(-1000, -1000));
		}
		for (const QEventPoint &point : touch->points()) {
			if (!still) break;
			if (m_finger < 0 && point.state() == QEventPoint::Pressed && widget->isEnabled()) {
				m_finger = point.id();
				/* Twice in one place is a double-click, a fader's way home. */
				const bool twice = m_since.isValid() && m_since.elapsed() < QApplication::doubleClickInterval()
				                   && (point.position() - m_at).manhattanLength() < 4 * QApplication::startDragDistance();
				m_at = point.position();
				if (twice) m_since.invalidate();
				else m_since.start();
				send(widget, twice ? QEvent::MouseButtonDblClick : QEvent::MouseButtonPress, point.position());
			} else if (point.id() == m_finger && point.state() == QEventPoint::Updated) {
				send(widget, QEvent::MouseMove, point.position());
			} else if (point.id() == m_finger && point.state() == QEventPoint::Released) {
				m_finger = -1;
				send(widget, QEvent::MouseButtonRelease, point.position());
			}
		}
		return true;
	}

private:
	static void send(QWidget *widget, QEvent::Type type, const QPointF &at) {
		const Qt::MouseButton button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
		const Qt::MouseButtons held = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton;
		QMouseEvent made(type, at, widget->mapToGlobal(at), button, held, Qt::NoModifier);
		QCoreApplication::sendEvent(widget, &made);
	}
	QElapsedTimer m_since;   /* the last press, and where */
	QPointF m_at;
	int m_finger = -1;   /* the one on it; a second on the same widget is none */
};

const QString FINGERS = QStringLiteral("snurra-fingers");
}   // namespace

void snurra_scale_font(QFont &font, double by) {
	if (font.pointSizeF() > 0) font.setPointSizeF(font.pointSizeF() * by);
	else if (font.pixelSize() > 0) font.setPixelSize(std::max(1, int(std::lround(font.pixelSize() * by))));
}

void snurra_take_fingers(QWidget *widget, bool on) {
	QObject *had = widget->findChild<QObject *>(FINGERS, Qt::FindDirectChildrenOnly);
	widget->setAttribute(Qt::WA_AcceptTouchEvents, on);
	if (on == (had != nullptr)) return;
	if (!on) {
		/* From inside its own press, perhaps. */
		had->setObjectName(QString());
		widget->removeEventFilter(had);
		had->deleteLater();
		return;
	}
	finger_filter *made = new finger_filter(widget);
	made->setObjectName(FINGERS);
	widget->installEventFilter(made);
}

namespace {
class hold_filter : public QObject {
public:
	explicit hold_filter(QWidget *widget, QWidget *asking) : QObject(widget), m_widget(asking) {
		m_timer.setSingleShot(true);
		QObject::connect(&m_timer, &QTimer::timeout, this, [this] {
			/* Come late itself: the phone was busy, and a tap's release
			 * may be on its way still. A while longer, then. */
			constexpr int LATE_MS = 100, LONGER_MS = 300;
			if (m_since.restart() > m_timer.interval() + LATE_MS) {
				m_timer.start(LONGER_MS);
				return;
			}
			if (m_widget) emit m_widget->customContextMenuRequested(m_at);
		});
	}

protected:
	bool eventFilter(QObject *, QEvent *event) override {
		switch (event->type()) {
		case QEvent::MouseButtonPress: {
			const QMouseEvent *press = static_cast<QMouseEvent *>(event);
			if (press->button() != Qt::LeftButton) break;
			m_at = press->position().toPoint();
			m_since.start();
			m_timer.start(600);
			break;
		}
		case QEvent::MouseMove:
			/* A finger shakes a little; more is a drag, not a hold. */
			if ((static_cast<QMouseEvent *>(event)->position().toPoint() - m_at).manhattanLength() > 12) m_timer.stop();
			break;
		case QEvent::MouseButtonRelease:
		case QEvent::Hide:
			m_timer.stop();
			break;
		default: break;
		}
		return false;
	}

private:
	QPointer<QWidget> m_widget;
	QTimer m_timer;
	QPoint m_at;
	QElapsedTimer m_since;
};
}   // namespace

void snurra_show_on(QAbstractButton *button) {
	const char *kind = button->inherits("QPushButton") ? "QPushButton" : "QToolButton";
	button->setStyleSheet(QStringLiteral("%1:checked { background: palette(highlight); color: palette(highlighted-text); "
	                                     "border: 1px solid palette(highlight); border-radius: 2px; }")
	                              .arg(QLatin1String(kind)));
}

static const char ACTIVE[] = "snurra-active", PLAIN_STYLE[] = "snurra-plain-style";

bool snurra_shown_active(const QAbstractButton *button) { return button->property(ACTIVE).toBool(); }

void snurra_show_active(QAbstractButton *button, bool active) {
	if (!button || snurra_shown_active(button) == active) return;
	button->setProperty(ACTIVE, active);
	if (!active) {
		button->setStyleSheet(button->property(PLAIN_STYLE).toString());
		return;
	}
	button->setProperty(PLAIN_STYLE, button->styleSheet());
	/* White on this green is 4.9 to 1, on a light desktop or a dark one. */
	const QString kind = button->inherits("QPushButton") ? QStringLiteral("QPushButton") : QStringLiteral("QToolButton");
	button->setStyleSheet(QStringLiteral("%1 { background: #217a3c; color: white; border: 1px solid #217a3c; border-radius: 2px; }"
	                                     "%1:checked { border: 2px solid palette(highlight); }")
	                              .arg(kind));
}

void snurra_menu_on_hold(QWidget *widget) {
	snurra_menu_on_hold(widget, widget, true);
}

void snurra_menu_on_hold(QWidget *widget, QWidget *asking, bool on) {
	static const QString HOLD = QStringLiteral("snurra-menu-on-hold");
	QObject *had = widget->findChild<QObject *>(HOLD, Qt::FindDirectChildrenOnly);
	if (!on) {
		if (had) {
			widget->removeEventFilter(had);
			delete had;
		}
		return;
	}
	if (had) return;
	hold_filter *made = new hold_filter(widget, asking);
	made->setObjectName(HOLD);
	widget->installEventFilter(made);
}

Q_LOGGING_CATEGORY(help_log, "snurra.controls.help", QtInfoMsg)

namespace {
/* What a control says of itself: its tooltip, else its name, else its
 * parent's, up to its window. */
QString told_of(QWidget *widget) {
	for (QWidget *one = widget; one; one = one->isWindow() ? nullptr : one->parentWidget()) {
		if (!one->toolTip().isEmpty()) return one->toolTip();
		if (!one->accessibleName().isEmpty()) return one->accessibleName();
	}
	return QString();
}

/* Answers "what's this?" for every widget with no text of that kind of
 * its own, from what told_of finds. */
class help_filter : public QObject {
public:
	using QObject::QObject;
	bool eventFilter(QObject *object, QEvent *event) override {
		if (event->type() != QEvent::WhatsThis && event->type() != QEvent::QueryWhatsThis) return false;
		QWidget *widget = qobject_cast<QWidget *>(object);
		if (!widget || !widget->whatsThis().isEmpty()) return false;
		const QString text = told_of(widget);
		if (text.isEmpty()) {
			if (event->type() == QEvent::WhatsThis) qCDebug(help_log, "what's this: %s says nothing of itself", qPrintable(widget->objectName()));
			return false;
		}
		event->accept();
		if (event->type() == QEvent::WhatsThis) {
			qCDebug(help_log, "what's this: %s", qPrintable(widget->objectName()));
			const QPoint at = static_cast<QHelpEvent *>(event)->globalPos();
			if (snurra_in_window()) snurra_hint(at, text, widget);
			else QWhatsThis::showText(at, text.toHtmlEscaped(), widget);
		}
		return true;
	}
};
}

QToolButton *snurra_help_button(QWidget *parent) {
	static help_filter *filter = nullptr;
	if (!filter) {
		filter = new help_filter(qApp);
		qApp->installEventFilter(filter);
	}
	QToolButton *button = new QToolButton(parent);
	button->setObjectName(QStringLiteral("snurra-help"));
	button->setText(QStringLiteral("?"));
	button->setAccessibleName(QCoreApplication::translate("snurra_help", "What does it do?"));
	button->setToolTip(QCoreApplication::translate("snurra_help", "Press, then click or tap any control: it says what it does"));
	QObject::connect(button, &QToolButton::clicked, button, [] {
		if (QWhatsThis::inWhatsThisMode()) QWhatsThis::leaveWhatsThisMode();
		else QWhatsThis::enterWhatsThisMode();
	});
	return button;
}

void snurra_paint_loading(QPainter &painter, const QRect &in, double share, const QPalette &palette) {
	const int thick = std::clamp(in.height() / 12, 3, 6);
	const QRect foot(in.left(), in.bottom() + 1 - thick, in.width(), thick);
	QColor ground = palette.color(QPalette::WindowText);
	ground.setAlphaF(0.25f);
	painter.fillRect(foot, ground);
	const int whole = foot.width();
	if (share >= 0) {
		painter.fillRect(QRect(foot.left(), foot.top(), int(std::lround(std::clamp(share, 0.0, 1.0) * whole)), thick), palette.color(QPalette::Highlight));
		return;
	}
	constexpr qint64 THERE_AND_BACK_US = 2400000;
	const double at = double(snurra_clock_us() % THERE_AND_BACK_US) / double(THERE_AND_BACK_US);
	const double way = at < 0.5 ? 2 * at : 2 - 2 * at;
	const int piece = std::max(8, whole / 5);
	painter.fillRect(QRect(foot.left() + int(std::lround(way * (whole - piece))), foot.top(), std::min(piece, whole), thick), palette.color(QPalette::Highlight));
}
