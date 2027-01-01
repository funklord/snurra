#include "estate_page.h"

#include "estate_node.h"
#include "snurra/app_state.h"
#include "snurra/in_window.h"
#include "snurra/library.h"

#include "qtkit/qtkit_wrapping_check.h"
#include "qtkit/qtkit_wrapping_label.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QLoggingCategory>
#include <QMenu>
#include <QPointer>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <thread>
#ifdef Q_OS_ANDROID
#include <QJniObject>
#endif

Q_LOGGING_CATEGORY(estate_page_log, "snurra.estate.page", QtInfoMsg)

namespace {
const char *const WANTED = "estate/on";
/* A finger's height, as the menus' rows. */
constexpr int FINGER = 48;

QSettings settings() {
	return QSettings(QStringLiteral("snurra"), QStringLiteral("snurra"));
}
}   // namespace

bool snurra_estate_wanted() {
	return settings().value(QLatin1String(WANTED), false).toBool();
}

snurra_estate_page::snurra_estate_page(snurra_estate_node *node, const QString &cannot, QWidget *parent, const snurra_estate_beside &beside) : QDialog(parent), m_node(node) {
	setObjectName(QStringLiteral("snurra.estate.page"));
	setWindowTitle(tr("Your other hosts"));
	QVBoxLayout *column = new QVBoxLayout(this);
	column->addWidget(new qtkit_wrapping_label(tr("The music on your other hosts, listed with this phone's own and played from them. This phone becomes one of your hosts."), this));
	auto *on = new qtkit_wrapping_check(tr("Show the music on my other hosts"), this);
	on->setObjectName(QStringLiteral("snurra-estate-on"));
	on->setMinimumHeight(FINGER);
	on->setChecked(snurra_estate_wanted());
	column->addWidget(on);
	m_state = new qtkit_wrapping_label(QString(), this);
	m_state->setObjectName(QStringLiteral("snurra-estate-state"));
	m_state->setTextFormat(Qt::PlainText);
	column->addWidget(m_state);

	m_joining = new QWidget(this);
	m_joining->setObjectName(QStringLiteral("snurra-estate-joining"));
	QVBoxLayout *joining = new QVBoxLayout(m_joining);
	joining->setContentsMargins(0, 0, 0, 0);
	m_beside = new QPushButton(tr("Join the hosts %1 has on this phone").arg(beside.app), m_joining);
	m_beside->setObjectName(QStringLiteral("snurra-estate-beside"));
	m_has_beside = !beside.app.isEmpty();
	joining->addWidget(m_beside);
	m_look = new QPushButton(tr("Look for my hosts on this network"), m_joining);
	m_look->setObjectName(QStringLiteral("snurra-estate-look"));
	joining->addWidget(m_look);
	m_found = new QListWidget(m_joining);
	m_found->setObjectName(QStringLiteral("snurra-estate-found"));
	m_found->setAccessibleName(tr("Hosts found on this network"));
	m_found->setWordWrap(true);
	m_found->hide();
	joining->addWidget(m_found);
	m_ask = new QPushButton(tr("Ask to join the host chosen"), m_joining);
	m_ask->setObjectName(QStringLiteral("snurra-estate-ask"));
	m_ask->hide();
	joining->addWidget(m_ask);
	joining->addWidget(new qtkit_wrapping_label(tr("Or join this device to your other hosts with their code, made there with \"Make a code\" and good for ten minutes:"), m_joining));
	m_code = new QLineEdit(m_joining);
	m_code->setObjectName(QStringLiteral("snurra-estate-code"));
	m_code->setPlaceholderText(QStringLiteral("FZI1:..."));
	m_code->setAccessibleName(tr("A code from another of your hosts"));
	/* A keyboard that learns words is not to learn this one. */
	m_code->setInputMethodHints(Qt::ImhSensitiveData | Qt::ImhNoPredictiveText | Qt::ImhPreferUppercase);
	joining->addWidget(m_code);
	QHBoxLayout *row = new QHBoxLayout;
	m_paste = new QPushButton(tr("Paste"), m_joining);
	m_paste->setObjectName(QStringLiteral("snurra-estate-paste"));
	m_join = new QPushButton(tr("Join"), m_joining);
	m_join->setObjectName(QStringLiteral("snurra-estate-join"));
	m_join->setAccessibleName(tr("Join with that code"));
	row->addWidget(m_paste, 1);
	row->addWidget(m_join, 1);
	joining->addLayout(row);
	m_said = new qtkit_wrapping_label(QString(), this);
	m_said->setObjectName(QStringLiteral("snurra-estate-said"));
	m_said->setTextFormat(Qt::PlainText);
	column->addWidget(m_joining);
	m_leave = new QPushButton(tr("Leave my other hosts..."), this);
	m_leave->setObjectName(QStringLiteral("snurra-estate-leave"));
	m_leave->hide();
	column->addWidget(m_leave);
	column->addWidget(m_said);
	column->addStretch(1);
	for (QPushButton *one : { m_beside, m_look, m_ask, m_paste, m_join, m_leave }) {
		one->setMinimumHeight(FINGER);
		one->setAutoDefault(false);
	}
	m_code->setMinimumHeight(FINGER);

	if (!cannot.isEmpty() || !m_node) {
		on->setEnabled(false);
		m_state->setText(cannot);
		m_joining->hide();
		return;
	}
	connect(on, &QCheckBox::toggled, this, [this](bool wanted) {
		settings().setValue(QLatin1String(WANTED), wanted);
		say(QString());
		m_node->set_wanted(wanted);
		show_state();
	});
	connect(m_node, &snurra_estate_node::changed, this, &snurra_estate_page::show_state);
	connect(m_node, &snurra_estate_node::joined, this, [this](bool did, const QString &why) {
		if (did) m_code->clear();
		say(did ? tr("This device is one of your hosts now. The music on the others comes in a minute or two.") : why);
		show_state();
	});
	/* The first press says what it does, the second does it, as fuzznet's
	 * page unlinks a host. */
	connect(m_leave, &QPushButton::clicked, this, [this] {
		if (!m_leave_told) {
			say(tr("Leaving stops their music being listed here, and erases this phone's keys and what it fetched from them. The music on this phone stays. To come back it joins again. Press again to leave."));
			m_leave_told = true;
			return;
		}
		say(tr("Leaving: telling your other hosts..."));
		m_node->leave();
		show_state();
	});
	connect(m_node, &snurra_estate_node::left, this, [this](bool did, bool told, const QString &why) {
		say(!did   ? why
		    : told ? tr("This phone has left your other hosts, and they know.")
		           : tr("This phone has left your other hosts. None of them could be told, so they still name it until you choose \"Unlink this host\" on one of them."));
	});
	connect(m_beside, &QPushButton::clicked, this, [this, beside] {
		m_asking_beside = true;
		say(tr("Asking %1...").arg(beside.app));
		show_state();
		std::thread([to = QPointer<snurra_estate_page>(this), beside] {
			const QString code = beside.code();
			QCoreApplication *app = QCoreApplication::instance();
			if (!app) return;
			QMetaObject::invokeMethod(app, [to, beside, code] {
				if (!to) return;
				to->m_asking_beside = false;
				qCInfo(estate_page_log, "%s %s", qPrintable(beside.app), code.isEmpty() ? "gave no code to join by" : "gave a code to join by");
				if (code.isEmpty()) to->say(tr("%1 did not let this phone's snurra join. Open it once, then try again, or use a code from another host.").arg(beside.app));
				else to->join(code);
				to->show_state();
			});
		}).detach();
	});
	connect(m_look, &QPushButton::clicked, this, [this] {
		m_found->hide();
		m_ask->hide();
		m_look->setEnabled(false);
		say(tr("Looking for hosts on this network..."));
		m_node->look();
	});
	connect(m_node, &snurra_estate_node::found, this, [this](const std::vector<snurra_estate_node::found_t> &hosts, const QString &why) {
		m_found->clear();
		m_codes.clear();
		for (const snurra_estate_node::found_t &host : hosts) {
			/* The name and the key: anyone can claim a name. */
			QListWidgetItem *line = new QListWidgetItem(tr("%1 -- key %2").arg(host.name, host.key), m_found);
			line->setSizeHint(QSize(0, FINGER));
			m_codes << host.code;
		}
		m_found->setVisible(!hosts.empty());
		m_found->setFixedHeight(FINGER * int(std::clamp<size_t>(hosts.size(), 1, 3)) + 2 * m_found->frameWidth());
		m_ask->setVisible(!hosts.empty());
		if (!hosts.empty()) m_found->setCurrentRow(0);
		say(!why.isEmpty()     ? why
		    : hosts.empty() ? tr("No host on this network is letting devices find it. On the host, choose \"Let a device on this network find this host\", then look again.")
		                    : tr("Choose your host, check its key, and ask to join."));
		show_state();
	});
	connect(m_ask, &QPushButton::clicked, this, [this] {
		const int row = m_found->currentRow();
		if (row >= 0 && row < m_codes.size()) join(m_codes[row]);
	});
	connect(m_paste, &QPushButton::clicked, this, [this] { m_code->setText(QGuiApplication::clipboard()->text().simplified().remove(QLatin1Char(' '))); });
	connect(m_join, &QPushButton::clicked, this, [this] { join(m_code->text()); });
	connect(m_code, &QLineEdit::returnPressed, this, [this] { join(m_code->text()); });
	show_state();
	m_node->refresh();
}

void snurra_estate_page::say(const QString &words) {
	m_said->setText(words);
	m_leave_told = false;   /* other words are there now */
}

void snurra_estate_page::join(const QString &code) {
	if (!code.simplified().startsWith(QLatin1String("FZI1:"))) {
		say(tr("That code is not a join code. Copy the code shown under \"Make a code\" on your other host."));
		return;
	}
	if (!m_node->join(code)) return;
	say(tr("Asking the code's host. This can take a few minutes, and it may ask you there first."));
	show_state();
}

void snurra_estate_page::show_state() {
	const bool up = m_node->state() == snurra_estate_node::up;
	switch (m_node->state()) {
	case snurra_estate_node::off: m_state->setText(QString()); break;
	case snurra_estate_node::starting: m_state->setText(tr("Starting...")); break;
	case snurra_estate_node::ended: m_state->setText(tr("It stopped by itself, and is started again in a moment.")); break;
	case snurra_estate_node::up:
		m_state->setText(m_node->hosts().isEmpty()
		                         ? tr("This phone has not joined your other hosts yet. They will see it as \"%1\".").arg(m_node->name())
		                         : tr("This phone is one of your hosts, \"%1\". The others: %2.").arg(m_node->name(), m_node->hosts().join(QStringLiteral(", "))));
		break;
	}
	m_state->setVisible(!m_state->text().isEmpty());
	/* Once joined too: one taken out of the estate joins again. */
	m_joining->setVisible(m_node->wanted());
	m_beside->setVisible(m_has_beside && m_node->hosts().isEmpty());
	const bool can = up && !m_node->joining();
	m_leave->setVisible(m_node->wanted() && !m_node->hosts().isEmpty());
	m_leave->setEnabled(can && !m_node->leaving());
	for (QWidget *one : std::initializer_list<QWidget *>{ m_beside, m_look, m_found, m_ask, m_code, m_paste, m_join }) one->setEnabled(can && !m_asking_beside);
}

namespace {
/* What the other hosts see this one called: "snurra on Pixel 7". */
QString own_name() {
	QString machine = QSysInfo::machineHostName();
#ifdef Q_OS_ANDROID
	machine = QJniObject::getStaticObjectField<jstring>("android/os/Build", "MODEL").toString();
#endif
	machine = machine.simplified();
	return machine.isEmpty() ? QStringLiteral("snurra") : QStringLiteral("snurra on %1").arg(machine);
}

/* Another app of the person's with a node, on this phone. */
snurra_estate_beside beside_here() {
	snurra_estate_beside found;
#ifdef Q_OS_ANDROID
	const auto asked = [](const char *what) {
		const QJniObject context = QNativeInterface::QAndroidApplication::context();
		return QJniObject::callStaticObjectMethod("se/vibes/fuzznet/snurra_beside", what, "(Landroid/content/Context;)Ljava/lang/String;", context.object<jobject>()).toString();
	};
	if (QNativeInterface::QAndroidApplication::sdkVersion() < 28) return found;
	found.app = asked("app");
	found.code = [asked] { return asked("code"); };
	qCInfo(estate_page_log, "another app with a node on this phone: %s", found.app.isEmpty() ? "none" : qPrintable(found.app));
#endif
	return found;
}

/* That one is kept awake while this is used, so that the nodes can speak. */
void hold_beside(bool wanted) {
#ifdef Q_OS_ANDROID
	const QJniObject context = QNativeInterface::QAndroidApplication::context();
	QJniObject::callStaticMethod<void>("se/vibes/fuzznet/snurra_beside", "hold", "(Landroid/content/Context;Z)V", context.object<jobject>(), jboolean(wanted));
#else
	Q_UNUSED(wanted);
#endif
}

/* Why there can be no node here; empty where there can. */
QString why_not(const QString &program) {
#ifdef Q_OS_ANDROID
	/* The node takes its keys' randomness from getrandom(), which Android
	 * has from 9 (API 28); snurra itself runs from 8. */
	if (QNativeInterface::QAndroidApplication::sdkVersion() < 28) {
		qCInfo(estate_page_log, "no node of its own: Android %d is before 28", QNativeInterface::QAndroidApplication::sdkVersion());
		return QCoreApplication::translate("snurra_estate_page", "This needs Android 9 or later.");
	}
#endif
	if (!QFileInfo(program).isExecutable()) {
		qCWarning(estate_page_log, "no node of its own: %s is not there to run", qPrintable(program));
		return QCoreApplication::translate("snurra_estate_page", "This snurra was built without it.");
	}
	return QString();
}
}   // namespace

QString snurra_estate_folder() {
	return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/estate");
}

void snurra_estate_of_its_own(snurra_library *browser, std::function<void()> list) {
	/* The name it is packaged by: Android unpacks and lets run only what
	 * is called lib*.so. */
	const QString program = QCoreApplication::applicationDirPath() + QStringLiteral("/libfuzznetd.so");
	const QString cannot = why_not(program);
	snurra_estate_node *node = nullptr;
	if (cannot.isEmpty()) {
		node = new snurra_estate_node({ program, snurra_estate_folder(), own_name() }, browser);
		snurra_app_state &app = snurra_app_state::shared();
		node->set_held(app.resting());
		QObject::connect(&app, &snurra_app_state::resting_changed, node, &snurra_estate_node::set_held);
		const auto hold = [node, &app] { hold_beside(node->wanted() && !app.resting()); };
		QObject::connect(&app, &snurra_app_state::resting_changed, node, hold);
		QObject::connect(node, &snurra_estate_node::changed, node, hold);
		QObject::connect(node, &snurra_estate_node::changed, browser, [node, list] {
			if (node->state() == snurra_estate_node::up || !node->wanted()) list();
		});
		/* The other hosts' lists come over a round or two of the nodes', a
		 * minute each: looked for sooner than the browser's own minute. */
		QObject::connect(node, &snurra_estate_node::joined, browser, [node, list](bool did, const QString &) {
			if (!did) return;
			const auto again = [node, list] {
				node->refresh();
				list();
			};
			for (int after : { 3, 10, 20, 30, 45, 75, 90, 105, 135 }) QTimer::singleShot(after * 1000, node, again);
		});
		node->set_wanted(snurra_estate_wanted());
	}
	browser->on_more = [browser, node, cannot](QMenu &menu) {
		QAction *line = menu.addAction(QCoreApplication::translate("snurra_estate_page", "Your other hosts..."));
		line->setObjectName(QStringLiteral("snurra-estate-line"));
		QObject::connect(line, &QAction::triggered, browser, [browser, node, cannot] {
			auto *page = new snurra_estate_page(node, cannot, browser->window(), cannot.isEmpty() ? beside_here() : snurra_estate_beside());
			page->setAttribute(Qt::WA_DeleteOnClose);
			snurra_open(page);
		});
	};
}
