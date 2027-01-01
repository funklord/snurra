/*
 * The broadcast's button and where it goes (broadcast_button.h).
 */
#include "snurra/broadcast_button.h"

#include <QCheckBox>
#include <QContextMenuEvent>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

#include "snurra/broadcast.h"
#include "snurra/controls.h"
#include "snurra/engine.h"
#include "snurra/in_window.h"
#include "snurra/motion.h"
#include "snurra/tile.h"
#include "qtkit/qtkit_wrapping_label.h"

namespace {

QString length_of(int64_t seconds) {
	const QString rest = QStringLiteral("%1:%2").arg(seconds / 60 % 60, seconds >= 3600 ? 2 : 1, 10, QLatin1Char('0')).arg(seconds % 60, 2, 10, QLatin1Char('0'));
	return seconds >= 3600 ? QStringLiteral("%1:%2").arg(seconds / 3600).arg(rest) : rest;
}

QString format_name(const QString &format) {
	if (format == QLatin1String("mp3")) return QStringLiteral("MP3");
	if (format == QLatin1String("opus")) return QStringLiteral("Opus");
	if (format == QLatin1String("aac")) return QStringLiteral("AAC");
	return QStringLiteral("FLAC");
}

/* How it stands, in a sentence. */
QString said_of(const snurra_broadcast *broadcast) {
	if (!broadcast) return QString();
	switch (broadcast->state()) {
	case snurra_broadcast::OFF: return QString();
	case snurra_broadcast::CONNECTING: return QObject::tr("Connecting to %1...").arg(broadcast->to().address());
	case snurra_broadcast::ON_AIR: return QObject::tr("On air at %1").arg(broadcast->to().address());
	case snurra_broadcast::LOST: return QObject::tr("The connection to %1 was lost, and is tried again (%2)").arg(broadcast->to().address(), broadcast->error());
	case snurra_broadcast::FAILED: return QObject::tr("Not on air: %1 (%2)").arg(broadcast->to().address(), broadcast->error());
	}
	return QString();
}

}   // namespace

snurra_broadcast_button::snurra_broadcast_button(std::function<snurra_engine *(bool make)> engine, std::function<QString()> title, QWidget *parent)
    : QToolButton(parent), m_engine(std::move(engine)), m_title(std::move(title)), m_titles(new QTimer(this)) {
	setObjectName(QStringLiteral("snurra-broadcast"));
	setText(tr("air"));
	setAccessibleName(tr("Broadcast the main output"));
	setToolTip(tr("All that is sent out, to an Icecast server and whoever listens there. Its menu sets which."));
	setCheckable(true);
	snurra_menu_on_hold(this);
	connect(this, &QToolButton::clicked, this, &snurra_broadcast_button::toggle);
	QTimer *look = new QTimer(this);
	look->setInterval(200);
	connect(look, &QTimer::timeout, this, &snurra_broadcast_button::show_state);
	look->start();
	snurra_motion::shared().follow(look);
	snurra_motion::shared().moves_while(this, [this] { return broadcast() && broadcast()->going(); });
	/* Its own, and no part of what is drawn: the listeners are told what
	 * plays with the window put away too. */
	m_titles->setInterval(1000);
	connect(m_titles, &QTimer::timeout, this, [this] {
		if (!broadcast() || !broadcast()->going()) m_titles->stop();
		else if (snurra_engine *engine = m_engine(false); engine && m_title) engine->broadcast().tell_title(m_title());
	});
}

const snurra_broadcast *snurra_broadcast_button::broadcast() const {
	snurra_engine *engine = m_engine ? m_engine(false) : nullptr;
	return engine ? engine->broadcast_made() : nullptr;
}

/* One width for its word and its time: nothing beside it moves. */
QSize snurra_broadcast_button::sizeHint() const {
	const int wide = std::max(fontMetrics().horizontalAdvance(tr("air")), fontMetrics().horizontalAdvance(QStringLiteral("0:00:00")));
	return QSize(wide + fontMetrics().averageCharWidth() * 2, QToolButton::sizeHint().height());
}

void snurra_broadcast_button::toggle() {
	if (broadcast() && broadcast()->going()) m_engine(false)->broadcast().stop();
	else if (snurra_broadcast_to::kept().set()) go();
	else ask();
	show_state();
}

void snurra_broadcast_button::go() {
	snurra_engine *engine = m_engine ? m_engine(true) : nullptr;
	if (!engine) return;
	m_told = false;
	engine->broadcast().start(snurra_broadcast_to::kept());
	m_titles->start();
	show_state();
}

void snurra_broadcast_button::ask() {
	auto *dialog = new snurra_broadcast_dialog(this, m_touch, window());
	dialog->setAttribute(Qt::WA_DeleteOnClose);
	snurra_show_over(dialog, true);
}

void snurra_broadcast_button::show_state() {
	const snurra_broadcast *now = broadcast();
	const int state = now ? int(now->state()) : int(snurra_broadcast::OFF);
	const bool going = now && now->going();
	if (isChecked() != going) setChecked(going);
	if (state == snurra_broadcast::ON_AIR) setText(length_of(now->frames() / m_engine(false)->rate()));
	if (state == m_shown) return;
	m_shown = state;
	if (state != snurra_broadcast::ON_AIR) setText(going ? tr("wait") : tr("air"));
	const QString said = said_of(now);
	setToolTip(said.isEmpty() ? tr("All that is sent out, to an Icecast server and whoever listens there. Its menu sets which.") : said);
	/* As the record button's, and amber while nobody hears it. */
	const QString colours = state == snurra_broadcast::ON_AIR ? QStringLiteral("color: white; background: #c02020; border: 1px solid #801010;")
	                                                          : QStringLiteral("color: black; background: #e0a020; border: 1px solid #906010;");
	setStyleSheet(going ? QStringLiteral("QToolButton { %1 border-radius: 3px; }").arg(colours) : QString());
	if (state == snurra_broadcast::FAILED && !m_told) {
		m_told = true;
		/* Where the settings are open, they say it (show_state there). */
		if (!window()->findChild<snurra_broadcast_dialog *>()) snurra_say(window(), QMessageBox::Warning, tr("Broadcast"), said, QStringLiteral("snurra-broadcast-wrong"));
	}
}

void snurra_broadcast_button::contextMenuEvent(QContextMenuEvent *event) {
	QMenu menu(this);
	QAction *where = menu.addAction(tr("Where to broadcast..."));
	where->setObjectName(QStringLiteral("snurra-broadcast-where"));
	connect(where, &QAction::triggered, this, &snurra_broadcast_button::ask);
	snurra_exec_menu(&menu, this, event->globalPos());
}

/* ---- where to ---- */

snurra_broadcast_dialog::snurra_broadcast_dialog(snurra_broadcast_button *button, bool touch, QWidget *parent) : QDialog(parent), m_button(button) {
	setObjectName(QStringLiteral("snurra-broadcast-dialog"));
	setWindowTitle(tr("Broadcast"));
	const snurra_broadcast_to now = snurra_broadcast_to::kept();
	auto *column = new QVBoxLayout(this);
	column->addWidget(new qtkit_wrapping_label(tr("What goes out here, sent to an Icecast server as you play. Whoever runs the server gives you its address and the password of a source."), this));
	auto *form = new QFormLayout;
	form->setRowWrapPolicy(QFormLayout::WrapLongRows);
	column->addLayout(form);
	auto line = [this, form](const QString &name, const QString &text, const char *object) {
		auto *made = new QLineEdit(text, this);
		made->setObjectName(QLatin1String(object));
		form->addRow(name, made);
		return made;
	};
	m_server = line(tr("Server"), now.address(), "snurra-broadcast-server");
	m_server->setPlaceholderText(QStringLiteral("radio.example.org:8000/live"));
	m_password = line(tr("Password"), now.password, "snurra-broadcast-password");
	m_password->setEchoMode(QLineEdit::Password);
	m_password->setToolTip(tr("Kept in snurra's settings as it is written, in a file only you can read"));
	m_format = new snurra_choice(this);
	m_format->setObjectName(QStringLiteral("snurra-broadcast-format"));
	m_format->setAccessibleName(tr("The format it is sent in"));
	const QStringList formats = snurra_broadcast::formats();
	for (const QString &one : formats) m_format->addItem(format_name(one), one);
	m_format->setCurrentIndex(std::max(0, m_format->findData(now.format)));
	form->addRow(tr("Format"), m_format);
	m_rate = new snurra_choice(this);
	m_rate->setObjectName(QStringLiteral("snurra-broadcast-rate"));
	m_rate->setAccessibleName(tr("How much is sent each second"));
	QList<int> rates{ 96, 128, 192, 256, 320 };
	if (!rates.contains(now.kbps)) rates.prepend(now.kbps);
	for (int one : rates) m_rate->addItem(tr("%1 kbit/s").arg(one), one);
	m_rate->setCurrentIndex(m_rate->findData(now.kbps));
	form->addRow(tr("Quality"), m_rate);
	m_name = line(tr("Station"), now.name, "snurra-broadcast-name");
	m_genre = line(tr("Genre"), now.genre, "snurra-broadcast-genre");
	m_titles = new QCheckBox(tr("Tell the listeners what plays"), this);
	m_titles->setObjectName(QStringLiteral("snurra-broadcast-titles"));
	m_titles->setChecked(now.titles);
	form->addRow(QString(), m_titles);
	/* What the format chosen has no use for. */
	auto suit = [this] {
		const QString format = m_format->currentData().toString();
		m_rate->setEnabled(format != QLatin1String("flac"));
		m_titles->setEnabled(format == QLatin1String("mp3") || format == QLatin1String("aac"));
		m_titles->setToolTip(m_titles->isEnabled() ? QString() : tr("Icecast takes the tunes' names beside MP3 and AAC alone"));
	};
	connect(m_format, &QComboBox::currentIndexChanged, this, suit);
	suit();
	m_said = new qtkit_wrapping_label(QString(), this);
	m_said->setObjectName(QStringLiteral("snurra-broadcast-said"));
	m_said->hide();
	column->addWidget(m_said);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
	m_go = buttons->addButton(tr("Go on air"), QDialogButtonBox::ActionRole);
	m_go->setObjectName(QStringLiteral("snurra-broadcast-go"));
	m_go->setDefault(true);
	column->addWidget(buttons);
	if (touch) {
		m_format->set_touch(true);
		m_rate->set_touch(true);
		for (QWidget *one : { static_cast<QWidget *>(m_server), static_cast<QWidget *>(m_password), static_cast<QWidget *>(m_format), static_cast<QWidget *>(m_rate),
		                      static_cast<QWidget *>(m_name), static_cast<QWidget *>(m_genre), static_cast<QWidget *>(m_titles), static_cast<QWidget *>(m_go),
		                      static_cast<QWidget *>(buttons->button(QDialogButtonBox::Close)) })
			one->setMinimumHeight(snurra_tile::TOUCH);
	}
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	connect(m_go, &QPushButton::clicked, this, [this] {
		if (m_button->broadcast() && m_button->broadcast()->going()) m_button->toggle();
		else if (taken()) m_button->go();
		show_state();
	});
	/* Closed, what was written is kept where it can be. */
	connect(this, &QDialog::finished, this, [this] { taken(); });
	QTimer *look = new QTimer(this);
	connect(look, &QTimer::timeout, this, &snurra_broadcast_dialog::show_state);
	look->start(200);
	show_state();
}

bool snurra_broadcast_dialog::taken() {
	snurra_broadcast_to to = snurra_broadcast_to::kept();
	to.user = snurra_broadcast_to().user;   /* the address's to say */
	to.tls = false;
	to.password = m_password->text();
	if (m_server->text().trimmed().isEmpty()) to.host.clear();
	else if (!to.set_address(m_server->text())) {
		m_said->setText(tr("That is no server's address: one reads radio.example.org:8000/live"));
		m_said->show();
		return false;
	}
	/* The first is what is followed, whatever this build's first is. */
	to.format = m_format->currentIndex() > 0 || !snurra_broadcast_to::kept().format.isEmpty() ? m_format->currentData().toString() : QString();
	to.kbps = m_rate->currentData().toInt();
	to.name = m_name->text().trimmed();
	to.genre = m_genre->text().trimmed();
	to.titles = m_titles->isChecked();
	to.keep();
	if (to.set()) return true;
	m_said->setText(to.host.isEmpty() ? tr("Which server?") : tr("A source needs the server's password"));
	m_said->show();
	return false;
}

void snurra_broadcast_dialog::show_state() {
	const snurra_broadcast *now = m_button->broadcast();
	const bool going = now && now->going();
	m_go->setText(going ? tr("Stop") : tr("Go on air"));
	const QString said = said_of(now);
	if (said.isEmpty() || said == m_said->text()) return;
	m_said->setText(said);
	m_said->show();
}
