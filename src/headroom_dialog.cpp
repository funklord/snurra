/*
 * The headroom's keeper set up (headroom_dialog.h).
 */
#include "snurra/headroom_dialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLoggingCategory>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QTimer>
#include <QSettings>
#include <QVBoxLayout>

#include "snurra/headroom.h"
#include "qtkit/qtkit_wheel.h"
#include "qtkit/qtkit_wrapping_label.h"

Q_LOGGING_CATEGORY(headroom_dialog_log, "snurra.headroom.dialog", QtInfoMsg)

namespace {
QSettings settings() {
	return QSettings(QStringLiteral("snurra"), QStringLiteral("snurra"));
}

QDoubleSpinBox *decibels(QWidget *parent, double value, double most, const QString &suffix) {
	auto *box = new QDoubleSpinBox(parent);
	box->setRange(0, most);
	box->setDecimals(2);
	box->setSingleStep(0.5);
	box->setSuffix(suffix);
	box->setValue(value);
	return box;
}
} // namespace

snurra_headroom_dialog::snurra_headroom_dialog(snurra_engine *engine, QWidget *parent) : QDialog(parent), m_engine(engine) {
	setObjectName(QStringLiteral("snurra-headroom"));
	setWindowTitle(tr("Headroom"));
	auto *column = new QVBoxLayout(this);
	/* All of the sentence, at any width: a QLabel wrapped is laid out by a
	 * guess of its height, and lost its last line in a narrow window. */
	auto *said = new qtkit_wrapping_label(tr("When what goes out comes near full scale, the first of these with room is turned up and snurra's own output down "
	                           "as much: as loud in the room, with the headroom back. Given back when the music is quieter, and on leaving."),
	                        this);
	column->addWidget(said);
	m_on = new QCheckBox(tr("Keep headroom by turning up what comes after"), this);
	m_on->setObjectName(QStringLiteral("snurra-headroom-on"));
	column->addWidget(m_on);
	/* The stages scroll, the rest stays: each is some 150 px high, and with
	 * three the dialog was taller than a phone, OK and Cancel under its
	 * edge (2026-12-24). The wheel goes to the page, not to a number or a
	 * list it passes over. */
	auto *scrolled = new QScrollArea(this);
	scrolled->setObjectName(QStringLiteral("snurra-headroom-stages"));
	scrolled->setWidgetResizable(true);
	scrolled->setFrameShape(QFrame::NoFrame);
	scrolled->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	auto *page = new QWidget(scrolled);
	m_rows = new QVBoxLayout(page);
	m_rows->setContentsMargins(0, 0, 0, 0);
	m_rows->addStretch(1);
	scrolled->setWidget(page);
	column->addWidget(scrolled, 1);
	qtkit_wheel_to_page(this);
	auto *adding = new QHBoxLayout;
	auto *add_alsa = new QPushButton(tr("Add a mixer control"), this);
	add_alsa->setObjectName(QStringLiteral("snurra-headroom-add-alsa"));
	auto *add_command = new QPushButton(tr("Add a command"), this);
	add_command->setObjectName(QStringLiteral("snurra-headroom-add-command"));
	adding->addWidget(add_alsa);
	adding->addWidget(add_command);
	adding->addStretch(1);
	column->addLayout(adding);
	connect(add_alsa, &QPushButton::clicked, this, [this] { add_stage(QStringLiteral("alsa")); });
	connect(add_command, &QPushButton::clicked, this, [this] { add_stage(QStringLiteral("command")); });
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
	column->addWidget(buttons);
	connect(buttons, &QDialogButtonBox::accepted, this, [this] {
		save();
		accept();
	});
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

	/* As kept. */
	QSettings kept = settings();
	m_on->setChecked(kept.value(QStringLiteral("headroom/on"), false).toBool());
	const int count = kept.beginReadArray(QStringLiteral("headroom/stages"));
	struct row_t {
		QString kind;
		QMap<QString, QVariant> values;
	};
	QList<row_t> rows;
	for (int i = 0; i < count; ++i) {
		kept.setArrayIndex(i);
		row_t row;
		row.kind = kept.value(QStringLiteral("kind")).toString();
		for (const QString &key : kept.childKeys()) row.values.insert(key, kept.value(key));
		rows << row;
	}
	kept.endArray();
	for (row_t row : rows) {
		QWidget *stage = add_stage(row.kind);
		if (!stage) continue;
		/* A control's card and name are kept apart and listed as one,
		 * "card/control": joined, else it was "not found now", and OK
		 * wrote its name for the card as well. */
		if (row.kind == QLatin1String("alsa") && row.values.contains(QStringLiteral("card"))) {
			row.values.insert(QStringLiteral("control"), row.values.value(QStringLiteral("card")).toString() + QLatin1Char('/')
			                                             + row.values.value(QStringLiteral("control")).toString());
			row.values.remove(QStringLiteral("card"));
		}
		/* What it holds and nothing here shows -- a latency, an id set by
		 * hand -- is written back as it was, not lost at OK. */
		QVariantMap unshown;
		for (auto it = row.values.begin(); it != row.values.end(); ++it)
			if (it.key() != QLatin1String("kind") && !stage->findChild<QWidget *>(it.key())) unshown.insert(it.key(), it.value());
		stage->setProperty("unshown", unshown);
		for (auto it = row.values.begin(); it != row.values.end(); ++it) {
			QWidget *field = stage->findChild<QWidget *>(it.key());
			if (auto *line = qobject_cast<QLineEdit *>(field)) line->setText(it.value().toString());
			else if (auto *number = qobject_cast<QDoubleSpinBox *>(field)) number->setValue(it.value().toDouble());
			else if (auto *list = qobject_cast<QComboBox *>(field)) {
				const int at = list->findData(it.value().toString());
				if (at >= 0) list->setCurrentIndex(at);
				else {
					list->addItem(tr("%1 (not found now)").arg(it.value().toString()), it.value());
					list->setCurrentIndex(list->count() - 1);
				}
			}
		}
	}
}

QWidget *snurra_headroom_dialog::add_stage(const QString &kind) {
	const bool alsa = kind == QLatin1String("alsa");
	if (!alsa && kind != QLatin1String("command")) {
		qCWarning(headroom_dialog_log, "a stage of kind \"%s\", which is none, is left out", qPrintable(kind));
		return nullptr;
	}
	auto *stage = new QGroupBox(alsa ? tr("Mixer control") : tr("Command"), m_rows->parentWidget());
	stage->setObjectName(QStringLiteral("snurra-headroom-stage"));
	stage->setProperty("kind", kind);
	auto *form = new QFormLayout(stage);
	if (alsa) {
		/* The card and control as one, "card/control". */
		auto *control = new QComboBox(stage);
		control->setObjectName(QStringLiteral("control"));
		for (const snurra_alsa_control &one : snurra_alsa_controls())
			control->addItem(tr("%1: %2%3").arg(one.card, one.control, one.in_db ? QString() : tr(" (in per cent)")), one.card + QLatin1Char('/') + one.control);
		form->addRow(tr("Control"), control);
		auto *per_cent = decibels(stage, 0, 10, tr(" dB per %"));
		per_cent->setObjectName(QStringLiteral("db_per_percent"));
		per_cent->setToolTip(tr("For a control that does not say its dB, as an amplifier's knob through technics-ir: how many dB one per cent is"));
		form->addRow(tr("Where it has no dB"), per_cent);
	} else {
		auto *up = new QLineEdit(stage);
		up->setObjectName(QStringLiteral("up"));
		up->setPlaceholderText(QStringLiteral("technics-ir up {steps}"));
		form->addRow(tr("Up"), up);
		auto *down = new QLineEdit(stage);
		down->setObjectName(QStringLiteral("down"));
		down->setPlaceholderText(QStringLiteral("technics-ir down {steps}"));
		form->addRow(tr("Down"), down);
		auto *step = decibels(stage, 1, 12, tr(" dB"));
		step->setObjectName(QStringLiteral("step_db"));
		form->addRow(tr("A step"), step);
		auto *move = decibels(stage, 0, 10, tr(" s"));
		move->setObjectName(QStringLiteral("move_s"));
		move->setToolTip(tr("How long a turn takes to be heard whole, as a knob turned by a motor"));
		form->addRow(tr("Takes"), move);
	}
	auto *ceiling = decibels(stage, 6, 24, tr(" dB"));
	ceiling->setObjectName(QStringLiteral("ceiling_db"));
	ceiling->setToolTip(tr("The most it is turned up from where it was left"));
	form->addRow(tr("At most up"), ceiling);
	auto *remove = new QPushButton(tr("Remove"), stage);
	form->addRow(QString(), remove);
	connect(remove, &QPushButton::clicked, this, [this, stage] {
		m_stages.removeAll(stage);
		stage->deleteLater();
	});
	m_rows->insertWidget(m_rows->count() - 1, stage);   /* before the stretch */
	m_stages << stage;
	qCDebug(headroom_dialog_log, "a stage of kind %s added, %d now", qPrintable(kind), int(m_stages.size()));
	/* Grown to show it where the screen has room, as the dialog grew
	 * before the stages scrolled; and it brought into sight. */
	if (isVisible()) {
		layout()->activate();
		const int room = screen() ? screen()->availableGeometry().height() * 9 / 10 : height();
		if (height() < room) resize(width(), std::min(room, std::max(height(), sizeHint().height())));
		QTimer::singleShot(0, stage, [stage] {
			if (auto *scrolled = stage->window()->findChild<QScrollArea *>(QStringLiteral("snurra-headroom-stages"))) scrolled->ensureWidgetVisible(stage);
		});
	}
	return stage;
}

void snurra_headroom_dialog::save() {
	QSettings kept = settings();
	if (m_on->isChecked()) kept.setValue(QStringLiteral("headroom/on"), true);
	else kept.remove(QStringLiteral("headroom/on"));
	kept.remove(QStringLiteral("headroom/stages"));
	kept.beginWriteArray(QStringLiteral("headroom/stages"), int(m_stages.size()));
	for (int i = 0; i < m_stages.size(); ++i) {
		QWidget *stage = m_stages[i];
		kept.setArrayIndex(i);
		const QString kind = stage->property("kind").toString();
		const QVariantMap unshown = stage->property("unshown").toMap();
		for (auto it = unshown.begin(); it != unshown.end(); ++it) kept.setValue(it.key(), it.value());
		kept.setValue(QStringLiteral("kind"), kind);
		if (kind == QLatin1String("alsa")) {
			const QString both = stage->findChild<QComboBox *>(QStringLiteral("control"))->currentData().toString();
			const int slash = int(both.indexOf(QLatin1Char('/')));
			kept.setValue(QStringLiteral("card"), both.left(slash));
			kept.setValue(QStringLiteral("control"), both.mid(slash + 1));
			kept.setValue(QStringLiteral("db_per_percent"), stage->findChild<QDoubleSpinBox *>(QStringLiteral("db_per_percent"))->value());
		} else {
			kept.setValue(QStringLiteral("up"), stage->findChild<QLineEdit *>(QStringLiteral("up"))->text());
			kept.setValue(QStringLiteral("down"), stage->findChild<QLineEdit *>(QStringLiteral("down"))->text());
			kept.setValue(QStringLiteral("step_db"), stage->findChild<QDoubleSpinBox *>(QStringLiteral("step_db"))->value());
			kept.setValue(QStringLiteral("move_s"), stage->findChild<QDoubleSpinBox *>(QStringLiteral("move_s"))->value());
		}
		kept.setValue(QStringLiteral("ceiling_db"), stage->findChild<QDoubleSpinBox *>(QStringLiteral("ceiling_db"))->value());
	}
	kept.endArray();
	kept.sync();
	qCInfo(headroom_dialog_log, "headroom %s, %d stages", m_on->isChecked() ? "on" : "off", int(m_stages.size()));
	snurra_headroom_remake(m_engine);
}
