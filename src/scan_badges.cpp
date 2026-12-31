#include "snurra/scan_badges.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <QCoreApplication>
#include <QFileInfo>
#include <QHelpEvent>
#include <QJsonArray>
#include <QLoggingCategory>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QThreadPool>
#include <QToolTip>

#include <algorithm>
#include <cmath>

#include "snurra/in_window.h"
#include "snurra/scan_steps.h"
#include "snurra/scanner.h"

Q_LOGGING_CATEGORY(badges_log, "snurra.scan.badges", QtInfoMsg)

namespace {
constexpr const char *NAMES[SNURRA_BADGES] = { "beats", "key", "sections", "stems", "lyrics", "year", "genre", "catchy", "energy" };
constexpr int GAP = 3;   /* between two, in pixels */

QString said(const char *text) { return QCoreApplication::translate("snurra_badges", text); }

QString title_of(int badge) {
	static const char *const titles[SNURRA_BADGES] = {
		QT_TRANSLATE_NOOP("snurra_badges", "Beats"),  QT_TRANSLATE_NOOP("snurra_badges", "Key"),         QT_TRANSLATE_NOOP("snurra_badges", "Parts"),
		QT_TRANSLATE_NOOP("snurra_badges", "Stems"),  QT_TRANSLATE_NOOP("snurra_badges", "Lyrics"),      QT_TRANSLATE_NOOP("snurra_badges", "Sounds like"),
		QT_TRANSLATE_NOOP("snurra_badges", "Genre"),  QT_TRANSLATE_NOOP("snurra_badges", "Catchiness"), QT_TRANSLATE_NOOP("snurra_badges", "Energy"),
	};
	return badge >= 0 && badge < SNURRA_BADGES ? said(titles[badge]) : QString();
}

/* Whether a value says something: the year's numbers alone, kept where the
 * year itself was refused, do not. */
bool says(int badge, const QJsonObject &value) {
	switch (badge) {
	case SNURRA_BADGE_KEY: return value.value(QLatin1String("key")).toInt(-1) >= 0 || !value.value(QLatin1String("parts")).toArray().isEmpty();
	case SNURRA_BADGE_PARTS: return !value.value(QLatin1String("cues")).toArray().isEmpty();
	case SNURRA_BADGE_YEAR: return value.value(QLatin1String("year")).toInt() > 0;
	case SNURRA_BADGE_GENRE: return !value.value(QLatin1String("genre")).toString().isEmpty();
	default: return !value.isEmpty();
	}
}

/* What it says, in a few words; `value` says something. */
QString found_said(int badge, const QJsonObject &value) {
	switch (badge) {
	case SNURRA_BADGE_BEATS: return said("%1 BPM").arg(value.value(QLatin1String("bpm")).toDouble(), 0, 'f', 1);
	case SNURRA_BADGE_KEY: return value.value(QLatin1String("name")).toString();
	case SNURRA_BADGE_PARTS: {
		const int parts = int(value.value(QLatin1String("cues")).toArray().size());
		return QCoreApplication::translate("snurra_badges", "%n part(s)", nullptr, parts);
	}
	case SNURRA_BADGE_STEMS: return said("separated");
	case SNURRA_BADGE_LYRICS: return QCoreApplication::translate("snurra_badges", "%n line(s)", nullptr, value.value(QLatin1String("lines")).toInt());
	case SNURRA_BADGE_YEAR: return value.value(QLatin1String("year")).toVariant().toString();
	case SNURRA_BADGE_GENRE: return value.value(QLatin1String("genre")).toString();
	case SNURRA_BADGE_CATCHY: return said("%1 of 100").arg(value.value(QLatin1String("score")).toInt());
	case SNURRA_BADGE_ENERGY: return said("%1 of 10").arg(value.value(QLatin1String("level")).toInt());
	default: return QString();
	}
}

/* Each sign, in a square of 16. */
void paint_sign(QPainter &p, int badge, const QColor &ink) {
	p.setPen(QPen(ink, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
	p.setBrush(Qt::NoBrush);
	switch (badge) {
	case SNURRA_BADGE_BEATS:   /* a bar's four, its first the tallest */
		for (int i = 0; i < 4; ++i) p.drawLine(QPointF(2.5 + i * 3.7, 14), QPointF(2.5 + i * 3.7, i == 0 ? 2 : 7.5));
		break;
	case SNURRA_BADGE_KEY:   /* a sharp */
		p.drawLine(QPointF(6, 2), QPointF(5, 14));
		p.drawLine(QPointF(11, 2), QPointF(10, 14));
		p.drawLine(QPointF(2.5, 6.5), QPointF(13.5, 5.5));
		p.drawLine(QPointF(2.5, 11), QPointF(13.5, 10));
		break;
	case SNURRA_BADGE_PARTS:   /* blocks along the tune, of different heights */
		p.setPen(Qt::NoPen);
		p.setBrush(ink);
		p.drawRect(QRectF(1.5, 9, 3.6, 5));
		p.drawRect(QRectF(6.2, 3, 3.6, 11));
		p.drawRect(QRectF(10.9, 6.5, 3.6, 7.5));
		break;
	case SNURRA_BADGE_STEMS:   /* one line come apart into three */
		p.drawLine(QPointF(1.5, 8), QPointF(14.5, 8));
		p.drawPolyline(QPolygonF{ QPointF(4, 8), QPointF(8, 3), QPointF(14.5, 3) });
		p.drawPolyline(QPolygonF{ QPointF(4, 8), QPointF(8, 13), QPointF(14.5, 13) });
		break;
	case SNURRA_BADGE_LYRICS:   /* a microphone */
		p.setBrush(ink);
		p.drawRoundedRect(QRectF(6, 1.8, 4, 7), 2, 2);
		p.setBrush(Qt::NoBrush);
		p.drawArc(QRectF(3.5, 3.5, 9, 8.2), 180 * 16, 180 * 16);
		p.drawLine(QPointF(8, 11.7), QPointF(8, 14.2));
		break;
	case SNURRA_BADGE_YEAR:   /* a calendar's leaf */
		p.drawRoundedRect(QRectF(2, 3.4, 12, 10.6), 1.2, 1.2);
		p.drawLine(QPointF(2, 6.8), QPointF(14, 6.8));
		p.drawLine(QPointF(5.2, 1.6), QPointF(5.2, 4));
		p.drawLine(QPointF(10.8, 1.6), QPointF(10.8, 4));
		break;
	case SNURRA_BADGE_GENRE:   /* a tag */
		p.drawPolygon(QPolygonF{ QPointF(2, 2), QPointF(8.2, 2), QPointF(14.2, 8), QPointF(8, 14.2), QPointF(2, 8.2) });
		p.setBrush(ink);
		p.drawEllipse(QPointF(5.2, 5.2), 0.7, 0.7);
		break;
	case SNURRA_BADGE_CATCHY: {   /* a hook */
		QPainterPath hook(QPointF(10.5, 2));
		hook.lineTo(10.5, 9.5);
		hook.arcTo(QRectF(3.5, 6, 7, 8), 0, -180);
		hook.lineTo(6, 8.5);
		p.drawPath(hook);
		break;
	}
	case SNURRA_BADGE_ENERGY:   /* a flash */
		p.setPen(Qt::NoPen);
		p.setBrush(ink);
		p.drawPolygon(QPolygonF{ QPointF(9.5, 1), QPointF(3, 9), QPointF(7, 9), QPointF(6, 15), QPointF(13, 6.5), QPointF(8.8, 6.5) });
		break;
	default: break;
	}
}

}

QString snurra_badge_name(int badge) { return badge >= 0 && badge < SNURRA_BADGES ? QString::fromLatin1(NAMES[badge]) : QString(); }

int snurra_badges_of(const snurra_scans &known) {
	int all = 0;
	for (int badge = 0; badge < SNURRA_BADGES; ++badge) {
		const snurra_scanned one = known.value(QLatin1String(NAMES[badge]));
		snurra_badge_state state = SNURRA_BADGE_NONE;
		if (!one.refused.isEmpty()) state = SNURRA_BADGE_REFUSED;
		else if (!one.known()) state = SNURRA_BADGE_NONE;
		else if (!says(badge, one.value)) state = SNURRA_BADGE_NOTHING;
		else if (one.value.value(QLatin1String("hand")).toBool()) state = SNURRA_BADGE_HAND;
		else state = one.tier == SNURRA_SCAN_FULL ? SNURRA_BADGE_FULL : SNURRA_BADGE_GLANCE;
		all |= int(state) << (3 * badge);
	}
	return all;
}

snurra_badge_state snurra_badge_of(int badges, int badge) { return snurra_badge_state((badges >> (3 * badge)) & 7); }

int snurra_badges_found(int badges) {
	int found = 0;
	for (int badge = 0; badge < SNURRA_BADGES; ++badge) {
		const snurra_badge_state state = snurra_badge_of(badges, badge);
		found += state == SNURRA_BADGE_GLANCE || state == SNURRA_BADGE_FULL || state == SNURRA_BADGE_HAND;
	}
	return found;
}

QString snurra_badge_said(int badge, const snurra_scans &known) {
	const snurra_scanned one = known.value(snurra_badge_name(badge));
	switch (snurra_badge_of(snurra_badges_of(known), badge)) {
	case SNURRA_BADGE_NOTHING: return said("%1: none found").arg(title_of(badge));
	case SNURRA_BADGE_GLANCE: return said("%1: %2, heard at a glance").arg(title_of(badge), found_said(badge, one.value));
	case SNURRA_BADGE_FULL: return said("%1: %2").arg(title_of(badge), found_said(badge, one.value));
	case SNURRA_BADGE_HAND: return said("%1: %2, set by hand").arg(title_of(badge), found_said(badge, one.value));
	case SNURRA_BADGE_REFUSED: return said("%1: %2, which you said is wrong").arg(title_of(badge), found_said(badge, one.refused));
	default: return said("%1: not scanned yet").arg(title_of(badge));
	}
}

int snurra_badges_wide(int size) { return SNURRA_BADGES * (size + GAP) - GAP; }

int snurra_badge_at(const QRect &in, int size, const QPoint &at) {
	if (!in.contains(at)) return -1;
	/* Half the gap is each neighbour's: no press between two is lost. */
	const int badge = (at.x() - in.left() + GAP / 2) / (size + GAP);
	return badge < SNURRA_BADGES && badge * (size + GAP) + size <= in.width() ? badge : -1;
}

void snurra_paint_badges(QPainter *painter, const QRect &in, int size, int badges, const QColor &text) {
	const int top = in.top() + (in.height() - size) / 2;
	for (int badge = 0; badge < SNURRA_BADGES; ++badge) {
		const int left = badge * (size + GAP);
		if (left + size > in.width()) return;
		const snurra_badge_state state = snurra_badge_of(badges, badge);
		QColor ink = text;
		ink.setAlphaF(state == SNURRA_BADGE_FULL || state == SNURRA_BADGE_HAND ? 1.0f : state == SNURRA_BADGE_GLANCE ? 0.6f : state == SNURRA_BADGE_REFUSED ? 0.45f : 0.2f);
		painter->save();
		painter->setRenderHint(QPainter::Antialiasing);
		painter->translate(in.left() + left, top);
		painter->scale(size / 16.0, size / 16.0);
		paint_sign(*painter, badge, ink);
		if (state == SNURRA_BADGE_REFUSED || state == SNURRA_BADGE_NOTHING) {
			/* Struck through: in red what is refused, faintly what was
			 * looked for and is not there. */
			painter->setPen(QPen(state == SNURRA_BADGE_REFUSED ? QColor(0xe0, 0x40, 0x40) : ink, 1.8, Qt::SolidLine, Qt::RoundCap));
			painter->drawLine(QPointF(1.5, 14.5), QPointF(14.5, 1.5));
		}
		painter->restore();
	}
}

void snurra_fill_badge_menu(QMenu *menu, const QString &path, int badge, const snurra_scans &known) {
	const QString name = snurra_badge_name(badge);
	const snurra_badge_state state = snurra_badge_of(snurra_badges_of(known), badge);
	QAction *about = menu->addAction(snurra_badge_said(badge, known));
	about->setObjectName(QStringLiteral("snurra-badge-about"));
	about->setEnabled(false);
	menu->addSeparator();
	QAction *again = menu->addAction(state == SNURRA_BADGE_NONE ? said("Scan it") : said("Scan it again"));
	again->setObjectName(QStringLiteral("snurra-badge-again"));
	again->setEnabled(snurra_scanner::can(name));
	QObject::connect(again, &QAction::triggered, &snurra_scanner::shared(), [path, name] { snurra_scanner::shared().again(path, name); });
	const bool refused = state == SNURRA_BADGE_REFUSED;
	QAction *wrong = menu->addAction(refused ? said("Right after all") : said("This is wrong"));
	wrong->setObjectName(QStringLiteral("snurra-badge-wrong"));
	wrong->setEnabled(refused || state == SNURRA_BADGE_GLANCE || state == SNURRA_BADGE_FULL);
	QObject::connect(wrong, &QAction::triggered, &snurra_scanner::shared(), [path, name, refused] { snurra_scanner::shared().refuse(path, name, !refused); });
}

void snurra_open_badge_menu(QWidget *by, const QPoint &global, const QString &path, int badge) {
	if (badge < 0 || badge >= SNURRA_BADGES || path.isEmpty()) return;
	QMenu *menu = new QMenu(by);
	menu->setObjectName(QStringLiteral("snurra-badge-menu"));
	menu->setAttribute(Qt::WA_DeleteOnClose);
	snurra_fill_badge_menu(menu, path, badge, snurra_known_scans(path));
	snurra_popup_menu(menu, by, global);
}

snurra_badge_delegate::snurra_badge_delegate(QObject *parent, int badges_role, int path_role) : QStyledItemDelegate(parent), m_badges_role(badges_role), m_path_role(path_role) {}

int snurra_badge_delegate::size_in(const QStyleOptionViewItem &option) {
	return std::max(8, std::min(option.rect.height() - 2, option.fontMetrics.height() - 1));
}

void snurra_badge_delegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const {
	QStyledItemDelegate::paint(painter, option, index);
	const QVariant badges = index.data(m_badges_role);
	if (!badges.isValid()) return;
	const QColor text = option.palette.color(option.state & QStyle::State_Selected ? QPalette::HighlightedText : QPalette::Text);
	snurra_paint_badges(painter, option.rect.adjusted(GAP, 0, 0, 0), size_in(option), badges.toInt(), text);
}

bool snurra_badge_delegate::editorEvent(QEvent *event, QAbstractItemModel *, const QStyleOptionViewItem &option, const QModelIndex &index) {
	if (event->type() != QEvent::MouseButtonPress && event->type() != QEvent::MouseButtonRelease) return false;
	const QMouseEvent *mouse = static_cast<QMouseEvent *>(event);
	if (mouse->button() != Qt::LeftButton || !index.data(m_badges_role).isValid()) return false;
	const int badge = snurra_badge_at(option.rect.adjusted(GAP, 0, 0, 0), size_in(option), mouse->position().toPoint());
	const QString path = index.siblingAtColumn(0).data(m_path_role).toString();
	if (event->type() == QEvent::MouseButtonPress) {
		m_pressed = badge;
		m_pressed_path = path;
		return false;   /* the row is chosen too */
	}
	/* By the tune's name: the row may have moved between the two. */
	const bool same = badge >= 0 && badge == m_pressed && path == m_pressed_path;
	m_pressed = -1;
	/* A click with these is about the rows chosen. */
	if (!same || (mouse->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier))) return false;
	QWidget *view = const_cast<QWidget *>(option.widget);
	snurra_open_badge_menu(view, mouse->globalPosition().toPoint(), path, badge);
	return false;
}

bool snurra_badge_delegate::helpEvent(QHelpEvent *event, QAbstractItemView *view, const QStyleOptionViewItem &option, const QModelIndex &index) {
	if (event->type() == QEvent::ToolTip && index.data(m_badges_role).isValid()) {
		const int badge = snurra_badge_at(option.rect.adjusted(GAP, 0, 0, 0), size_in(option), event->pos());
		if (badge < 0) QToolTip::hideText();
		else QToolTip::showText(event->globalPos(), snurra_badge_said(badge, snurra_known_scans(index.siblingAtColumn(0).data(m_path_role).toString())));
		return true;
	}
	return QStyledItemDelegate::helpEvent(event, view, option, index);
}

snurra_badge_strip::snurra_badge_strip(QWidget *parent) : QWidget(parent) {
	setObjectName(QStringLiteral("snurra-badge-strip"));
	setAccessibleName(said("What was scanned of the tune"));
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
	connect(&snurra_scanner::shared(), &snurra_scanner::made, this, [this](const QString &path) {
		if (m_file && path == m_path) read();
	});
}

int snurra_badge_strip::side() const { return std::max(8, std::min(height(), fontMetrics().height())); }

QSize snurra_badge_strip::sizeHint() const { return QSize(snurra_badges_wide(fontMetrics().height()), fontMetrics().height()); }

void snurra_badge_strip::set_path(const QString &path) {
	if (path == m_path) return;
	m_path = path;
	m_file = QFileInfo(path).isFile();
	m_badges = 0;
	update();
	if (m_file) read();
}

void snurra_badge_strip::read() {
	QPointer<snurra_badge_strip> self = this;
	QThreadPool::globalInstance()->start([self, path = m_path] {
		const int badges = snurra_badges_of(snurra_known_scans(path));
		QMetaObject::invokeMethod(QCoreApplication::instance(), [self, path, badges] {
			if (!self || path != self->m_path) return;
			qCDebug(badges_log, "%s: %d of %d things found of it", qUtf8Printable(path), snurra_badges_found(badges), int(SNURRA_BADGES));
			self->m_badges = badges;
			self->update();
		}, Qt::QueuedConnection);
	});
}

void snurra_badge_strip::paintEvent(QPaintEvent *) {
	if (!m_file) return;
	QPainter painter(this);
	snurra_paint_badges(&painter, rect(), side(), m_badges, palette().color(QPalette::WindowText));
}

void snurra_badge_strip::mousePressEvent(QMouseEvent *event) {
	m_pressed = event->button() == Qt::LeftButton && m_file ? snurra_badge_at(rect(), side(), event->position().toPoint()) : -1;
	/* Beside them the deck's own: dragged by, as before they were here. */
	if (m_pressed < 0) event->ignore();
}

void snurra_badge_strip::mouseReleaseEvent(QMouseEvent *event) {
	const int badge = snurra_badge_at(rect(), side(), event->position().toPoint());
	if (badge >= 0 && m_file && badge == m_pressed) snurra_open_badge_menu(this, event->globalPosition().toPoint(), m_path, badge);
	m_pressed = -1;
}

void snurra_badge_strip::contextMenuEvent(QContextMenuEvent *event) {
	const int badge = !m_file ? -1 : snurra_badge_at(rect(), side(), event->pos());
	if (badge < 0) return event->ignore();
	snurra_open_badge_menu(this, event->globalPos(), m_path, badge);
}

bool snurra_badge_strip::event(QEvent *event) {
	if (event->type() == QEvent::ToolTip) {
		const QHelpEvent *help = static_cast<QHelpEvent *>(event);
		const int badge = !m_file ? -1 : snurra_badge_at(rect(), side(), help->pos());
		if (badge < 0) QToolTip::hideText();
		else QToolTip::showText(help->globalPos(), snurra_badge_said(badge, snurra_known_scans(m_path)), this);
		return true;
	}
	return QWidget::event(event);
}
