#include "snurra/eq_knobs.h"

#include <QGridLayout>
#include <QSignalBlocker>
#include <QToolButton>
#include <QHBoxLayout>
#include <QAction>
#include <QLabel>
#include <QMenu>
#include <QSettings>

#include <algorithm>
#include <cmath>

#include "snurra/controls.h"
#include "snurra/eq.h"

namespace {
constexpr int KILL_STEP = -100;
}

snurra_eq_knobs::snurra_eq_knobs(QWidget *parent, const QString &who, bool with_filter, int size) : QWidget(parent) {
	setObjectName(QStringLiteral("snurra-eq-knobs"));
	setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
	QGridLayout *grid = new QGridLayout(this);
	grid->setContentsMargins(0, 0, 0, 0);
	grid->setHorizontalSpacing(2);
	grid->setVerticalSpacing(0);
	auto knob = [&](int row, int column, const QString &word, const QString &accessible, int from, int to, QLabel *&name) {
		name = new QLabel(word, this);
		QFont small = name->font();
		snurra_scale_font(small, 0.8);
		name->setFont(small);
		name->setAlignment(Qt::AlignHCenter);
		grid->addWidget(name, row * 2, column, Qt::AlignHCenter | Qt::AlignBottom);
		/* snurra's knob, held and moved up or down, never Qt's stock
		 * dial (the holder, 2026-11-25); a double-click to its middle. */
		snurra_knob *one = new snurra_knob(this);
		one->setRange(from, to);
		one->set_home(0);
		one->setNotchesVisible(true);
		one->setAccessibleName(QStringLiteral("%1 %2").arg(who, accessible));
		grid->addWidget(one, row * 2 + 1, column, Qt::AlignHCenter);
		return one;
	};
	high = knob(0, 0, tr("HI"), tr("high"), KILL_STEP, 100, high_name);
	mid = knob(0, 1, tr("MID"), tr("mid"), KILL_STEP, 100, mid_name);
	low = knob(1, 0, tr("LOW"), tr("low"), KILL_STEP, 100, low_name);
	/* Said to a screen reader in dB, the kill as one. */
	for (snurra_knob *band : { high, mid, low })
		snurra_say_value(band, &snurra_eq_knobs::band_said);
	if (with_filter) {
		/* A DJ mixer's one-knob filter, beside the low as Traktor's sits
		 * under its EQ: left a low pass, right a high pass, the middle
		 * none. */
		filter = knob(1, 1, tr("FILTER"), tr("filter"), -100, 100, filter_name);
		snurra_say_value(filter, &snurra_eq_knobs::filter_said);
	} else {
		/* Its place kept, so the master's three sit where a deck's do. */
		grid->setColumnMinimumWidth(1, size);
	}
	/* The kills under them, low to high as a mixer's row of them. */
	QHBoxLayout *kills = new QHBoxLayout;
	kills->setContentsMargins(0, 2, 0, 0);
	kills->setSpacing(1);
	const char *const words[3] = { QT_TR_NOOP("L"), QT_TR_NOOP("M"), QT_TR_NOOP("H") };
	const char *const said[3] = { QT_TR_NOOP("kill the lows"), QT_TR_NOOP("kill the mids"), QT_TR_NOOP("kill the highs") };
	for (int part = 0; part < 3; ++part) {
		QToolButton *one = new QToolButton(this);
		one->setObjectName(QStringLiteral("snurra-eq-kill-%1").arg(part));
		one->setText(tr(words[part]));
		one->setCheckable(true);
		one->setAccessibleName(QStringLiteral("%1 %2").arg(who, tr(said[part])));
		one->setToolTip(tr("Kill: none of this part while it is on, its knob where it was when let go"));
		one->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		one->setMinimumWidth(1);
		snurra_show_on(one);
		connect(one, &QToolButton::toggled, this, [this, part](bool on) { emit kill_toggled(part, on); });
		kills->addWidget(one);
		kill[part] = one;
	}
	grid->addLayout(kills, 4, 0, 1, 2);
	set_knob_size(size);
}

void snurra_eq_knobs::show_kills(const bool (&on)[3]) {
	for (int part = 0; part < 3; ++part) {
		if (kill[part]->isChecked() == on[part]) continue;
		const QSignalBlocker quiet(kill[part]);
		kill[part]->setChecked(on[part]);
	}
}

void snurra_eq_knobs::show_bands(bool shown) {
	for (QWidget *one : std::initializer_list<QWidget *>{ high, mid, low, high_name, mid_name, low_name }) one->setVisible(shown);
	if (!filter) return;
	/* Beside the low, or alone in the middle. */
	QGridLayout *grid = static_cast<QGridLayout *>(layout());
	grid->removeWidget(filter_name);
	grid->removeWidget(filter);
	grid->addWidget(filter_name, 2, shown ? 1 : 0, 1, shown ? 1 : 2, Qt::AlignHCenter | Qt::AlignBottom);
	grid->addWidget(filter, 3, shown ? 1 : 0, 1, shown ? 1 : 2, Qt::AlignHCenter);
}

void snurra_eq_knobs::set_knob_size(int size) {
	for (snurra_knob *one : { high, mid, low, filter })
		if (one) one->setFixedSize(size, size);
	if (!filter) static_cast<QGridLayout *>(layout())->setColumnMinimumWidth(1, size);
}

/* As a DJ mixer's: 0 dB at twelve o'clock, the left half down to -24 dB
 * and the kill at its end, the right half up to +6. */
float snurra_eq_knobs::db_of(int step) {
	if (step <= KILL_STEP) return SNURRA_EQ_KILL;
	return step >= 0 ? float(step) / 100 * 6 : float(step) / 99 * 24;
}

QString snurra_eq_knobs::band_said(int step) {
	if (step <= KILL_STEP) return tr("killed");
	return tr("%1 dB").arg(double(db_of(step)), 0, 'f', 1);
}

QString snurra_eq_knobs::filter_said(int step) {
	if (step == 0) return tr("off");
	return step < 0 ? tr("low pass, %1 %").arg(-step) : tr("high pass, %1 %").arg(step);
}

int snurra_eq_knobs::step_of(float db) {
	if (db <= SNURRA_EQ_KILL / 2) return KILL_STEP;
	if (db >= 0) return int(std::lround(std::min(db, 6.0f) / 6 * 100));
	return std::max(KILL_STEP + 1, int(std::lround(std::max(db, -24.0f) / 24 * 99)));
}

namespace {
QSettings eq_settings() {
	return QSettings(QStringLiteral("snurra"), QStringLiteral("snurra"));
}

void choose(const QString &key, const QVariant &value) {
	{
		QSettings kept = eq_settings();
		if (value.isValid()) kept.setValue(key, value);
		else kept.remove(key);
	}
	emit snurra_eq_view::changes().changed();
}
}

QString snurra_eq_shown() {
#ifndef CONFIG_SNURRA_EQ_LINE
	return QStringLiteral("knobs");   /* built without the line */
#endif
	/* The line unless knobs are chosen, for every EQ at once (the holder,
	 * 2026-12-30: "The three knob EQ is only really optimal for hw boards
	 * ... we should try to have that one everywhere instead (configurable
	 * back to knobs)"). Knobs from 2026-12-18 until then. */
	const QString chosen = eq_settings().value(QStringLiteral("eq/shown")).toString();
	return chosen == QLatin1String("knobs") || chosen == QLatin1String("both") ? chosen : QStringLiteral("line");
}

bool snurra_eq_line_bands() {
	return eq_settings().value(QStringLiteral("eq/line_bands"), true).toBool();
}

bool snurra_eq_line_filter() {
	return eq_settings().value(QStringLiteral("eq/line_filter"), true).toBool();
}

snurra_eq_view &snurra_eq_view::changes() {
	static snurra_eq_view one;
	return one;
}

void snurra_add_eq_menu(QMenu *into) {
#ifndef CONFIG_SNURRA_EQ_LINE
	(void)into;
	return;   /* knobs only: nothing to choose */
#endif
	QMenu *menu = into->addMenu(QObject::tr("EQ shown"));
	menu->setObjectName(QStringLiteral("snurra-eq-menu"));
	const QSettings kept = eq_settings();
	const QString chosen = kept.value(QStringLiteral("eq/shown")).toString();
	auto shown = [&](const QString &words, const QString &mode, const QString &name) {
		QAction *one = menu->addAction(words);
		one->setObjectName(name);
		one->setCheckable(true);
		one->setChecked(chosen == mode);
		QObject::connect(one, &QAction::triggered, menu, [mode] { choose(QStringLiteral("eq/shown"), mode.isEmpty() ? QVariant() : QVariant(mode)); });
	};
	shown(QObject::tr("Default (the line)"), QString(), QStringLiteral("snurra-eq-shown-default"));
	shown(QObject::tr("The line, drawn"), QStringLiteral("line"), QStringLiteral("snurra-eq-shown-line"));
	shown(QObject::tr("Knobs only"), QStringLiteral("knobs"), QStringLiteral("snurra-eq-shown-knobs"));
	shown(QObject::tr("Knobs and the line"), QStringLiteral("both"), QStringLiteral("snurra-eq-shown-both"));
	menu->addSeparator();
	auto toggle = [&](const QString &words, const QString &key, bool now, const QString &name) {
		QAction *one = menu->addAction(words);
		one->setObjectName(name);
		one->setCheckable(true);
		one->setChecked(now);
		QObject::connect(one, &QAction::triggered, menu, [key](bool on) { choose(key, on); });
	};
	toggle(QObject::tr("More than three bands on the line (default on)"), QStringLiteral("eq/line_bands"), snurra_eq_line_bands(), QStringLiteral("snurra-eq-line-bands"));
	toggle(QObject::tr("The filter drawn on the line (default on)"), QStringLiteral("eq/line_filter"), snurra_eq_line_filter(), QStringLiteral("snurra-eq-line-filter"));
	QAction *defaults = menu->addAction(QObject::tr("The line's as by default"));
	defaults->setObjectName(QStringLiteral("snurra-eq-line-default"));
	QObject::connect(defaults, &QAction::triggered, menu, [] {
		{
			QSettings kept = eq_settings();
			kept.remove(QStringLiteral("eq/line_bands"));
			kept.remove(QStringLiteral("eq/line_filter"));
		}
		emit snurra_eq_view::changes().changed();
	});
}
