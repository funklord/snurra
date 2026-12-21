#include "snurra/in_window.h"

#include <QAbstractButton>
#include <QAccessible>
#include <QAccessibleWidget>
#include <QApplication>
#include <QCloseEvent>
#include <QDialog>
#include <QFrame>
#include <QInputDialog>
#include <QLabel>
#include <QScreen>
#include <QLineEdit>
#include <QLoggingCategory>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QScrollBar>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

#if __has_include("qtkit/qtkit_sheet.h")
#include "qtkit/qtkit_sheet.h"
#define SNURRA_SHEETS 1
#endif

Q_LOGGING_CATEGORY(in_window_log, "snurra.in_window", QtInfoMsg)

#ifdef SNURRA_SHEETS
bool snurra_in_window() { return qtkit_in_window(); }
void snurra_set_in_window(bool on) { qtkit_set_in_window(on); }
QWidget *snurra_open_over() { return qtkit_open_sheet(); }
void snurra_popup_menu(QMenu *menu, QWidget *by, const QPoint &global) { qtkit_popup_menu(menu, by, global); }
QAction *snurra_exec_menu(QMenu *menu, QWidget *by, const QPoint &global) { return qtkit_exec_menu(menu, by, global); }
#else
bool snurra_in_window() { return false; }
void snurra_set_in_window(bool) {}
QWidget *snurra_open_over() { return nullptr; }
void snurra_popup_menu(QMenu *menu, QWidget *, const QPoint &global) { menu->popup(global); }
QAction *snurra_exec_menu(QMenu *menu, QWidget *, const QPoint &global) { return menu->exec(global); }
#endif

bool snurra_read_aloud() { return QAccessible::isActive() || (qApp && qApp->property("snurra_read_aloud").toBool()); }

namespace {

constexpr int FINGER = 44;

/* Over the whole window: what is behind it dimmed, and one panel in it. */
class cover : public QWidget {
public:
	cover(QWidget *window, QWidget *panel, bool whole) : QWidget(window), m_window(window), m_panel(panel), m_whole(whole) {
		setObjectName(QStringLiteral("snurra-cover"));
		m_frame = new QFrame(this);
		m_frame->setAutoFillBackground(true);
		m_frame->setFrameShape(whole ? QFrame::NoFrame : QFrame::StyledPanel);
		QVBoxLayout *rows = new QVBoxLayout(m_frame);
		const int round = whole ? 0 : 4;
		rows->setContentsMargins(round, round, round, round);
		rows->setSpacing(round);
		/* As large as it was made to be, where there is room. */
		m_wanted = panel->size();
		if (!whole) {
			QHBoxLayout *top = new QHBoxLayout;
			QLabel *title = new QLabel(panel->windowTitle(), m_frame);
			title->setTextFormat(Qt::PlainText);
			title->setMinimumWidth(1);
			top->addWidget(title, 1);
			QToolButton *shut = new QToolButton(m_frame);
			shut->setObjectName(QStringLiteral("snurra-cover-close"));
			shut->setText(QString(QChar(0x00d7)));
			shut->setAccessibleName(QCoreApplication::translate("snurra_in_window", "Close: %1").arg(panel->windowTitle()));
			shut->setMinimumSize(FINGER, FINGER);
			connect(shut, &QToolButton::clicked, this, &QWidget::close);
			top->addWidget(shut);
			rows->addLayout(top);
		}
		panel->setWindowModality(Qt::NonModal);
		panel->setParent(m_frame, Qt::Widget);
		rows->addWidget(panel, 1);
		panel->installEventFilter(this);
		connect(panel, &QObject::destroyed, this, &QObject::deleteLater);
		window->installEventFilter(this);
	}

	void open() {
		m_panel->show();
		place();
		show();
		raise();
#ifdef SNURRA_SHEETS
		qtkit_note_open_sheet(this);
#endif
	}

protected:
	bool eventFilter(QObject *watched, QEvent *event) override {
		if (watched == m_window && event->type() == QEvent::Resize) place();
		if (watched == m_panel && event->type() == QEvent::LayoutRequest) QTimer::singleShot(0, this, [this] { place(); });
		/* Closed by itself: an answer given, a button of its own. Once
		 * its event is over, and not where it was shown again by then. */
		if (watched == m_panel && event->type() == QEvent::HideToParent) QTimer::singleShot(0, this, [this] { leave(); });
		return QWidget::eventFilter(watched, event);
	}
	void paintEvent(QPaintEvent *) override {
		QPainter(this).fillRect(rect(), m_whole ? QColor(Qt::black) : QColor(0, 0, 0, 96));
	}
	/* By its button, or by Back. */
	void closeEvent(QCloseEvent *event) override {
		QWidget::closeEvent(event);
		if (m_panel) m_panel->close();
	}
	/* A whole tap outside it, not its press: Back's swipe begins as one. */
	void mousePressEvent(QMouseEvent *event) override { m_pressed = !m_frame->geometry().contains(event->position().toPoint()); }
	void mouseReleaseEvent(QMouseEvent *event) override {
		if (std::exchange(m_pressed, false) && !m_frame->geometry().contains(event->position().toPoint())) close();
	}

private:
	void place() {
		if (!m_window) return;
		setGeometry(m_window->rect());
		/* Inside the window's margins, which on a phone are the system's
		 * bars; what fills everything keeps off them too. */
		const QRect usable = rect().marginsRemoved(m_window->layout() ? m_window->layout()->contentsMargins() : QMargins());
		if (m_whole) return m_frame->setGeometry(usable);
		const QSize more = m_frame->sizeHint() - (m_panel ? m_panel->sizeHint() : QSize());
		QSize size = m_frame->sizeHint().expandedTo(m_wanted + more).boundedTo(usable.size());
		if (m_frame->layout()->hasHeightForWidth())
			size.setHeight(std::clamp(m_frame->layout()->totalHeightForWidth(size.width()), size.height(), usable.height()));
		m_frame->setGeometry(QRect(QPoint(usable.center().x() - size.width() / 2, usable.center().y() - size.height() / 2), size) & usable);
	}
	void leave() {
		if (m_panel && !m_panel->isHidden()) return;
		/* Kept for the next time, as the window it was made in keeps it. */
		if (m_panel && m_panel->parentWidget() == m_frame) {
			m_panel->removeEventFilter(this);
			disconnect(m_panel, nullptr, this, nullptr);
			m_frame->layout()->removeWidget(m_panel);
			m_panel->setParent(m_window, Qt::Widget);
			m_panel->resize(m_wanted);
		}
		hide();
		deleteLater();
	}

	QPointer<QWidget> m_window;
	QPointer<QWidget> m_panel;
	QFrame *m_frame;
	QSize m_wanted;
	bool m_whole;
	bool m_pressed = false;
};

void show_inside(QWidget *panel, QWidget *over, bool whole) {
	/* Still in the last one's, closed in this very turn. */
	for (QWidget *one = panel->parentWidget(); one; one = one->parentWidget())
		if (cover *had = dynamic_cast<cover *>(one)) return had->open();
	if (!over) {
		qCWarning(in_window_log, "%s has no window to be shown in, and is not shown", qPrintable(panel->objectName()));
		return;
	}
	qCDebug(in_window_log, "%s shown inside the window", qPrintable(panel->objectName()));
	(new cover(over->window(), panel, whole))->open();
}

/* A word beside a place, inside the window: the top one of its children
 * until it goes. */
class hint : public QLabel {
public:
	hint(const QString &text, QWidget *window) : QLabel(text, window) {
		setObjectName(QStringLiteral("snurra-hint"));
		setWordWrap(true);
		setMargin(8);
		setAutoFillBackground(true);
		setFrameShape(QFrame::StyledPanel);
		setPalette(QToolTip::palette());
		setBackgroundRole(QPalette::ToolTipBase);
		setForegroundRole(QPalette::ToolTipText);
	}

protected:
	void mousePressEvent(QMouseEvent *) override { deleteLater(); }
};

}

void snurra_show_over(QWidget *panel, bool on) {
	if (!snurra_in_window() || !on) return panel->setVisible(on);
	show_inside(panel, panel->parentWidget(), false);
}

bool snurra_fills_inside() {
#ifdef Q_OS_ANDROID
	return snurra_in_window() && snurra_read_aloud();
#else
	return snurra_in_window();
#endif
}

void snurra_fill_over(QWidget *picture, QWidget *over) {
	if (snurra_fills_inside()) return show_inside(picture, over, true);
	/* On the screen `over` is on: a top-level window comes up on the first
	 * screen otherwise, so f with the player on a second monitor filled
	 * the first. */
	if (over && over->window() && over->window()->screen()) {
		QScreen *screen = over->window()->screen();
		picture->setScreen(screen);
		/* The whole of it, too: full screen is asked of the window
		 * manager, and with none -- a bare X server -- it stayed the size
		 * it opened at, in a corner. */
		picture->setGeometry(screen->geometry());
	}
	picture->showFullScreen();
}

void snurra_open(QDialog *dialog) {
#ifdef Q_OS_ANDROID
	/* Android's own, which Qt has for these: no window of Qt's, and read
	 * by a screen reader as any app's (seen under TalkBack, 2026-12-17). */
	if (qobject_cast<QMessageBox *>(dialog)) return dialog->open();
#endif
	if (snurra_in_window()) show_inside(dialog, dialog->parentWidget(), false);
	else dialog->open();
}

QMessageBox *snurra_say(QWidget *context, QMessageBox::Icon icon, const QString &title, const QString &text, const QString &name) {
	QMessageBox *box = new QMessageBox(icon, title, text, QMessageBox::Ok, context);
	box->setObjectName(name);
	box->setAttribute(Qt::WA_DeleteOnClose);
	snurra_open(box);
	return box;
}

void snurra_ask_line(QWidget *context, const QString &title, const QString &label, const QString &text,
                     std::function<void(const QString &)> given) {
	QInputDialog *asked = new QInputDialog(context->window());
	asked->setAttribute(Qt::WA_DeleteOnClose);
	asked->setWindowTitle(title);
	asked->setLabelText(label);
	asked->setTextValue(text);
	/* A sentence or two is wrapped, where a phone's width is all there is. */
	for (QLabel *one : asked->findChildren<QLabel *>()) one->setWordWrap(true);
	QObject::connect(asked, &QInputDialog::textValueSelected, context, [given = std::move(given)](const QString &line) { given(line); });
	snurra_open(asked);
}

void snurra_hint(const QPoint &global, const QString &text, QWidget *by, int ms) {
	if (!snurra_in_window()) return QToolTip::showText(global, text, by, QRect(), ms);
	QWidget *window = by ? by->window() : QApplication::activeWindow();
	if (!window) return;
	for (QLabel *had : window->findChildren<QLabel *>(QStringLiteral("snurra-hint"), Qt::FindDirectChildrenOnly)) delete had;
	if (text.isEmpty()) return;
	hint *shown = new hint(text, window);
	const QRect room = window->rect().marginsRemoved(window->layout() ? window->layout()->contentsMargins() : QMargins());
	const int wide = std::min(room.width(), std::min(shown->fontMetrics().horizontalAdvance(text) + 24, 400));
	const QSize size(wide, shown->heightForWidth(wide));
	QPoint at = window->mapFromGlobal(global) + QPoint(-wide / 2, 16);
	at.setX(std::clamp(at.x(), room.left(), std::max(room.left(), room.right() + 1 - size.width())));
	/* Above the finger where there is no room under it. */
	if (at.y() + size.height() > room.bottom()) at.setY(std::max(room.top(), at.y() - 48 - size.height()));
	shown->setGeometry(QRect(at, size));
	shown->show();
	shown->raise();
	/* As long as Qt gives a tooltip: 10 s, and 40 ms for each letter past a hundred. */
	QTimer::singleShot(ms > 0 ? ms : 10000 + 40 * std::max(0, int(text.size()) - 100), shown, &QObject::deleteLater);
}

namespace {
class own_window_filter : public QObject {
public:
	using QObject::QObject;
	bool eventFilter(QObject *object, QEvent *event) override {
		if (!snurra_in_window()) return false;
		if (event->type() == QEvent::ToolTip) return true;
		if (event->type() != QEvent::ContextMenu) return false;
		/* A scroll bar's, "Scroll here" and the like: nothing a finger needs. */
		if (qobject_cast<QScrollBar *>(object)) return true;
		QWidget *widget = qobject_cast<QWidget *>(object);
		QMenu *menu = nullptr;
		/* A field held for: cut, copy and paste. And a widget whose
		 * actions are its menu. */
		if (QLineEdit *field = qobject_cast<QLineEdit *>(object); field && field->contextMenuPolicy() == Qt::DefaultContextMenu) {
			menu = field->createStandardContextMenu();
		} else if (widget && widget->contextMenuPolicy() == Qt::ActionsContextMenu && !widget->actions().isEmpty()) {
			menu = new QMenu(widget);
			menu->addActions(widget->actions());
		}
		if (!menu) return false;
		menu->setAttribute(Qt::WA_DeleteOnClose);
		snurra_popup_menu(menu, widget, static_cast<QContextMenuEvent *>(event)->globalPos());
		event->accept();
		return true;
	}
};

/*
 * A window as a screen reader is told of it: with something open over it,
 * that and nothing else. Qt finds what is under a finger by the first
 * child that has the place, and the one behind comes first, so a row of a
 * menu touched read out the list under it and a double tap worked that
 * (TalkBack on the emulator, 2026-12-17).
 */
class covered_window : public QAccessibleWidget {
public:
	explicit covered_window(QWidget *window) : QAccessibleWidget(window, QAccessible::Client) {}
	int childCount() const override { return over() ? 1 : QAccessibleWidget::childCount(); }
	QAccessibleInterface *child(int index) const override {
		QWidget *one = over();
		if (!one) return QAccessibleWidget::child(index);
		return index == 0 ? QAccessible::queryAccessibleInterface(one) : nullptr;
	}
	int indexOfChild(const QAccessibleInterface *child) const override {
		QWidget *one = over();
		if (!one) return QAccessibleWidget::indexOfChild(child);
		return child && child->object() == one ? 0 : -1;
	}
	QAccessibleInterface *childAt(int x, int y) const override {
		QWidget *one = over();
		if (!one) return QAccessibleWidget::childAt(x, y);
		QAccessibleInterface *its = QAccessible::queryAccessibleInterface(one);
		return its && its->rect().contains(x, y) ? its : nullptr;
	}

private:
	QWidget *over() const {
		QWidget *one = snurra_open_over();
		return one && widget() && one->parentWidget() == widget() ? one : nullptr;
	}
};

QAccessibleInterface *tell_of_window(const QString &name, QObject *object) {
	if (!snurra_in_window() || name != QLatin1String("QWidget")) return nullptr;
	QWidget *widget = qobject_cast<QWidget *>(object);
	return widget && widget->isWindow() ? new covered_window(widget) : nullptr;
}
}

void snurra_keep_in_window(QCoreApplication &application) {
	QAccessible::installFactory(tell_of_window);
	application.installEventFilter(new own_window_filter(&application));
}

void snurra_attach_menu(QAbstractButton *button, QMenu *menu) {
	if (!snurra_in_window()) {
		if (QToolButton *tool = qobject_cast<QToolButton *>(button)) {
			tool->setPopupMode(QToolButton::InstantPopup);
			tool->setMenu(menu);
		} else if (QPushButton *push = qobject_cast<QPushButton *>(button)) {
			push->setMenu(menu);
		}
		return;
	}
	QObject::connect(button, &QAbstractButton::clicked, menu,
	                 [button, menu] { snurra_popup_menu(menu, button, button->mapToGlobal(QPoint(0, button->height()))); });
}
